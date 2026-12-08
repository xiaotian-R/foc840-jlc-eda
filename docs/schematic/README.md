# 原理图阅读索引

[打开全部 21 页原生导出 PDF](FOC840.pdf) · [查询普通跨页信号的物理端点](cross-page-signals.csv)

首页两张图展示的是同一条控制链。P18 的 MCU U700 第 30 脚发出 `PWM_UH`，P15 的 U440 第 2 脚接收该信号。硬件许可生效时，U440 第 18 脚通过 `UH_GATE_IN` 驱动 P2 的 U100 第 1 脚。U100 第 19 脚通过 `DRV_U_H` 接到 P3 的 R120 第 1 脚，再经 R120 接到 Q101 第 4 脚。沿这一条线可以查看主控、许可、栅极驱动和功率管各自的职责。

## 图页

图页号取自 `.eprj3` 关联的原生图纸，PDF 页码通过图框内的图页标识和页内标题核对。PDF 下载后可以按表中页码跳转。普通跨页入口数按本页实际可见端口计。

| 原生图页 | 终审 PDF 页码 | 模块 | 本页读图要点 | 普通跨页入口数 |
|---|---:|---|---|---:|
| [P1](../../hardware/FOC840/sch/Schematic1/P1.esch2) | [1](FOC840.pdf#page=1) | 直流输入与储能 | 24 V 经 F100 进入母线。C100–C107 并联储能，R100 设置功率地与信号地的单点连接。 | 0 |
| [P2](../../hardware/FOC840/sch/Schematic1/P2.esch2) | [2](FOC840.pdf#page=2) | 三相栅极驱动 | 左侧六路 PWM 分别驱动 U、V、W 三相上下桥。右侧每相自举电容跨接 VB 与对应的 VS。 | 15 |
| [P3](../../hardware/FOC840/sch/Schematic1/P3.esch2) | [3](FOC840.pdf#page=3) | U相逆变与电流检测 | U 相上下桥驱动相节点。电流正方向从桥侧 IP+ 指向电机侧 IP−，传感器输出送调理电路。 | 5 |
| [P4](../../hardware/FOC840/sch/Schematic1/P4.esch2) | [4](FOC840.pdf#page=4) | V相逆变与电流检测 | V 相上下桥驱动相节点。电流正方向从桥侧 IP+ 指向电机侧 IP−，传感器输出送调理电路。 | 5 |
| [P5](../../hardware/FOC840/sch/Schematic1/P5.esch2) | [5](FOC840.pdf#page=5) | W相逆变与电流检测 | W 相上下桥驱动相节点。电流正方向从桥侧 IP+ 指向电机侧 IP−，传感器输出送调理电路。 | 5 |
| [P6](../../hardware/FOC840/sch/Schematic1/P6.esch2) | [6](FOC840.pdf#page=6) | 电机相线接口 | 三个相端分别接在各相电流传感器的电机侧。J101 的 1、2、3 脚依次输出 U、V、W。 | 3 |
| [P7](../../hardware/FOC840/sch/Schematic1/P7.esch2) | [7](FOC840.pdf#page=7) | 制动功率级 | BRAKE_ON 通过独立驱动器打开 Q107。外接制动电阻接在 J102 两端，D118 抑制关断瞬态。 | 1 |
| [P8](../../hardware/FOC840/sch/Schematic1/P8.esch2) | [8](FOC840.pdf#page=8) | 母线降压至12V | 母线经异步降压得到 12 V，供栅极驱动、制动门驱和下一级电源。 | 0 |
| [P9](../../hardware/FOC840/sch/Schematic1/P9.esch2) | [9](FOC840.pdf#page=9) | 12V降压至5V | 12 V 经异步降压得到 5 V，供位置反馈、电流传感器和 3.3 V 转换级。D139 指示 5 V。 | 0 |
| [P10](../../hardware/FOC840/sch/Schematic1/P10.esch2) | [10](FOC840.pdf#page=10) | 5V降压至3V3 | 5 V 经异步降压得到 3.3 V，供 MCU、ADC 及硬件保护逻辑。 | 0 |
| [P11](../../hardware/FOC840/sch/Schematic1/P11.esch2) | [11](FOC840.pdf#page=11) | 电压监测 | 100 kΩ / 10 kΩ 母线分压。24 V 时 ADC 约 2.18 V。欠压与过压比较器共用开漏故障线。 | 2 |
| [P12](../../hardware/FOC840/sch/Schematic1/P12.esch2) | [12](FOC840.pdf#page=12) | 三相电流采样调理 | 各相采样节点为 1.50 V + 60 mV/A × 相电流，连接 MCU ADC 与硬件窗口比较器。 | 6 |
| [P13](../../hardware/FOC840/sch/Schematic1/P13.esch2) | [13](FOC840.pdf#page=13) | 三相过流窗口比较 | 三相使用同一对窗口参考。任一相越过上限或下限，开漏输出即拉低 FAULT_N。 | 4 |
| [P14](../../hardware/FOC840/sch/Schematic1/P14.esch2) | [14](FOC840.pdf#page=14) | 锁存与故障汇总 | FAULT_N 低电平异步清零。故障释放后，ARM_CLK 的新上升沿允许 ARM_Q 置位。 | 4 |
| [P15](../../hardware/FOC840/sch/Schematic1/P15.esch2) | [15](FOC840.pdf#page=15) | 六路 PWM 硬件许可 | ARM_Q 仅在许可时使能两组缓冲器。缓冲器高阻时，六个 1 kΩ 下拉保持驱动输入为低。 | 13 |
| [P16](../../hardware/FOC840/sch/Schematic1/P16.esch2) | [16](FOC840.pdf#page=16) | 制动判定与请求合并 | 硬件滞回比较与 MCU 制动请求经或门汇合。BRAKE_ON 连接制动功率级。 | 2 |
| [P17](../../hardware/FOC840/sch/Schematic1/P17.esch2) | [17](FOC840.pdf#page=17) | 温度与传感器供电监测 | 上半页监测桥边热敏电阻，下半页监测 5 V 传感器供电。两组窗口分别采样并共用开漏故障输出。 | 3 |
| [P18](../../hardware/FOC840/sch/Schematic1/P18.esch2) | [18](FOC840.pdf#page=18) | 主控、同步采样与供电 | HSI 8 MHz × 20。六路互补 PWM 由 ATIM1 产生，三相电流由同一 TRGO 触发。 | 26 |
| [P19](../../hardware/FOC840/sch/Schematic1/P19.esch2) | [19](FOC840.pdf#page=19) | 位置反馈接口与六路输入滤波 | J720 接收 5 V Hall 与单端 ABZ。每路由 4.7 kΩ 上拉、1 kΩ 串联与 47 pF 对地电容组成。 | 6 |
| [P20](../../hardware/FOC840/sch/Schematic1/P20.esch2) | [20](FOC840.pdf#page=20) | SWD 烧录与 UART 调试 | J750 的 VTref 取自板上 3.3 V。J751 使用 3.3 V 逻辑，TX、RX 方向以驱动板为准。 | 5 |
| [P21](../../hardware/FOC840/sch/Schematic1/P21.esch2) | [21](FOC840.pdf#page=21) | 霍尔与编码器施密特整形 | 六路滤波输入分别经 3.3 V 供电的非反相施密特接收器送入 MCU。 | 12 |

## 跨页查询

CSV 每行对应一个页面上的一个普通跨页端口，共 55 个网名、117 个入口。`OUT`、`IN` 和 `BI` 是该页原生端口符号的方向。端点用位号与官方物理脚号表示。电源和地使用局部标准符号，可在完整冻结引脚表中按网名查询。[冻结引脚表](../../verification/frozen-pins.json)

P19 为位置反馈接口和六路滤波，P21 为六路施密特接收器。以 Hall U 为例，`HALL_U_F` 连接 P19 与 P21，整形输出 `HALL_U_3V` 连接 P21 与 P18。编码器的 A、B、Z 通道可用同一份端点索引逐路追读。
