/**
 * @file foc_app.h
 * @brief PMSM FOC 3-loop application (position / speed / current d-q + encoder)
 */
#ifndef __FOC_APP_H__
#define __FOC_APP_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Run states (mirrored into g_foc_dbg.state for debugger inspection) */
typedef enum
{
    FOC_ST_CALIB = 0,
    FOC_ST_WAIT_VBUS,
    FOC_ST_ENCPWR,
    FOC_ST_ARM,
    FOC_ST_RUN,
    FOC_ST_FAULT,
    FOC_ST_ALIGN
} FocState_t;

/* Fault codes */
typedef enum
{
    FOC_FAULT_NONE = 0,
    FOC_FAULT_OVERCURRENT_SW = 1,
    FOC_FAULT_BREAK = 2,
    FOC_FAULT_HW_LATCH = 3,
    FOC_FAULT_ENCPWR = 4,
    FOC_FAULT_VBUS = 5
} FocFault_t;

/* Live debug view (inspected over SWD / UART) */
typedef struct
{
    volatile uint32_t state;
    volatile uint32_t fault;
    volatile uint16_t raw_iu;
    volatile uint16_t raw_iv;
    volatile uint16_t raw_iw;
    volatile uint16_t raw_vbus;
    volatile uint16_t raw_ntc;
    volatile uint16_t raw_v5;
    volatile int32_t  offset_iu;
    volatile int32_t  offset_iv;
    volatile int32_t  offset_iw;
    volatile int32_t  iu_mA;
    volatile int32_t  iv_mA;
    volatile int32_t  iw_mA;
    volatile int32_t  vbus_mV;
    volatile int32_t  ntc_mV;
    volatile int32_t  v5_mV;
    volatile uint32_t enc_count;
    volatile int32_t  enc_rpm_x10;
    volatile int32_t  freq_mHz;
    volatile int32_t  amp_mV;
    volatile uint32_t theta;
    volatile uint32_t adc_isr_cnt;
    volatile uint32_t break_cnt;
    volatile uint32_t oc_cnt;
    volatile uint32_t run_ms;
    volatile uint32_t arm_try_cnt;
    volatile uint32_t enc_delta_10ms;
    volatile uint32_t fault_mon_rd;
    volatile uint32_t encpwr_fault_rd;
    /* --- 3-loop FOC telemetry (appended, existing offsets unchanged) --- */
    volatile int32_t  id_mA;
    volatile int32_t  iq_mA;
    volatile int32_t  id_ref_mA;
    volatile int32_t  iq_ref_mA;
    volatile int32_t  vd_mV;
    volatile int32_t  vq_mV;
    volatile int32_t  speed_filt_rpm_x10;
    volatile int32_t  speed_ref_rpm_x10;
    volatile int32_t  pos_counts;
    volatile int32_t  pos_target_counts;
    volatile int32_t  pos_err_counts;
    volatile int32_t  elec_offset_counts;
    volatile uint32_t align_ticks;
    volatile uint32_t ctrl_mode;
    volatile uint32_t align_done;
} FocDebug_t;

extern volatile FocDebug_t g_foc_dbg;

void foc_app_init(void);
void foc_app_loop(void);

/* Hooks called from the generated interrupt handlers (user-code regions only) */
void app_adc_isr(void);
void app_break_isr(void);
void app_usart_rx_isr(void);

#ifdef __cplusplus
}
#endif

#endif /* __FOC_APP_H__ */
