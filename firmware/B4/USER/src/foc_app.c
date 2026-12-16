/**
 * @file foc_app.c
 * @brief PMSM FOC 3-loop control: position -> speed -> current (d/q),
 *        encoder electrical-angle alignment, hardware safety arming.
 *
 * Motor (PMSM): 8 poles (4 pole pairs), 24 VDC, 3000 RPM, 4 A,
 *               4.3 V/kRPM back-EMF, 1.02 ohm line resistance,
 *               0.59 mH line inductance, 1000-line ABZ encoder.
 *
 * Encoder: 1000 lines x 4 (TI12 quadrature) = 4000 counts/mechanical rev.
 *          With 4 pole pairs: 1000 counts per electrical revolution.
 *
 * Timing (ATIM1 center-aligned 20 kHz, ADC injected ISR at 20 kHz):
 *   current loop   : 20 kHz  (d/q PI -> inverse Park -> SVPWM)
 *   speed loop     :  1 kHz  (encoder speed -> iq reference)
 *   position loop  : 500 Hz  (encoder position -> speed reference)
 *
 * Start-up sequence: ADC zero calib -> bus/encoder power check -> arm safety
 * latch -> current-vector alignment (drag one electrical rev, settle at
 * electrical 0, capture encoder offset) -> 3-loop position control.
 */
#include "main.h"
#include "foc_app.h"
#include "foc_sin_table.h"
#include <string.h>

extern __IO uint32_t mwTick;

/* ------------------------------------------------------------------------- */
/* Hardware pins (from schematic / N32Cube config)                           */
/* ------------------------------------------------------------------------- */
#define RUN_EN_SET()          GPIO_SetBits(GPIOC, GPIO_PIN_4)
#define RUN_EN_CLR()          GPIO_ResetBits(GPIOC, GPIO_PIN_4)
#define FAULT_CLR_SET()       GPIO_SetBits(GPIOC, GPIO_PIN_6)
#define FAULT_CLR_CLR()       GPIO_ResetBits(GPIOC, GPIO_PIN_6)
#define ENCPWR_EN_SET()       GPIO_SetBits(GPIOB, GPIO_PIN_10)
#define ENCPWR_EN_CLR()       GPIO_ResetBits(GPIOB, GPIO_PIN_10)
#define RUN_LED_ON()          GPIO_SetBits(GPIOB, GPIO_PIN_6)
#define RUN_LED_OFF()         GPIO_ResetBits(GPIOB, GPIO_PIN_6)
#define FAULT_MON_READ()      GPIO_ReadInputDataBit(GPIOB, GPIO_PIN_7)
#define ENCPWR_FAULT_READ()   GPIO_ReadInputDataBit(GPIOB, GPIO_PIN_11)

/* ------------------------------------------------------------------------- */
/* PWM / control constants                                                   */
/* ------------------------------------------------------------------------- */
/* ATIM1: 240 MHz, center-aligned, ARR=5999, RCR=1 -> 20 kHz update/ADC trigger */
#define PWM_PERIOD            5999U
#define PWM_TS                0.00005f   /* 1 / 20000 Hz */
#define PWM_FREQ_HZ           20000.0f

/* Loop rates */
#define SPEED_LOOP_DIV        20U        /* 20 kHz / 20 = 1 kHz */
#define POS_LOOP_DIV          40U        /* 20 kHz / 40 = 500 Hz */
#define SPEED_DT_S            (1.0f / 1000.0f)
#define POS_DT_S              (1.0f / 500.0f)

#define TWO_PI_F              6.28318530718f
#define SQRT3_F               1.73205080757f
#define INV_SQRT3_F           0.57735026919f
#define SQRT3_2_F             0.86602540378f
#define PHASE_90              0x40000000U

/* ------------------------------------------------------------------------- */
/* Motor / encoder parameters                                                */
/* ------------------------------------------------------------------------- */
#define ENC_COUNTS_PER_REV    4000
#define POLE_PAIRS            4
#define ENC_COUNTS_PER_ELEC   (ENC_COUNTS_PER_REV / POLE_PAIRS)  /* 1000 */
#define RAD_PER_COUNT         (TWO_PI_F / (float)ENC_COUNTS_PER_REV)
/* 1 count per 1 ms = 2*pi/4000 / 0.001 rad/s = 1.5707963 rad/s */
#define RAD_S_PER_COUNT_MS    1.57079632679f

/* Motor electrical parameters (derived from the nameplate data) */
#define MOTOR_FLUX_WB         0.008333f  /* psi = Kt / (1.5 * pole pairs) */
#define MOTOR_PHASE_R_OHM     0.51f      /* line-line 1.02 ohm / 2 */
#define MOTOR_PHASE_L_H       0.000295f  /* line-line 0.59 mH / 2 */

/* Current loop (20 kHz), voltage output in volts */
#define CUR_KP_V_PER_A        1.0f
#define CUR_KI_V_PER_A_S      1600.0f
/* Speed loop (1 kHz), output = iq reference in amps */
#define SPEED_KP_A_PER_RADS   0.15f
#define SPEED_KI_A_PER_RADS2  2.0f
#define SPEED_FILT_ALPHA      0.08f      /* 1 kHz encoder speed low-pass */
/* Position loop (500 Hz), output = speed reference in rad/s */
#define POS_KP_1_S            20.0f
#define POS_KI_1_S2           20.0f

#define IQ_LIMIT_A            2.0f       /* torque current limit */
#define POS_SPEED_LIMIT_RAD_S 20.0f      /* ~191 RPM position-loop speed clamp */
#define POS_TARGET_REV        1.0f       /* test move: +1 mechanical rev */

/* Alignment: closed-loop current vector at 0.6 A, sweep one electrical rev
 * then settle at electrical 0; capture encoder count as electrical offset. */
#define ALIGN_CURRENT_A       0.6f
#define ALIGN_TIME_S          1.60f
#define ALIGN_TOTAL_TICKS     ((uint32_t)(ALIGN_TIME_S * PWM_FREQ_HZ)) /* 32000 */
#define ALIGN_SETTLE1_TICKS   (ALIGN_TOTAL_TICKS / 4U)                 /*  8000 */
#define ALIGN_SWEEP_TICKS     (ALIGN_TOTAL_TICKS / 2U)                 /* 16000 */

/* ADC scaling */
#define ADC_VREF_MV           3300.0f
#define ADC_FULL_SCALE        4095.0f
/* CC6920SO-20A: 100 mV/A, zero = VCC/2; 10k/15k divider -> 60 mV/A total */
#define CURRENT_MA_PER_COUNT  ((ADC_VREF_MV / ADC_FULL_SCALE) / 0.060f)  /* ~13.43 mA/cnt */
#define CURRENT_A_PER_COUNT   (CURRENT_MA_PER_COUNT * 0.001f)
/* Phase current sign: CC6920 IP+ = inverter switch node, IP- = motor terminal. */
#define CURRENT_SIGN_U        1.0f
#define CURRENT_SIGN_V        1.0f
#define CURRENT_SIGN_W        1.0f
/* VBUS divider: (59k + 59k) / 6.8k -> 6.8 / 124.8 */
#define VBUS_DIV_RATIO        (6.8f / 124.8f)
#define VBUS_MV_PER_COUNT     ((ADC_VREF_MV / ADC_FULL_SCALE) / VBUS_DIV_RATIO)
/* V5_MON divider 10k/10k */
#define V5_MV_PER_COUNT       ((ADC_VREF_MV / ADC_FULL_SCALE) / 0.5f)

/* Software overcurrent trip: ~4.7 A (350 counts) */
#define OC_TRIP_COUNTS        350

/* Serial command / telemetry (USART2 115200 8N1) */
#define SERIAL_RX_SIZE        128U
#define SERIAL_LINE_MAX       64U
#define POS_TARGET_LIMIT_COUNTS 400000   /* +/-100 mechanical revolutions */
#define TELEM_FAST_MS         20U        /* 50 Hz in ALIGN / RUN */
#define TELEM_SLOW_MS         200U

#define VBUS_MIN_MV           10000
#define VBUS_MAX_MV           33000
#define VBUS_RUN_MIN_MV       8000
#define VBUS_RUN_MAX_MV       34000

/* ------------------------------------------------------------------------- */
/* Debug view                                                                */
/* ------------------------------------------------------------------------- */
volatile FocDebug_t g_foc_dbg;

/* ------------------------------------------------------------------------- */
/* Internal types                                                            */
/* ------------------------------------------------------------------------- */
typedef struct
{
    float kp;
    float ki;
    float integ;
    float out_min;
    float out_max;
} FocPi_t;

enum
{
    CTRL_MODE_IDLE = 0,
    CTRL_MODE_ALIGN,
    CTRL_MODE_RUN
};

/* ------------------------------------------------------------------------- */
/* Internal state                                                            */
/* ------------------------------------------------------------------------- */
static volatile uint8_t  s_state = FOC_ST_CALIB;
static volatile uint32_t s_fault = FOC_FAULT_NONE;

/* ADC ISR -> main shared raw samples */
static volatile uint16_t s_raw_iu, s_raw_iv, s_raw_iw;
static volatile uint16_t s_raw_vbus, s_raw_ntc, s_raw_v5;

/* Current zero offsets (ADC counts) */
static volatile int32_t s_off_iu, s_off_iv, s_off_iw;

/* Run / mode control */
static volatile uint8_t  s_run_active = 0;
static volatile uint32_t s_fault_req = FOC_FAULT_NONE;
static volatile uint32_t s_ctrl_mode = CTRL_MODE_IDLE;

/* Encoder (sampled every 20 kHz in ADC ISR) */
static uint16_t s_enc_last;
static volatile int32_t s_enc_total;
static volatile int32_t s_spd_last_count;
static volatile float   s_speed_rad_s;      /* filtered mechanical rad/s */
static volatile uint32_t s_spd_div;
static volatile uint32_t s_pos_div;

/* Alignment */
static volatile uint32_t s_align_ticks;
static volatile uint8_t  s_align_done;
static volatile int32_t  s_elec_offset;     /* encoder count at electrical 0 */

/* Position control (counts relative to aligned zero) */
static volatile int32_t s_pos_zero;
static volatile int32_t s_pos_target_counts;
static volatile float   s_speed_ref_rad_s;
static volatile float   s_iq_ref_A;

/* Current controller */
static FocPi_t s_pi_id;
static FocPi_t s_pi_iq;
static FocPi_t s_pi_speed;
static FocPi_t s_pi_pos;

/* Timers (main loop) */
static uint32_t s_last_ms;
static uint32_t s_state_t;
static uint32_t s_print_t;
static uint32_t s_telem_t;
static uint32_t s_arm_next;
static uint32_t s_run_start_ms;

/* Serial RX ring buffer (filled from USART2 ISR, consumed in main loop) */
static volatile uint8_t  s_rx_buf[SERIAL_RX_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static char    s_cmd_line[SERIAL_LINE_MAX];
static uint16_t s_cmd_len;

/* Calibration accumulation */
static uint32_t s_cal_n;
static int32_t  s_cal_iu, s_cal_iv, s_cal_iw;
static uint32_t s_cal_t;

/* ------------------------------------------------------------------------- */
/* Small math helpers                                                        */
/* ------------------------------------------------------------------------- */
static inline float clampf(float x, float lo, float hi)
{
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

/* Newton sqrt (no libm dependency, only used on voltage vector limit) */
static float sqrt_fast(float x)
{
    union
    {
        float f;
        uint32_t u;
    } v;
    float y;

    if (x <= 0.0f)
    {
        return 0.0f;
    }
    v.f = x;
    v.u = (v.u >> 1) + 0x1FC00000U;
    y = v.f;
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    return y;
}

static void pi_reset(FocPi_t *pi)
{
    pi->integ = 0.0f;
}

static void pi_init(FocPi_t *pi, float kp, float ki, float out_min, float out_max)
{
    pi->kp = kp;
    pi->ki = ki;
    pi->out_min = out_min;
    pi->out_max = out_max;
    pi->integ = 0.0f;
}

static inline float pi_update(FocPi_t *pi, float err, float dt)
{
    float out = pi->kp * err + pi->integ;

    /* Conditional integration (anti-windup) */
    if (!((out >= pi->out_max && err > 0.0f) ||
          (out <= pi->out_min && err < 0.0f)))
    {
        pi->integ += pi->ki * err * dt;
        if (pi->integ > pi->out_max)
        {
            pi->integ = pi->out_max;
        }
        else if (pi->integ < pi->out_min)
        {
            pi->integ = pi->out_min;
        }
    }

    out = pi->kp * err + pi->integ;
    if (out > pi->out_max)
    {
        out = pi->out_max;
    }
    else if (out < pi->out_min)
    {
        out = pi->out_min;
    }
    return out;
}

/* ------------------------------------------------------------------------- */
/* Minimal UART2 telemetry (blocking TX, 115200 8N1)                         */
/* ------------------------------------------------------------------------- */
static void uart_putc(char c)
{
    while (USART_GetFlagStatus(USART2, USART_FLAG_TXDE) == RESET)
    {
    }
    USART_SendData(USART2, (uint32_t)(uint8_t)c);
}

static void uart_str(const char *s)
{
    while (*s != '\0')
    {
        uart_putc(*s++);
    }
}

static void uart_u32(uint32_t v)
{
    char buf[10];
    uint8_t n = 0;

    if (v == 0U)
    {
        uart_putc('0');
        return;
    }
    while (v != 0U)
    {
        buf[n++] = (char)('0' + (v % 10U));
        v /= 10U;
    }
    while (n > 0U)
    {
        uart_putc(buf[--n]);
    }
}

static void uart_i32(int32_t v)
{
    if (v < 0)
    {
        uart_putc('-');
        uart_u32((uint32_t)(-v));
    }
    else
    {
        uart_u32((uint32_t)v);
    }
}

/* Print a value scaled by 10^dec, optionally forcing a '+' sign. */
static void uart_fixed(int32_t v, uint8_t dec, uint8_t force_sign)
{
    uint32_t p = 1U;
    uint8_t i;
    uint32_t frac;

    if (v < 0)
    {
        uart_putc('-');
        v = -v;
    }
    else if (force_sign != 0U)
    {
        uart_putc('+');
    }

    for (i = 0; i < dec; i++)
    {
        p *= 10U;
    }
    uart_u32((uint32_t)v / p);
    if (dec > 0U)
    {
        uart_putc('.');
        frac = (uint32_t)v % p;
        for (p /= 10U; p > 0U; p /= 10U)
        {
            uart_putc((char)('0' + (frac / p) % 10U));
        }
    }
}

static const char *state_name(uint32_t st)
{
    switch (st)
    {
    case FOC_ST_CALIB:     return "CALIB";
    case FOC_ST_WAIT_VBUS: return "WAIT_VBUS";
    case FOC_ST_ENCPWR:    return "ENCPWR";
    case FOC_ST_ARM:       return "ARM";
    case FOC_ST_ALIGN:     return "ALIGN";
    case FOC_ST_RUN:       return "RUN";
    case FOC_ST_FAULT:     return "FAULT";
    default:               return "?";
    }
}

static const char *fault_name(uint32_t f)
{
    switch (f)
    {
    case FOC_FAULT_NONE:             return "NONE";
    case FOC_FAULT_OVERCURRENT_SW:   return "SW_OVERCURRENT";
    case FOC_FAULT_BREAK:            return "HW_BREAK";
    case FOC_FAULT_HW_LATCH:         return "HW_LATCH";
    case FOC_FAULT_ENCPWR:           return "ENCPWR_FAULT";
    case FOC_FAULT_VBUS:             return "VBUS_RANGE";
    default:                         return "?";
    }
}

static void uart_print_status(void)
{
    uart_str("[");
    uart_u32((uint32_t)mwTick);
    uart_str("ms] st=");
    uart_str(state_name(s_state));
    uart_str(" fault=");
    uart_u32(s_fault);
    uart_str(" enc=");
    uart_i32(s_enc_total);
    uart_str(" pos=");
    uart_i32(g_foc_dbg.pos_counts);
    uart_str("/");
    uart_i32(g_foc_dbg.pos_target_counts);
    uart_str(" perr=");
    uart_i32(g_foc_dbg.pos_err_counts);
    uart_str(" rpm=");
    uart_fixed(g_foc_dbg.enc_rpm_x10, 1, 0);
    uart_str(" fs=");
    uart_fixed(g_foc_dbg.speed_filt_rpm_x10, 1, 0);
    uart_str(" fref=");
    uart_fixed(g_foc_dbg.speed_ref_rpm_x10, 1, 0);
    uart_str(" Iuvw=");
    uart_fixed(g_foc_dbg.iu_mA, 0, 1);
    uart_str(",");
    uart_fixed(g_foc_dbg.iv_mA, 0, 1);
    uart_str(",");
    uart_fixed(g_foc_dbg.iw_mA, 0, 1);
    uart_str("mA dq=");
    uart_fixed(g_foc_dbg.id_mA, 0, 1);
    uart_str(",");
    uart_fixed(g_foc_dbg.iq_mA, 0, 1);
    uart_str("mA ref=");
    uart_fixed(g_foc_dbg.id_ref_mA, 0, 1);
    uart_str(",");
    uart_fixed(g_foc_dbg.iq_ref_mA, 0, 1);
    uart_str("mA vdq=");
    uart_fixed(g_foc_dbg.vd_mV, 0, 1);
    uart_str(",");
    uart_fixed(g_foc_dbg.vq_mV, 0, 1);
    uart_str("mV Vbus=");
    uart_fixed(g_foc_dbg.vbus_mV / 10, 2, 0);
    uart_str("V NTC=");
    uart_u32((uint32_t)g_foc_dbg.ntc_mV);
    uart_str("mV V5=");
    uart_u32((uint32_t)g_foc_dbg.v5_mV);
    uart_str("mV fm=");
    uart_u32(g_foc_dbg.fault_mon_rd);
    uart_str(" ef=");
    uart_u32(g_foc_dbg.encpwr_fault_rd);
    uart_str("\r\n");
}

/* ------------------------------------------------------------------------- */
/* Compact machine-readable telemetry for the web app                         */
/* $M,state,fault,pos,target,err,theta,spd_rpm_x10,id_mA,iq_mA,vbus_mV,oc,align */
/* ------------------------------------------------------------------------- */
static void uart_send_telemetry(void)
{
    uart_str("$M,");
    uart_u32((uint32_t)s_state);
    uart_putc(',');
    uart_u32(s_fault);
    uart_putc(',');
    uart_i32(g_foc_dbg.pos_counts);
    uart_putc(',');
    uart_i32(g_foc_dbg.pos_target_counts);
    uart_putc(',');
    uart_i32(g_foc_dbg.pos_err_counts);
    uart_putc(',');
    uart_u32(g_foc_dbg.theta);
    uart_putc(',');
    uart_i32(g_foc_dbg.speed_filt_rpm_x10);
    uart_putc(',');
    uart_i32(g_foc_dbg.id_mA);
    uart_putc(',');
    uart_i32(g_foc_dbg.iq_mA);
    uart_putc(',');
    uart_i32(g_foc_dbg.vbus_mV);
    uart_putc(',');
    uart_u32(g_foc_dbg.oc_cnt);
    uart_putc(',');
    uart_u32((uint32_t)s_align_done);
    uart_str("\r\n");
}

static void uart_ack(const char *text)
{
    uart_str("$A,");
    uart_str(text);
    uart_str("\r\n");
}

static uint8_t parse_i32(const char *p, int32_t *out)
{
    int32_t sign = 1;
    int32_t val = 0;
    uint8_t digits = 0;

    while (*p == ' ')
    {
        p++;
    }
    if (*p == '-')
    {
        sign = -1;
        p++;
    }
    else if (*p == '+')
    {
        p++;
    }
    while ((*p >= '0') && (*p <= '9'))
    {
        int32_t d = (int32_t)(*p - '0');
        if (val > (2147483647 - d) / 10)
        {
            return 0U;
        }
        val = val * 10 + d;
        digits++;
        p++;
    }
    while (*p == ' ')
    {
        p++;
    }
    if ((*p != '\0') || (digits == 0U))
    {
        return 0U;
    }
    *out = sign * val;
    return 1U;
}

static void set_pos_target(int32_t target)
{
    uint32_t primask;

    if (target > POS_TARGET_LIMIT_COUNTS)
    {
        target = POS_TARGET_LIMIT_COUNTS;
    }
    else if (target < -POS_TARGET_LIMIT_COUNTS)
    {
        target = -POS_TARGET_LIMIT_COUNTS;
    }

    primask = __get_PRIMASK();
    __disable_irq();
    s_pos_target_counts = target;
    __set_PRIMASK(primask);
}

/*
 * Commands (ASCII lines ending with '\n'):
 *   $P,<counts>  absolute position target relative to aligned zero
 *   $S           hold current position (target = current position)
 *   $Q           request one telemetry line immediately
 * Replies begin with "$A,"
 */
static void handle_serial_command(const char *line)
{
    int32_t v;

    if (strncmp(line, "$P,", 3) == 0)
    {
        if (parse_i32(line + 3, &v) == 0U)
        {
            uart_ack("ERR,PARSE");
            return;
        }
        if (v > POS_TARGET_LIMIT_COUNTS)
        {
            v = POS_TARGET_LIMIT_COUNTS;
        }
        else if (v < -POS_TARGET_LIMIT_COUNTS)
        {
            v = -POS_TARGET_LIMIT_COUNTS;
        }
        if (s_state != FOC_ST_RUN)
        {
            uart_ack("ERR,STATE");
            return;
        }
        set_pos_target(v);
        uart_str("$A,OK,P,");
        uart_i32(v);
        uart_str("\r\n");
    }
    else if (strcmp(line, "$S") == 0)
    {
        if (s_state != FOC_ST_RUN)
        {
            uart_ack("ERR,STATE");
            return;
        }
        v = s_enc_total - s_pos_zero;
        set_pos_target(v);
        uart_str("$A,OK,S,");
        uart_i32(v);
        uart_str("\r\n");
    }
    else if (strcmp(line, "$Q") == 0)
    {
        uart_send_telemetry();
    }
    else
    {
        uart_ack("ERR,CMD");
    }
}

static void serial_poll_commands(void)
{
    while (s_rx_tail != s_rx_head)
    {
        char c = (char)s_rx_buf[s_rx_tail];
        uint16_t next;

        if ((uint16_t)(s_rx_tail + 1U) >= SERIAL_RX_SIZE)
        {
            next = 0U;
        }
        else
        {
            next = (uint16_t)(s_rx_tail + 1U);
        }
        s_rx_tail = next;

        if (c == '\r')
        {
            continue;
        }
        if (c == '\n')
        {
            s_cmd_line[s_cmd_len] = '\0';
            if (s_cmd_len > 0U)
            {
                handle_serial_command(s_cmd_line);
            }
            s_cmd_len = 0U;
        }
        else if (s_cmd_len < (SERIAL_LINE_MAX - 1U))
        {
            s_cmd_line[s_cmd_len++] = c;
        }
        else
        {
            s_cmd_len = 0U;
        }
    }
}

/* Called from USART2_IRQHandler (RXDNE) in n32h47x_48x_it.c */
void app_usart_rx_isr(void)
{
    uint8_t b = (uint8_t)(USART_ReceiveData(USART2) & 0xFFU);
    uint16_t next;

    if ((uint16_t)(s_rx_head + 1U) >= SERIAL_RX_SIZE)
    {
        next = 0U;
    }
    else
    {
        next = (uint16_t)(s_rx_head + 1U);
    }
    if (next != s_rx_tail)
    {
        s_rx_buf[s_rx_head] = b;
        s_rx_head = next;
    }
}

/* ------------------------------------------------------------------------- */
/* Sine lookup with linear interpolation                                      */
/* ------------------------------------------------------------------------- */
static inline float sin_phase(uint32_t ph)
{
    uint32_t idx = ph >> 21;                /* 0..2047 */
    uint32_t frac = (ph >> 9) & 0xFFFU;     /* 12-bit fraction */
    float y0 = k_foc_sin_lut[idx];
    float y1 = k_foc_sin_lut[idx + 1U];

    return y0 + (y1 - y0) * ((float)frac * (1.0f / 4096.0f));
}

/* ------------------------------------------------------------------------- */
/* Fault trip helpers                                                         */
/* ------------------------------------------------------------------------- */
static inline void trip_now(uint32_t reason)
{
    RUN_EN_CLR();
    TIM_EnableCtrlPwmOutputs(ATIM1, DISABLE);
    s_run_active = 0;
    s_ctrl_mode = CTRL_MODE_IDLE;
    s_fault_req = reason;
}

/* ------------------------------------------------------------------------- */
/* Current loop: Clarke/Park -> d/q PI -> inverse Park -> SVPWM               */
/* ------------------------------------------------------------------------- */
static void foc_current_step(uint16_t raw_iu, uint16_t raw_iv, uint16_t raw_iw,
                             uint32_t theta_phase,
                             float id_ref, float iq_ref, float w_e, float vbus,
                             float *id_out, float *iq_out,
                             float *vd_out, float *vq_out)
{
    float iu, iv, iw;
    float ialpha, ibeta;
    float s, c;
    float id, iq;
    float vd, vq;
    float valpha, vbeta;
    float va, vb, vc, vmax, vmin, voff, inv;
    float vmag_limit, mag2;
    int32_t cu, cv, cw;

    /* Engineering units, amps (positive inverter -> motor) */
    iu = (float)((int32_t)raw_iu - s_off_iu) * CURRENT_A_PER_COUNT * CURRENT_SIGN_U;
    iv = (float)((int32_t)raw_iv - s_off_iv) * CURRENT_A_PER_COUNT * CURRENT_SIGN_V;
    iw = (float)((int32_t)raw_iw - s_off_iw) * CURRENT_A_PER_COUNT * CURRENT_SIGN_W;

    /* Amplitude-invariant Clarke using all three sensors */
    ialpha = (2.0f * iu - iv - iw) * (1.0f / 3.0f);
    ibeta  = (iv - iw) * INV_SQRT3_F;

    s = sin_phase(theta_phase);
    c = sin_phase(theta_phase + PHASE_90);

    id =  ialpha * c + ibeta * s;
    iq = -ialpha * s + ibeta * c;

    if (vbus < 1.0f)
    {
        vbus = 1.0f;
    }
    /* Linear SVPWM limit with margin for bootstrap / deadtime */
    vmag_limit = vbus * INV_SQRT3_F * 0.95f;
    if (vmag_limit < 0.05f)
    {
        vmag_limit = 0.05f;
    }

    s_pi_id.out_min = -vmag_limit;
    s_pi_id.out_max =  vmag_limit;
    s_pi_iq.out_min = -vmag_limit;
    s_pi_iq.out_max =  vmag_limit;

    vd = pi_update(&s_pi_id, id_ref - id, PWM_TS);
    vq = pi_update(&s_pi_iq, iq_ref - iq, PWM_TS) + MOTOR_FLUX_WB * w_e;

    /* Vector limit */
    mag2 = vd * vd + vq * vq;
    if (mag2 > (vmag_limit * vmag_limit))
    {
        float scale = vmag_limit / sqrt_fast(mag2);
        vd *= scale;
        vq *= scale;
    }

    valpha = vd * c - vq * s;
    vbeta  = vd * s + vq * c;

    /* Phase voltages (amplitude invariant) */
    va = valpha;
    vb = -0.5f * valpha + SQRT3_2_F * vbeta;
    vc = -0.5f * valpha - SQRT3_2_F * vbeta;

    /* Min-max zero-sequence injection (SVPWM) */
    vmax = va;
    if (vb > vmax) vmax = vb;
    if (vc > vmax) vmax = vc;
    vmin = va;
    if (vb < vmin) vmin = vb;
    if (vc < vmin) vmin = vc;
    voff = -0.5f * (vmax + vmin);

    inv = 1.0f / vbus;
    cu = (int32_t)((0.5f + (va + voff) * inv) * (float)PWM_PERIOD + 0.5f);
    cv = (int32_t)((0.5f + (vb + voff) * inv) * (float)PWM_PERIOD + 0.5f);
    cw = (int32_t)((0.5f + (vc + voff) * inv) * (float)PWM_PERIOD + 0.5f);

    if (cu < 0) cu = 0;
    else if (cu > (int32_t)PWM_PERIOD) cu = (int32_t)PWM_PERIOD;
    if (cv < 0) cv = 0;
    else if (cv > (int32_t)PWM_PERIOD) cv = (int32_t)PWM_PERIOD;
    if (cw < 0) cw = 0;
    else if (cw > (int32_t)PWM_PERIOD) cw = (int32_t)PWM_PERIOD;

    TIM_SetCmp1(ATIM1, (uint16_t)cu);
    TIM_SetCmp2(ATIM1, (uint16_t)cv);
    TIM_SetCmp3(ATIM1, (uint16_t)cw);

    *id_out = id;
    *iq_out = iq;
    *vd_out = vd;
    *vq_out = vq;
}

/* ------------------------------------------------------------------------- */
/* ADC injected end-of-conversion hook (20 kHz from ATIM1 TRGO)               */
/* ------------------------------------------------------------------------- */
void app_adc_isr(void)
{
    uint16_t iu, iv, iw, vbus, ntc, v5;
    uint16_t enc_now;
    int16_t enc_delta;
    float vbus_f;
    uint32_t mode;

    /* ADC1 injected ranks: 1=IU(IN3), 2=IV(IN4), 3=IW(IN12) */
    iu = (uint16_t)(ADC1->JDAT1 & 0xFFFFU);
    iv = (uint16_t)(ADC1->JDAT2 & 0xFFFFU);
    iw = (uint16_t)(ADC1->JDAT3 & 0xFFFFU);
    /* ADC2 injected ranks: 1=VBUS(IN17), 2=NTC(IN13), 3=V5_MON(IN12) */
    vbus = (uint16_t)(ADC2->JDAT1 & 0xFFFFU);
    ntc  = (uint16_t)(ADC2->JDAT2 & 0xFFFFU);
    v5   = (uint16_t)(ADC2->JDAT3 & 0xFFFFU);

    s_raw_iu = iu;
    s_raw_iv = iv;
    s_raw_iw = iw;
    s_raw_vbus = vbus;
    s_raw_ntc = ntc;
    s_raw_v5 = v5;

    g_foc_dbg.raw_iu = iu;
    g_foc_dbg.raw_iv = iv;
    g_foc_dbg.raw_iw = iw;
    g_foc_dbg.raw_vbus = vbus;
    g_foc_dbg.raw_ntc = ntc;
    g_foc_dbg.raw_v5 = v5;
    g_foc_dbg.adc_isr_cnt++;

    /* Encoder sampled at 20 kHz so no count is ever missed */
    enc_now = (uint16_t)TIM_GetCnt(GTIM3);
    enc_delta = (int16_t)(enc_now - s_enc_last);
    s_enc_last = enc_now;
    s_enc_total += (int32_t)enc_delta;

    /* 1 kHz encoder speed measurement / filter (always running for telemetry) */
    if (++s_spd_div >= SPEED_LOOP_DIV)
    {
        int32_t d;
        float raw_speed;

        s_spd_div = 0U;
        d = s_enc_total - s_spd_last_count;
        s_spd_last_count = s_enc_total;
        raw_speed = (float)d * RAD_S_PER_COUNT_MS;
        s_speed_rad_s += SPEED_FILT_ALPHA * (raw_speed - s_speed_rad_s);

        g_foc_dbg.enc_count = (uint32_t)s_enc_total;
        g_foc_dbg.enc_delta_10ms = (uint32_t)(int32_t)d;
        g_foc_dbg.enc_rpm_x10 = (int32_t)d * 150;
        g_foc_dbg.speed_filt_rpm_x10 = (int32_t)(s_speed_rad_s * 95.49297f);
    }

    if (s_run_active == 0U)
    {
        return;
    }

    /* Software overcurrent check */
    {
        int32_t du = (int32_t)iu - s_off_iu;
        int32_t dv = (int32_t)iv - s_off_iv;
        int32_t dw = (int32_t)iw - s_off_iw;
        if (du < 0) du = -du;
        if (dv < 0) dv = -dv;
        if (dw < 0) dw = -dw;
        if ((du > OC_TRIP_COUNTS) || (dv > OC_TRIP_COUNTS) || (dw > OC_TRIP_COUNTS))
        {
            g_foc_dbg.oc_cnt++;
            trip_now(FOC_FAULT_OVERCURRENT_SW);
            return;
        }
    }

    vbus_f = (float)vbus * (VBUS_MV_PER_COUNT * 0.001f);
    mode = s_ctrl_mode;

    if (mode == CTRL_MODE_ALIGN)
    {
        uint32_t t = s_align_ticks;
        uint32_t theta;
        float id_m, iq_m, vd, vq;

        if (t < ALIGN_SETTLE1_TICKS)
        {
            theta = 0U;
        }
        else if (t < (ALIGN_SETTLE1_TICKS + ALIGN_SWEEP_TICKS))
        {
            float a = (float)(t - ALIGN_SETTLE1_TICKS) / (float)ALIGN_SWEEP_TICKS;
            theta = (uint32_t)(a * 4294967296.0f);
        }
        else
        {
            theta = 0U;
        }

        if (s_align_ticks < ALIGN_TOTAL_TICKS)
        {
            s_align_ticks++;
        }
        else
        {
            s_align_done = 1U;
        }

        foc_current_step(iu, iv, iw, theta, ALIGN_CURRENT_A, 0.0f, 0.0f,
                         vbus_f, &id_m, &iq_m, &vd, &vq);

        g_foc_dbg.id_mA = (int32_t)(id_m * 1000.0f);
        g_foc_dbg.iq_mA = (int32_t)(iq_m * 1000.0f);
        g_foc_dbg.id_ref_mA = (int32_t)(ALIGN_CURRENT_A * 1000.0f);
        g_foc_dbg.iq_ref_mA = 0;
        g_foc_dbg.vd_mV = (int32_t)(vd * 1000.0f);
        g_foc_dbg.vq_mV = (int32_t)(vq * 1000.0f);
        g_foc_dbg.theta = theta;
        g_foc_dbg.align_ticks = s_align_ticks;
        g_foc_dbg.align_done = s_align_done;
        g_foc_dbg.ctrl_mode = mode;
        g_foc_dbg.freq_mHz = 0;
        g_foc_dbg.pos_counts = s_enc_total - s_pos_zero;
    }
    else if (mode == CTRL_MODE_RUN)
    {
        uint32_t theta;
        float id_m, iq_m, vd, vq;

        /* Position loop at 500 Hz (every second speed tick) */
        if (++s_pos_div >= POS_LOOP_DIV)
        {
            int32_t c;
            int32_t perr;
            float perr_rad;

            s_pos_div = 0U;
            c = s_enc_total - s_pos_zero;
            perr = s_pos_target_counts - c;
            perr_rad = (float)perr * RAD_PER_COUNT;
            s_speed_ref_rad_s = pi_update(&s_pi_pos, perr_rad, POS_DT_S);

            g_foc_dbg.pos_counts = c;
            g_foc_dbg.pos_target_counts = s_pos_target_counts;
            g_foc_dbg.pos_err_counts = perr;
            g_foc_dbg.speed_ref_rpm_x10 = (int32_t)(s_speed_ref_rad_s * 95.49297f);
        }

        /* Speed loop at 1 kHz */
        if (s_spd_div == 0U)
        {
            s_iq_ref_A = pi_update(&s_pi_speed, s_speed_ref_rad_s - s_speed_rad_s,
                                   SPEED_DT_S);
        }

        /* Electrical angle from encoder, modulo one electrical revolution */
        {
            int32_t ec = s_enc_total - s_elec_offset;
            int32_t m = ec % ENC_COUNTS_PER_ELEC;
            if (m < 0)
            {
                m += ENC_COUNTS_PER_ELEC;
            }
            theta = (uint32_t)((float)m * 4294967.296f);
        }

        foc_current_step(iu, iv, iw, theta, 0.0f, s_iq_ref_A,
                         (float)POLE_PAIRS * s_speed_rad_s, vbus_f,
                         &id_m, &iq_m, &vd, &vq);

        g_foc_dbg.id_mA = (int32_t)(id_m * 1000.0f);
        g_foc_dbg.iq_mA = (int32_t)(iq_m * 1000.0f);
        g_foc_dbg.id_ref_mA = 0;
        g_foc_dbg.iq_ref_mA = (int32_t)(s_iq_ref_A * 1000.0f);
        g_foc_dbg.vd_mV = (int32_t)(vd * 1000.0f);
        g_foc_dbg.vq_mV = (int32_t)(vq * 1000.0f);
        g_foc_dbg.theta = theta;
        g_foc_dbg.ctrl_mode = mode;
        g_foc_dbg.freq_mHz = (int32_t)((float)POLE_PAIRS * s_speed_rad_s *
                                       15.91549431f); /* rad/s -> Hz *1000 */
        {
            float vmag = sqrt_fast(vd * vd + vq * vq);
            g_foc_dbg.amp_mV = (int32_t)(vmag * 1000.0f);
        }
        if (s_pos_div == 0U)
        {
            /* keep position telemetry fresh once per speed tick */
            int32_t c = s_enc_total - s_pos_zero;
            g_foc_dbg.pos_counts = c;
            g_foc_dbg.pos_target_counts = s_pos_target_counts;
            g_foc_dbg.pos_err_counts = s_pos_target_counts - c;
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Hardware break (FAULT_MON -> PB12) hook                                    */
/* ------------------------------------------------------------------------- */
void app_break_isr(void)
{
    g_foc_dbg.break_cnt++;
    if (s_run_active != 0U)
    {
        RUN_EN_CLR();
        TIM_EnableCtrlPwmOutputs(ATIM1, DISABLE);
        s_run_active = 0;
        s_ctrl_mode = CTRL_MODE_IDLE;
        s_fault_req = FOC_FAULT_BREAK;
    }

    /*
     * FAULT_MON is high until the safety latch is armed (power-up) and can
     * also stay high during a hardware fault. Either way the level-sensitive
     * break input would storm this ISR. Disable the break interrupt here and
     * clear pending flags; attempt_arm() re-enables it only after arming.
     */
    TIM_ConfigInt(ATIM1, TIM_INT_BREAK | TIM_INT_BREAK2 | TIM_INT_SYS_BREAK, DISABLE);
    TIM_ClearFlag(ATIM1, TIM_FLAG_BREAK | TIM_FLAG_BREAK2 | TIM_FLAG_SYS_BREAK);
    NVIC_ClearPendingIRQ(ATIM1_BRK_IRQn);
}

/* ------------------------------------------------------------------------- */
/* Engineering conversions                                                    */
/* ------------------------------------------------------------------------- */
static void update_measurements(void)
{
    int32_t vbus;

    g_foc_dbg.offset_iu = s_off_iu;
    g_foc_dbg.offset_iv = s_off_iv;
    g_foc_dbg.offset_iw = s_off_iw;

    g_foc_dbg.iu_mA = (int32_t)(((int32_t)s_raw_iu - s_off_iu) * CURRENT_MA_PER_COUNT * CURRENT_SIGN_U);
    g_foc_dbg.iv_mA = (int32_t)(((int32_t)s_raw_iv - s_off_iv) * CURRENT_MA_PER_COUNT * CURRENT_SIGN_V);
    g_foc_dbg.iw_mA = (int32_t)(((int32_t)s_raw_iw - s_off_iw) * CURRENT_MA_PER_COUNT * CURRENT_SIGN_W);

    vbus = (int32_t)((float)s_raw_vbus * VBUS_MV_PER_COUNT);
    g_foc_dbg.vbus_mV = vbus;
    g_foc_dbg.ntc_mV = (int32_t)((float)s_raw_ntc * (ADC_VREF_MV / ADC_FULL_SCALE));
    g_foc_dbg.v5_mV = (int32_t)((float)s_raw_v5 * V5_MV_PER_COUNT);
}

/* ------------------------------------------------------------------------- */
/* Arming sequence                                                            */
/* ------------------------------------------------------------------------- */
static uint8_t attempt_arm(void)
{
    uint32_t fm;
    uint32_t ef;

    g_foc_dbg.arm_try_cnt++;
    RUN_EN_CLR();

    /* ENCPWR_FAULT (PB11) must be high (no fault) for SAFE_CLEAR_N */
    ef = ENCPWR_FAULT_READ();
    g_foc_dbg.encpwr_fault_rd = ef;
    if (ef == 0U)
    {
        return 0U;
    }

    /* Rising edge on FAULT_CLR latches ARM_Q=1 (FAULT_MON -> 0) */
    FAULT_CLR_CLR();
    SysTick_Delayms(2);
    FAULT_CLR_SET();
    SysTick_Delayms(2);

    fm = FAULT_MON_READ();
    g_foc_dbg.fault_mon_rd = fm;
    if (fm != 0U)
    {
        return 0U;
    }

    /* Break input is now inactive: clear break flags and re-enable PWM */
    TIM_ClearFlag(ATIM1, TIM_FLAG_BREAK | TIM_FLAG_BREAK2 | TIM_FLAG_SYS_BREAK);
    TIM_ConfigInt(ATIM1, TIM_INT_BREAK | TIM_INT_BREAK2 | TIM_INT_SYS_BREAK, ENABLE);
    NVIC_ClearPendingIRQ(ATIM1_BRK_IRQn);
    TIM_SetCmp1(ATIM1, (uint16_t)(PWM_PERIOD / 2U));
    TIM_SetCmp2(ATIM1, (uint16_t)(PWM_PERIOD / 2U));
    TIM_SetCmp3(ATIM1, (uint16_t)(PWM_PERIOD / 2U));
    TIM_EnableCtrlPwmOutputs(ATIM1, ENABLE);
    SysTick_Delayms(1);

    /* Reset control state and start closed-loop alignment */
    __disable_irq();
    pi_reset(&s_pi_id);
    pi_reset(&s_pi_iq);
    pi_reset(&s_pi_speed);
    pi_reset(&s_pi_pos);
    s_speed_ref_rad_s = 0.0f;
    s_iq_ref_A = 0.0f;
    s_speed_rad_s = 0.0f;
    s_spd_last_count = s_enc_total;
    s_spd_div = 0U;
    s_pos_div = 0U;
    s_pos_zero = s_enc_total;
    s_pos_target_counts = 0;
    s_align_ticks = 0U;
    s_align_done = 0U;
    s_fault_req = FOC_FAULT_NONE;
    s_ctrl_mode = CTRL_MODE_ALIGN;
    s_run_active = 1U;
    __enable_irq();

    RUN_EN_SET();
    RUN_LED_ON();
    return 1U;
}

static void enter_fault(uint32_t reason)
{
    s_run_active = 0U;
    s_ctrl_mode = CTRL_MODE_IDLE;
    RUN_EN_CLR();
    RUN_LED_OFF();
    TIM_EnableCtrlPwmOutputs(ATIM1, DISABLE);
    s_fault_req = FOC_FAULT_NONE;
    s_fault = reason;
    s_state = FOC_ST_FAULT;
    g_foc_dbg.fault = reason;
    g_foc_dbg.state = s_state;

    uart_str("!!! FAULT: ");
    uart_str(fault_name(reason));
    uart_str(" (RUN_EN=0, PWM outputs disabled)\r\n");
}

/* ------------------------------------------------------------------------- */
/* Init                                                                       */
/* ------------------------------------------------------------------------- */
void foc_app_init(void)
{
    TIM_BDTRInitType bdtr;

    /* Serial RX: USART2 RXDNE interrupt feeds the command ring buffer */
    s_rx_head = 0U;
    s_rx_tail = 0U;
    s_cmd_len = 0U;
    USART_ClrFlag(USART2, USART_FLAG_RXDNE);
    USART_ConfigInt(USART2, USART_INT_RXDNE, ENABLE);

    /*
     * Reduce ATIM1 deadtime from ~1 us to ~200 ns. The FD6288T already adds
     * its own deadtime, and at low voltage commands the deadtime voltage
     * error otherwise distorts the output vector.
     */
    TIM_InitBkdtStruct(&bdtr);
    bdtr.OSSRState = TIM_OSSR_STATE_ENABLE;
    bdtr.OSSIState = TIM_OSSI_STATE_ENABLE;
    bdtr.DeadTime = 48;   /* 48 * (1/240 MHz) = 200 ns */
    bdtr.Break = TIM_BREAK_IN_ENABLE;
    bdtr.BreakPolarity = TIM_BREAK_POLARITY_HIGH;
    TIM_ConfigBkdt(ATIM1, &bdtr);

    RUN_EN_CLR();
    FAULT_CLR_CLR();
    RUN_LED_OFF();
    ENCPWR_EN_CLR();
    TIM_EnableCtrlPwmOutputs(ATIM1, DISABLE);
    TIM_ClearFlag(ATIM1, TIM_FLAG_BREAK | TIM_FLAG_BREAK2 | TIM_FLAG_SYS_BREAK);

    /* Encoder state */
    s_enc_last = (uint16_t)TIM_GetCnt(GTIM3);
    s_enc_total = 0;
    s_spd_last_count = 0;
    s_speed_rad_s = 0.0f;
    s_spd_div = 0U;
    s_pos_div = 0U;
    s_pos_zero = 0;
    s_pos_target_counts = 0;
    s_elec_offset = 0;
    s_align_ticks = 0U;
    s_align_done = 0U;
    s_ctrl_mode = CTRL_MODE_IDLE;
    g_foc_dbg.enc_count = 0U;
    g_foc_dbg.enc_rpm_x10 = 0;
    g_foc_dbg.speed_filt_rpm_x10 = 0;
    g_foc_dbg.speed_ref_rpm_x10 = 0;
    g_foc_dbg.pos_counts = 0;
    g_foc_dbg.pos_target_counts = 0;
    g_foc_dbg.pos_err_counts = 0;
    g_foc_dbg.elec_offset_counts = 0;

    /* Current / speed / position controllers */
    pi_init(&s_pi_id, CUR_KP_V_PER_A, CUR_KI_V_PER_A_S, -13.0f, 13.0f);
    pi_init(&s_pi_iq, CUR_KP_V_PER_A, CUR_KI_V_PER_A_S, -13.0f, 13.0f);
    pi_init(&s_pi_speed, SPEED_KP_A_PER_RADS, SPEED_KI_A_PER_RADS2,
            -IQ_LIMIT_A, IQ_LIMIT_A);
    pi_init(&s_pi_pos, POS_KP_1_S, POS_KI_1_S2,
            -POS_SPEED_LIMIT_RAD_S, POS_SPEED_LIMIT_RAD_S);
    s_speed_ref_rad_s = 0.0f;
    s_iq_ref_A = 0.0f;

    /* Current-zero calibration state */
    s_cal_n = 0U;
    s_cal_iu = 0;
    s_cal_iv = 0;
    s_cal_iw = 0;
    s_cal_t = mwTick;
    s_last_ms = mwTick;
    s_print_t = mwTick;
    s_telem_t = mwTick;
    s_state = FOC_ST_CALIB;
    s_fault = FOC_FAULT_NONE;
    s_run_active = 0U;
    g_foc_dbg.state = s_state;
    g_foc_dbg.fault = FOC_FAULT_NONE;

    uart_str("\r\n=== PMSM FOC 3-loop (position/speed/current) ===\r\n");
    uart_str("PMSM 8 poles, 4 pole pairs, 24V, 3000rpm, 4A, enc 1000 lines\r\n");
    uart_str("20kHz current / 1kHz speed / 500Hz position, 20kHz PWM+ADC\r\n");
    uart_str("Serial 115200: telem $M,...  cmd $P,<counts> | $S | $Q\r\n");
}

/* ------------------------------------------------------------------------- */
/* Run-state fault supervision                                                */
/* ------------------------------------------------------------------------- */
static uint8_t run_fault_check(void)
{
    uint32_t fm;
    uint32_t ef;

    if (s_fault_req != FOC_FAULT_NONE)
    {
        enter_fault(s_fault_req);
        return 1U;
    }

    fm = FAULT_MON_READ();
    g_foc_dbg.fault_mon_rd = fm;
    ef = ENCPWR_FAULT_READ();
    g_foc_dbg.encpwr_fault_rd = ef;

    if (fm != 0U)
    {
        enter_fault(FOC_FAULT_HW_LATCH);
        return 1U;
    }
    if (ef == 0U)
    {
        enter_fault(FOC_FAULT_ENCPWR);
        return 1U;
    }
    if ((g_foc_dbg.vbus_mV < VBUS_RUN_MIN_MV) || (g_foc_dbg.vbus_mV > VBUS_RUN_MAX_MV))
    {
        enter_fault(FOC_FAULT_VBUS);
        return 1U;
    }
    return 0U;
}

/* ------------------------------------------------------------------------- */
/* Main loop                                                                  */
/* ------------------------------------------------------------------------- */
void foc_app_loop(void)
{
    uint32_t now = mwTick;
    uint32_t ef;

    /* Host commands from serial RX ring buffer */
    serial_poll_commands();

    /* 1 ms periodic measurement (encoder is handled in the ADC ISR) */
    if (now != s_last_ms)
    {
        s_last_ms = now;
        update_measurements();
    }

    /* Machine-readable telemetry: 50 Hz while aligning/running */
    {
        uint32_t period = ((s_state == FOC_ST_RUN) || (s_state == FOC_ST_ALIGN))
                        ? TELEM_FAST_MS : TELEM_SLOW_MS;
        if ((uint32_t)(now - s_telem_t) >= period)
        {
            s_telem_t = now;
            uart_send_telemetry();
        }
    }

    switch (s_state)
    {
    case FOC_ST_CALIB:
        /* Average 100 samples with RUN_EN=0 -> current sensor zero offsets */
        if ((uint32_t)(now - s_cal_t) >= 1U)
        {
            s_cal_t = now;
            s_cal_iu += (int32_t)s_raw_iu;
            s_cal_iv += (int32_t)s_raw_iv;
            s_cal_iw += (int32_t)s_raw_iw;
            s_cal_n++;
            if (s_cal_n >= 100U)
            {
                s_off_iu = s_cal_iu / 100;
                s_off_iv = s_cal_iv / 100;
                s_off_iw = s_cal_iw / 100;
                uart_str("Current zero offsets: IU=");
                uart_i32(s_off_iu);
                uart_str(" IV=");
                uart_i32(s_off_iv);
                uart_str(" IW=");
                uart_i32(s_off_iw);
                uart_str("\r\n");
                uart_print_status();

                s_state = FOC_ST_WAIT_VBUS;
                g_foc_dbg.state = s_state;
                s_state_t = now;
                s_print_t = now;
            }
        }
        break;

    case FOC_ST_WAIT_VBUS:
        if ((g_foc_dbg.vbus_mV >= VBUS_MIN_MV) && (g_foc_dbg.vbus_mV <= VBUS_MAX_MV))
        {
            ENCPWR_EN_SET();
            uart_str("Bus voltage OK, enabling encoder 5V (ENCPWR_EN=1)\r\n");
            s_state = FOC_ST_ENCPWR;
            g_foc_dbg.state = s_state;
            s_state_t = now;
            s_print_t = now;
        }
        else if ((uint32_t)(now - s_print_t) >= 500U)
        {
            s_print_t = now;
            uart_str("Waiting for bus voltage (need 10..33 V)...\r\n");
            uart_print_status();
        }
        break;

    case FOC_ST_ENCPWR:
        if ((uint32_t)(now - s_state_t) >= 20U)
        {
            ef = ENCPWR_FAULT_READ();
            g_foc_dbg.encpwr_fault_rd = ef;
            if (ef != 0U)
            {
                uart_str("Encoder 5V switch OK (ENCPWR_FAULT=1), arming...\r\n");
                s_arm_next = now;
                s_state = FOC_ST_ARM;
                g_foc_dbg.state = s_state;
                s_print_t = now;
            }
            else if ((uint32_t)(now - s_print_t) >= 500U)
            {
                s_print_t = now;
                uart_str("Waiting encoder 5V OK (ENCPWR_FAULT=0)...\r\n");
            }
        }
        break;

    case FOC_ST_ARM:
        if ((int32_t)(now - s_arm_next) >= 0)
        {
            s_arm_next = now + 500U;
            if (attempt_arm() != 0U)
            {
                s_run_start_ms = now;
                s_print_t = now;
                s_state = FOC_ST_ALIGN;
                g_foc_dbg.state = s_state;
                uart_str("ARMED + RUN_EN=1: aligning encoder offset (~1.6 s)...\r\n");
            }
            else
            {
                uart_str("Arm attempt failed: FAULT_MON=");
                uart_u32(g_foc_dbg.fault_mon_rd);
                uart_str(" ENCPWR_FAULT=");
                uart_u32(g_foc_dbg.encpwr_fault_rd);
                uart_str(" Vbus_mV=");
                uart_i32(g_foc_dbg.vbus_mV);
                uart_str("\r\n");
            }
        }
        break;

    case FOC_ST_ALIGN:
        g_foc_dbg.run_ms = now - s_run_start_ms;

        if (run_fault_check() != 0U)
        {
            break;
        }

        if ((uint32_t)(now - s_print_t) >= 1000U)
        {
            s_print_t = now;
            uart_print_status();
        }

        if (s_align_done != 0U)
        {
            int32_t align_count = s_enc_total;
            uint32_t primask;

            primask = __get_PRIMASK();
            __disable_irq();
            s_elec_offset = align_count;
            s_pos_zero = align_count;
            s_pos_target_counts =
                (int32_t)(POS_TARGET_REV * (float)ENC_COUNTS_PER_REV + 0.5f);
            s_spd_last_count = align_count;
            s_speed_rad_s = 0.0f;
            s_spd_div = 0U;
            s_pos_div = 0U;
            pi_reset(&s_pi_id);
            pi_reset(&s_pi_iq);
            pi_reset(&s_pi_speed);
            pi_reset(&s_pi_pos);
            s_speed_ref_rad_s = 0.0f;
            s_iq_ref_A = 0.0f;
            s_ctrl_mode = CTRL_MODE_RUN;
            __set_PRIMASK(primask);

            g_foc_dbg.elec_offset_counts = align_count;
            g_foc_dbg.pos_counts = 0;
            g_foc_dbg.pos_target_counts = s_pos_target_counts;
            g_foc_dbg.pos_err_counts = s_pos_target_counts;

            s_state = FOC_ST_RUN;
            g_foc_dbg.state = s_state;
            s_print_t = now;

            uart_str("ALIGNED: elec offset enc=");
            uart_i32(align_count);
            uart_str(" -> 3-loop position control, target=");
            uart_i32(s_pos_target_counts);
            uart_str(" counts\r\n");
        }
        break;

    case FOC_ST_RUN:
        g_foc_dbg.run_ms = now - s_run_start_ms;

        if (run_fault_check() != 0U)
        {
            break;
        }

        if ((uint32_t)(now - s_print_t) >= 1000U)
        {
            s_print_t = now;
            uart_print_status();
        }
        break;

    case FOC_ST_FAULT:
    default:
        if ((uint32_t)(now - s_print_t) >= 1000U)
        {
            s_print_t = now;
            GPIO_TogglePin(GPIOB, GPIO_PIN_6);
            uart_str("FAULT latched: ");
            uart_str(fault_name(s_fault));
            uart_str(" (reset MCU to retry)\r\n");
            uart_print_status();
        }
        break;
    }
}
