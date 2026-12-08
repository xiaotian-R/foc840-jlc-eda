# FOC840 · 用 AI + EDA 从零设计 24 V 有感 FOC 驱动板

项目作者给定 840 型电机参数、四个指定料号和 Hall／编码器接口针序。**Codex** 据此完成电路计算、其余器件选型和逐脚连接表，再通过 PowerShell 调用**嘉立创 EDA 专业版**的后台 CLI/API，从空工程绘制 21 页原理图，并完成四层 PCB 的布局布线。

归档后，在新的 EDA 会话中重开工程，将原生网表中的 711 个物理引脚逐一与设计表核对。PCB 原生设计规则检查（DRC）报告 0 项，飞线为 0 条。温升、采样噪声及带机性能待样机验证。[工程核验记录](verification/README.md)

| 想做什么 | 从这里开始 |
|---|---|
| 核对 AI 的一个设计决定 | 以 U 相电流为例，先看 +15 A 如何换算为约 2.40 V 的采样电压，再查 `IU_ADC` 接到 U700 的哪个引脚。[采样电路计算](docs/design/calculations.md) · [MCU 引脚表](docs/design/mcu-pins.md) · [逐脚连接表](verification/frozen-pins.json) |
| 打开这块板，查看或修改设计 | [下载可编辑工程 ZIP](releases/v0.1.0/FOC840-EDA-v0.1.0.zip)，完整解压，在嘉立创 EDA 专业版打开 `FOC840/FOC840.eprj3`。已克隆仓库的读者可直接使用[原生工程](hardware/FOC840/)。 |
| 在新 PC 上从空工程独立设计 | [下载复现输入包](releases/v0.1.0/FOC840-reproduction-input-v0.1.0.zip)，解压到本仓库之外的空目录。在该目录新建会话，粘贴[复现 README](reproduce/README.md) 中的“首条任务消息”。输入包含需求、设计规范、后台 CLI 工具与验收方法。 |
| 在线审图 | 阅读 [21 页原理图 PDF](docs/schematic/FOC840.pdf)、[图页与跨页信号索引](docs/schematic/README.md)，或查看 [PCB 工程布局与 3D 装配预览](docs/pcb/README.md)。 |

## P18 · 主控、同步采样与供电

三路相电流 `IU_ADC`、`IV_ADC`、`IW_ADC` 分别进入 U700 的 8、9、17 脚。三路采样按设计由同一触发事件启动。页下方分别展开 VREF+、VDDA 和 VDD 的本地去耦，右侧引出六路互补 PWM。沿 U700 的 30 脚 `PWM_UH` 可追至 P15 的硬件许可电路，再进入 P2。

[![P18 原理图，显示主控的同步采样输入、互补 PWM 输出和本地供电](docs/schematic/P18.png)](docs/schematic/P18.png)

## P2 · 三相栅极驱动

从 U 相上桥读图，P15 放行后的 `UH_GATE_IN` 进入 U100 的 1 脚，19 脚输出 `DRV_U_H`，18 脚接相节点 `SW_U`。图中 V、W 两相沿用相同结构。左侧可逐路检查输入下拉，右侧可沿二极管与自举电容追踪每相高侧驱动的供电回路。

[![P2 原理图，显示六路 PWM 输入、三相栅极驱动与自举支路](docs/schematic/P2.png)](docs/schematic/P2.png)

## 板级设计与 PCB

N32H473CEU7 产生三组互补 PWM，FD6288T 驱动三相半桥，三颗 CC6920SO-20A 分别测量 U、V、W 相电流。位置反馈接口接入 5 V Hall U/V/W 和单端增量编码器 A/B/Z。

| 项目 | 本版设计依据 |
|---|---|
| 电机额定点 | 24 V、78 W、4.5 A、4000 rpm、4 对极 |
| 功率级设计目标 | 每相连续 10 A RMS、瞬时峰值 15 A。允许峰值持续时间及冷却条件待样机确认。 |
| 接口与辅助供电 | 八针 Hall／ABZ 接口、SWD、USART，24 V → 12 V → 5 V → 3.3 V |
| 板形与装配 | 约 100 × 100 mm，四层、外层 2 oz、四个 M3 安装孔，SMT 器件位于顶面 |

```mermaid
flowchart LR
    Vin["24 V 母线"] --> Bridge["三相半桥"]
    Bridge --> Current["三相电流传感器"] --> Motor["840 型电机"]
    Current --> Analog["采样调理"] --> MCU["N32H473CEU7"]
    Position["Hall / ABZ"] --> Input["滤波与施密特整形"] --> MCU
    MCU --> Permit["硬件 PWM 许可"] --> Gate["FD6288T"] --> Bridge
    Analog --> Window["过流窗口比较"] --> Fault["故障汇总及 ARM 锁存"] --> Permit
```

| PCB 工程布局 | 3D 装配预览 |
|:---:|:---:|
| [![PCB 编辑器顶视图，可见 VBUS 铜区和 U、V、W 三相桥臂的走线](docs/pcb/layout.png)](docs/pcb/layout.png) | [![PCB 顶面 3D 渲染，上沿为母线电容，右侧为电机与制动接线端子](docs/pcb/assembly-3d.png)](docs/pcb/assembly-3d.png) |

点击可查看原图。左图中标有 `SW_U`、`SW_V`、`SW_W` 的三组半桥，对应右图上方一排母线电容下方的六颗功率管。

[电路设计与接口](docs/design/README.md) · [板级计算](docs/design/calculations.md) · [PCB 视图与层叠](docs/pcb/README.md)

## 验证状态

**v0.1.0 为设计验证版。** 原理图核验覆盖 233 个器件、111 个命名网络和 25 个明确标记为 NC 的引脚，原生原理图 DRC 报告为 0 项。另按符号脚端、实体导线和分支接点重建连接，确认 R100 的 1 脚接 `SENSE_PGND`、2 脚接 `GND`。保护电路的实际关断时序仍待样机测量。

[验证方法与证据](verification/README.md) · [版本说明与 SHA-256](releases/v0.1.0/README.md) · [资料来源与许可状态](RIGHTS.md)

克隆仓库后，可用 Python 3.10 或更高版本在仓库根目录执行 `python -B tools/verify_release.py`，离线核对两个下载包的 SHA-256、原生工程关联以及解包文件与仓库源码的逐字节一致性。
