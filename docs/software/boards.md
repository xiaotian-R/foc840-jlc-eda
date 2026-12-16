# FOC840 与 B4 的板卡差异

**先看主控位号。** 本仓库的最新硬件为 FOC840 v0.1.0（U700），N32Studio 软件示例的配套硬件为 B4（U301）。两者都用 N32H473CEU7、FD6288T 和 CC6920SO-20A。主控型号相同，板级接口分配不同。

| 资料 | FOC840 v0.1.0 | B4 |
|---|---|---|
| 电路 | [21 页原理图](../schematic/FOC840.pdf) · [MCU 全脚表](../design/mcu-pins.md) | [15 页原理图](../../firmware/B4/docs/schematic/PMSM_FOC_Schematic.pdf) · [生成的 GPIO](../../firmware/B4/USER/src/n32h47x_48x_cfg.c#L201-L340) |
| 可编辑工程 | [FOC840.eprj3](../../hardware/FOC840/FOC840.eprj3) | [FOC_N32H473_PCB_B4.zip](../../firmware/B4/hardware/FOC_N32H473_PCB_B4.zip) |
| 电机依据 | [840 设计需求](../../reproduce/01_需求与设计规范/产品需求.md)，24 V、78 W、4000 rpm、4.5 A | [上游参数图中的 PMSM 列](../../firmware/B4/docs/images/motor_params.png)，24 V、64 W、3000 rpm、4 A |
| 软件范围 | 下表为设计分配，尚需移植与样机验证 | [N32Studio 工程与 Web 控制台](../../firmware/B4/README.md)，保留原控制参数与启动行为 |

## 哪些接口可以沿用

| 功能 | FOC840 v0.1.0 · U700 | B4 · U301 |
|---|---|---|
| 六路 PWM | PA8 / PA9 / PA10 与 PB13 / PB14 / PB15 | 相同引脚，ATIM1 三路互补输出 |
| USART2 | PA2 TX、PA3 RX | 相同引脚，115200 8N1 |
| 主时钟 | 内部 HSI 8 MHz，目标 160 MHz，PH0/PH1 未接 | 外部 HSE 8 MHz，配置为 240 MHz |
| U / V / W 电流 | PA0 / PA1 / **PB0**，设计为 ADC1、ADC2、ADC3 同步注入 | PA0 / PA1 / **PB1**，ADC1 注入序列依次读取三相 |
| 母线电压 | **PB12**，ADC4，分压 1/11 | **PA4**，ADC2，分压 6.8/124.8 |
| 温度与传感器 5 V | PA5、PA6 | PA5、PB2 |
| 编码器 A / B / Z | **PB6 / PB7 / PC6** | **PA11 / PA12 / PC13**。位置环读取 AB 计数，Z 中断仅清标志 |
| Hall U / V / W | PC10 / PC11 / PC13 | PA6 / PA7 / PB0，作为 GPIO 输入 |
| 保护与许可 | **PB10** 接低有效 `FAULT_N`，PA4 输出 `ARM_CLK`，PB2 请求制动 | **PB12** 接高有效 `FAULT_BKIN`，PB10 输出 `ENCPWR_EN`。PC4、PC6 分别输出 `RUN_EN`、`FAULT_CLR`，PB7 读 `FAULT_MON` |

例如，B4 软件把 PB10 当作编码器电源使能输出，FOC840 却将同一个脚接到故障输入。直接使用 B4 配置会让输出脚驱动故障网络。B4 依赖的外部晶振也未接到 FOC840。**请勿在 FOC840 上直接烧录 B4 固件。**

## 从电流采样读懂两套设计

两个项目的三相电流调理标称增益都是 60 mV/A。FOC840 的 P12 用 1.8 kΩ 与 2.7 kΩ 分压，B4 使用 10 kΩ 与 15 kΩ。按零电流 1.50 V 和正方向 15 A 计算，ADC 端约为 2.40 V。这个数值是电路计算结果。

[B4 代码](../../firmware/B4/USER/src/foc_app.c#L816-L845) 直接取 ADC1 的 JDAT1、JDAT2、JDAT3。FOC840 则把 W 相移到 PB0，三相分属三组 ADC。即使模拟增益一致，也需要重新配置触发、采样序列和结果读取。[FOC840 计算依据](../design/calculations.md) · [B4 ADC 配置](../../firmware/B4/USER/src/n32h47x_48x_cfg.c#L401-L457)

## 如果继续移植

1. 从 [FOC840 引脚表](../design/mcu-pins.md) 新建独立 N32Cube 配置。先处理时钟、GPIO 方向、故障极性和硬件许可，核对上电与复位时的禁止输出状态。
2. 按新时钟重算定时器、死区和采样窗口，更新母线比例、编码器引脚、5 V 检测和制动请求逻辑。重新核对 840 的电机参数和控制限幅。
3. 分别验证保护动作、采样时序、编码器计数与串口遥测。完成独立实板验证后，再标注 FOC840 的运行状态。

可在仓库根目录运行 `python -B tools/verify_boards.py`，离线对照 B4 的 N32Cube 引脚分配、B4 PCB 焊盘网络、FOC840 全脚表和冻结连接表。该检查覆盖 B4 配置的 32 个引脚，无法代替带电验证。

[硬件设计](../design/README.md) · [B4 软件工程](../../firmware/B4/README.md) · [合并核验记录](../../verification/firmware.md)
