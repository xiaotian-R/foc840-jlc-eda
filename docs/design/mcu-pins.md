# U700 主控全脚表

N32H473CEU7（C55638834）采用 UQFN48 封装。表中包含全部 48 个外围引脚和 49 号裸露接地焊盘。网络名按 P18 原生图页核对，复用和外设列给出本板设计的配置。

方向 P 表示电源、地或参考，A 表示模拟输入，I 和 O 表示数字输入和输出，I/O 表示双向，NC 表示原理图物理脚明确未连接。手册页为 N32H473 系列数据手册 V1.2.0 的原表索引。[国民技术 N32H473 数据手册](https://www.nationstech.com/uploads/Microcontrollers/N32H47xxx_V1.2.0/2-Datasheet/EN_DS_N32H473_Series_Datasheet_V1.2.0.pdf)

| 物理脚 | 手册脚名 | 终版网名 | 方向 | AF | 外设或连接 | 手册页 |
|---:|---|---|---|---|---|---:|
| 1 | VBAT | `VCC3V3` | P | — | VBAT 无电池，接3.3V | 46 |
| 2 | PC13 | `HALL_W_3V` | I | — | GPIOC / EXTI13 双边沿 | 46 |
| 3 | PC14-OSC32_IN | `NC` | NC | — | 空置，不接实体导线 | 46 |
| 4 | PC15-OSC32_OUT | `NC` | NC | — | 空置，不接实体导线 | 46 |
| 5 | PH0-OSC_IN | `NC` | NC | — | 空置，不接实体导线 | 47 |
| 6 | PH1-OSC_OUT | `NC` | NC | — | 空置，不接实体导线 | 47 |
| 7 | PH6-NRST | `NRST` | I/O | — | 外部低有效复位，SWD 共用 | 47 |
| 8 | PA0-WKUP1 | `IU_ADC` | A | — | ADC1_IN3 / 同步注入，序列1 | 48 |
| 9 | PA1 | `IV_ADC` | A | — | ADC2_IN4 / 同步注入，序列1 | 48 |
| 10 | PA2 | `USART2_TX` | O | AF5 | USART2_TX | 49 |
| 11 | PA3 | `USART2_RX` | I | AF5 | USART2_RX | 49 |
| 12 | PA4 | `ARM_CLK` | O | — | GPIOA 输出正向置许可脉冲 | 49 |
| 13 | PA5 | `TEMP_ADC` | A | — | ADC2_IN13 / 常规，后台温度 | 49 |
| 14 | PA6 | `SENS5_ADC` | A | — | ADC2_IN0 / 常规，后台传感器供电 | 49 |
| 15 | PA7 | `NC` | NC | — | 空置，不接实体导线 | 50 |
| 16 | PC4 | `NC` | NC | — | 空置，不接实体导线 | 50 |
| 17 | PB0 | `IW_ADC` | A | — | ADC3_IN12 / 同步注入，序列1 | 50 |
| 18 | PB1 | `NC` | NC | — | 空置，不接实体导线 | 50 |
| 19 | PB2 | `BRAKE_REQ` | O | — | GPIOB 输出高电平请求制动 | 50 |
| 20 | VREF+ | `VCC3V3` | P | — | VREF+ 由外部VDDA同源3.3V供给，停用片内VREFBUF输出 | 51 |
| 21 | VDDA | `VCC3V3` | P | — | VDDA 模拟电源，连续铜皮短分支 | 51 |
| 22 | PB10 | `FAULT_N` | I | AF5 | ATIM1_BKIN / 低电平禁止输出 | 52 |
| 23 | VDD | `VCC3V3` | P | — | VDD 数字电源 | 52 |
| 24 | PB11 | `NC` | NC | — | 空置，不接实体导线 | 52 |
| 25 | PB12 | `VBUS_ADC` | A | — | ADC4_IN1 / 独立常规，后台母线 | 53 |
| 26 | PB13 | `PWM_UL` | O | AF5 | ATIM1_CH1N | 53 |
| 27 | PB14 | `PWM_VL` | O | AF5 | ATIM1_CH2N | 53 |
| 28 | PB15 | `PWM_WL` | O | AF5 | ATIM1_CH3N | 53 |
| 29 | PC6 | `ENCZ_3V` | I | — | GPIOC / EXTI6 上升沿，锁存计数 | 54 |
| 30 | PA8 | `PWM_UH` | O | AF3 | ATIM1_CH1 | 55 |
| 31 | PA9 | `PWM_VH` | O | AF3 | ATIM1_CH2 | 56 |
| 32 | PA10 | `PWM_WH` | O | AF3 | ATIM1_CH3 | 56 |
| 33 | PA11 | `NC` | NC | — | 空置，不接实体导线 | 56 |
| 34 | PA12 | `NC` | NC | — | 空置，不接实体导线 | 56 |
| 35 | VDD | `VCC3V3` | P | — | VDD 数字电源 | 56 |
| 36 | PA13 | `SWDIO` | I/O | AF0 | SYS / SWDIO | 56 |
| 37 | PA14 | `SWCLK` | I | AF0 | SYS / SWCLK | 57 |
| 38 | PA15 | `NC` | NC | — | 空置，不接实体导线 | 57 |
| 39 | PC10 | `HALL_U_3V` | I | — | GPIOC / EXTI10 双边沿 | 57 |
| 40 | PC11 | `HALL_V_3V` | I | — | GPIOC / EXTI11 双边沿 | 57 |
| 41 | PB3 | `NC` | NC | — | 空置，不接实体导线 | 60 |
| 42 | PB4 | `NC` | NC | — | 空置，不接实体导线 | 60 |
| 43 | PB5 | `NC` | NC | — | 空置，不接实体导线 | 60 |
| 44 | PB6 | `ENCA_3V` | I | AF3 | GTIM3_CH1 正交编码器输入 TI1 | 60 |
| 45 | PB7 | `ENCB_3V` | I | AF3 | GTIM3_CH2 正交编码器输入 TI2 | 60 |
| 46 | PB8-BOOT0 | `BOOT0` | I | — | PB8-BOOT0 / 主 Flash 启动 | 61 |
| 47 | PB9 | `NC` | NC | — | 空置，不接实体导线 | 61 |
| 48 | VDD | `VCC3V3` | P | — | VDD 数字电源 | 61 |
| 49 | VSS (EP) | `GND` | P | — | 接地裸焊盘。直接焊接至连续数字/模拟参考地 | 38 |

上电时由硬件保持栅驱禁止。设计在初始化 PWM、同步采样及故障监测后，通过 ARM_CLK 的有效上升沿置位许可。详细路径见[系统与控制信号](README.md)。
