# FOC840 · AI × 嘉立创EDA × 国民技术 N32Studio

这个项目展示 AI 如何参与 24 V 永磁同步电机驱动板的硬件设计与嵌入式开发。可以打开 FOC840 原理图，沿着一个采样信号检查 PCB，也可以在 B4 固件中，从网页轮盘的一条转角指令追到 MCU 更新三相 PWM 的代码。

| AI + 嘉立创EDA · FOC840 | AI + N32Studio · B4 |
|:---:|:---:|
| [![FOC840 主控、同步采样与供电原理图](docs/schematic/P18.png)](docs/schematic/FOC840.pdf#page=18) | [![B4 Web Serial 控制台，未连接设备](docs/software/console.png)](firmware/B4/web/README.md) |
| [21 页原理图](docs/schematic/FOC840.pdf) · [四层 PCB](#板级设计与-pcb) · [下载可编辑工程](releases/v0.1.0/FOC840-EDA-v0.1.0.zip) | [AI 提示词](firmware/B4/docs/AI_PROMPTS.md) · [三环控制源码](firmware/B4/USER/src/foc_app.c) · [打开与构建](firmware/B4/README.md) |

> [!IMPORTANT]
> **先确认板卡版本。** 最新硬件为 FOC840 v0.1.0，软件示例对应 [B4 配套板](firmware/B4/hardware/FOC_N32H473_PCB_B4.zip)。两版主控都是 N32H473CEU7，时钟、采样、编码器和故障引脚不同。**B4 固件不可直接烧录到 FOC840。** B4 启动条件满足后会自动对齐并设置正向一机械圈的目标。[对照两版接线与配置](docs/software/boards.md)

## 演示视频

这段 1 分 10 秒的[原项目演示](https://github.com/NSING-Community/n32h473_pmsm_foc/tree/5237df994b77e05872079746cbf454cf409e04bc#演示视频)使用 **B4 驱动板**。FOC840 v0.1.0 的带机验证仍待完成。

https://github.com/user-attachments/assets/be204267-ed15-42f0-83d7-9360641a973d

[下载原版 MP4](docs/software/PMSM_FOC_demo_10mb.mp4?raw=true) · [查看 B4 固件与配套硬件](firmware/B4/README.md)

## AI + 嘉立创EDA · 从需求到 PCB

给定 840 电机参数、四个指定料号和 Hall／编码器针序后，Codex 完成电路计算、其余器件选型与逐脚连接表，再通过 PowerShell 调用嘉立创 EDA 专业版的后台 CLI/API，从空工程绘制原理图并完成布局、布线和铺铜。

| 想核对的结果 | 打开这些文件 |
|---|---|
| AI 如何选择分压电阻 | 看 [U 相采样计算](docs/design/calculations.md)。+15 A 对应约 2.40 V，`IU_ADC` 接 [U700 第 8 脚](docs/design/mcu-pins.md)。可在[逐脚连接表](verification/frozen-pins.json)中查同一网络。 |
| 从主控追到栅极驱动 | [P18](docs/schematic/P18.png) 的 `PWM_UH` 从 U700 第 30 脚引出，经 P15 硬件许可成为 `UH_GATE_IN`，接到 [P2](docs/schematic/P2.png) 上 U100 的第 1 脚。[图页与跨页信号索引](docs/schematic/README.md) |
| 在 EDA 中查看和修改 | 从本仓库打开 [FOC840.eprj3](hardware/FOC840/FOC840.eprj3)，或完整解压[工程 ZIP](releases/v0.1.0/FOC840-EDA-v0.1.0.zip) 后打开 `FOC840/FOC840.eprj3`。 |
| 从零独立复现 | 将[复现输入包](releases/v0.1.0/FOC840-reproduction-input-v0.1.0.zip)解压到仓库外的空目录，按[首条任务消息](reproduce/README.md)开始，输入仅包含需求、规范、工具与验收方法。 |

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

## AI + 国民技术 N32Studio · 从原理图到三环 FOC

在 [B4 项目](firmware/B4/README.md) 中，AI 根据[配套原理图](firmware/B4/docs/schematic/PMSM_FOC_Schematic.pdf)和[电机参数](firmware/B4/docs/images/motor_params.png)，通过 N32Cube MCP 配置外设，由 N32Cube 生成初始化代码。AI 在生成区外编写控制算法、中断处理与串口交互，再用 Web Serial 实现角度轮盘。可对照[开发提示词](firmware/B4/docs/AI_PROMPTS.md)和 [N32Studio 工程](firmware/B4/PMSM_FOC.nsproj)逐段查看。

### 拖动一次轮盘，哪些代码会运行？

```mermaid
flowchart LR
    Dial["位置轮盘"] -->|USART2| P["位置环 · 500 Hz"]
    P -->|速度目标| S["速度环 · 1 kHz"]
    S -->|Iq 参考| I["电流环 · 20 kHz"]
    I --> V["SVPWM · ATIM1"]
    Enc["GTIM3 编码器"] -->|位置| P
    Enc -->|速度| S
    ADC["ADC1 三相电流"] --> I
```

1. [浏览器控制台](firmware/B4/web/app.js#L454-L481) 将目标转角换算成编码器计数，通过 USART2 发送 `$P,<counts>`。[命令处理](firmware/B4/USER/src/foc_app.c#L573-L625) 在 RUN 状态下更新目标。
2. [外设初始化](firmware/B4/USER/src/n32h47x_48x_cfg.c#L401-L457) 配置注入采样。[ADC 中断](firmware/B4/USER/src/n32h47x_48x_it.c#L105-L122) 进入控制循环，同时读取 GTIM3 的 AB 正交计数。
3. [位置环和速度环](firmware/B4/USER/src/foc_app.c#L947-L974) 逐级给出参考值。[电流环和 SVPWM](firmware/B4/USER/src/foc_app.c#L717-L808) 更新三路比较值，实际位置经[串口遥测](firmware/B4/web/README.md)返回页面。

[准备 SDK 与编译](firmware/B4/README.md#在本机打开和编译) · [离线查看控制台](firmware/B4/README.md#仅查看控制台) · [原始软件项目](https://github.com/NSING-Community/n32h473_pmsm_foc/tree/b4c91d7c452d364de68772ace6b8b91ad5e5fe4d)

## 验证状态

| 版本 | 已核对 | 尚待验证 |
|---|---|---|
| [FOC840 v0.1.0](verification/README.md) | 归档重开后核对 233 个器件、111 个命名网络、711 个物理引脚、25 个 NC。原理图和 PCB 原生 DRC 均为 0 项，飞线 0 条。 | 保护关断时序、温升、噪声、固件移植及带机性能。 |
| [B4 软件示例](verification/firmware.md) | 合并时对照 32 个 N32Cube 引脚，完成 Debug 和 Release 编译、链接，并检查未连接设备的控制台。 | 本次未烧录或带机复测。图中的频率是代码配置值。 |

在仓库根目录用 Python 3.10 或更新版本执行以下离线检查。第一条校验硬件与复现包，第二条列出两版板卡在各引脚上的网络。

```powershell
python -B tools/verify_release.py
python -B tools/verify_boards.py
```

[硬件版本与 SHA-256](releases/v0.1.0/README.md) · [资料来源与许可范围](RIGHTS.md)
