# B4 固件 · AI × 国民技术 N32Studio

这个示例从 B4 原理图和电机参数出发，展示 AI 如何借助 N32Cube 配置 N32H473CEU7 外设，再编写编码器闭环 FOC 和 Web 串口控制台。[查看原始提示词与复现过程](docs/AI_PROMPTS.md)

> [!WARNING]
> 本目录只对应 [B4 原理图](docs/schematic/PMSM_FOC_Schematic.pdf) 和 [B4 可编辑工程](hardware/FOC_N32H473_PCB_B4.zip)。**请勿将此固件直接烧录到 FOC840 v0.1.0。** 两版的编码器、采样及故障输入接法不同。[查看板卡差异](../../docs/software/boards.md)
>
> B4 满足启动条件后会自动使能、对齐并设置正向一机械圈的目标。即使没有打开网页或发送指令，电机也可能转动。见 [启动状态机](USER/src/foc_app.c#L1272-L1447) 与 [默认位置目标](USER/src/foc_app.c#L87-L98)。

## 演示视频

https://github.com/user-attachments/assets/be204267-ed15-42f0-83d7-9360641a973d

[下载 B4 原版演示视频](../../docs/software/PMSM_FOC_demo_10mb.mp4?raw=true) · [查看上游演示页](https://github.com/NSING-Community/n32h473_pmsm_foc/tree/5237df994b77e05872079746cbf454cf409e04bc#演示视频)

## 追踪一次位置指令

以轮盘设定目标位置为例，沿着源码可以看到指令如何变成三相 PWM，再由编码器回传实际位置。

| 环节 | 对应实现 |
|---|---|
| 读图与配置 | [N32Studio 工程](PMSM_FOC.nsproj) 与 [N32Cube 配置](PMSM_FOC.ntfx) 保存外设选择。[生成的初始化代码](USER/src/n32h47x_48x_cfg.c#L242-L340) 将 PA11、PA12 分配给 GTIM3，将 PA2、PA3 分配给 USART2。 |
| 生成代码与应用的边界 | [main.c](USER/src/main.c) 在 NTFx 生成区初始化时钟、GPIO、ADC、定时器和串口，随后调用 `foc_app_init()` 和 `foc_app_loop()`。 |
| 设定目标 | [网页轮盘](web/app.js#L454-L481) 生成 `$P,<counts>`。[固件命令处理](USER/src/foc_app.c#L573-L625) 检查状态和范围，只有进入 RUN 后才接受位置指令。 |
| 读回位置 | 1000 线编码器 AB 四倍频，每机械圈 4000 个计数。[ADC 中断](USER/src/n32h47x_48x_it.c#L105-L122) 调用 [app_adc_isr](USER/src/foc_app.c#L816-L860)，读取电流和 GTIM3 计数。 |
| 三环控制 | [500 Hz 位置环](USER/src/foc_app.c#L947-L974) 给出速度目标，1 kHz 速度环给出 q 轴电流参考。20 kHz [电流环与 SVPWM](USER/src/foc_app.c#L717-L808) 计算并写入 ATIM1 三路比较值。频率为代码设定值。 |
| 遥测 | [固件发送 `$M` 帧](USER/src/foc_app.c#L469-L497)，[网页解析](web/app.js#L335-L384) 后绘制目标角度、实际角度和跟踪曲线。串口参数为 115200、8N1。 |

[![B4 控制台，未连接串口](../../docs/software/console.png)](web/README.md)

图为控制台加载后等待串口连接的状态。页面中的初始值不代表电机测量结果。

## 在本机打开和编译

以下命令从仓库根目录执行。需要 Python 3.10 或更新版本、Git、GNU Make 和 Arm GNU Toolchain。仅阅读源码、检查引脚和打开 Web 页面时无需下载 SDK。

```powershell
python -B tools/verify_boards.py
python -B tools/prepare_b4.py
```

准备脚本按固定提交从上游读取 `Driver/`、芯片 SVD 和烧录算法，只补齐缺少的文件。遇到内容不同的同名文件会停止，不覆盖本机修改。如果已有包含该提交的本地上游克隆，可以改为离线执行以下命令。

```powershell
python -B tools/prepare_b4.py --source ../n32h473_pmsm_foc
python -B tools/prepare_b4.py --source ../n32h473_pmsm_foc --check
```

- **N32Studio**　用 [N32Studio](https://dev.nsingtech.com/) 打开 `firmware/B4/PMSM_FOC.nsproj`，让 `firmware/B4` 成为工程根目录。上游记录为 N32Studio v1.0.7.5、N32Cube 1.0.1.8。`.ntfx` 保留原机的工程路径，重新生成前在 IDE 中确认输出目录指向本机 B4 副本。
- **N32Cube MCP**　只有使用 AI 重新配置外设时才需要本机连接信息。按 [.mcp.json.example](.mcp.json.example) 准备本地 `.mcp.json`，使用 N32Studio 生成的本机令牌。不要提交令牌。外设改动通过 N32Cube 生成，应用逻辑保留在 NTFx 生成区外。
- **命令行**　可直接编译仓库中的 C 源码。使用两个构建目录，避免复用另一种配置的目标文件。以下命令只构建，不连接调试器。

```powershell
make -C firmware/B4/Makefile all
make -C firmware/B4/Makefile all release=y BUILD_DIR=build-release
```

[Makefile](Makefile/Makefile) 单独对 `foc_app.c` 启用 `-O2`。保留原工程其余源文件的优化设置。ELF、HEX、BIN 等产物留在本地。

## 仅查看控制台

```powershell
python -m http.server 8000 --bind 127.0.0.1 --directory firmware/B4/web
```

在桌面 Chrome 或 Edge 打开 [本机页面](http://127.0.0.1:8000/)。未连接串口时可以检查布局。[串口协议与操作](web/README.md) 中的保持当前位置指令 `$S` 仍使用闭环控制，不能作为急停。

## 来源与核验

固件来自 [NSING-Community/n32h473_pmsm_foc · b4c91d7](https://github.com/NSING-Community/n32h473_pmsm_foc/tree/b4c91d7c452d364de68772ace6b8b91ad5e5fe4d)。保留[上游许可](LICENSE)及[提示词档案](docs/AI_PROMPTS.md)。本页为合并版使用说明。[上游原始说明](https://github.com/NSING-Community/n32h473_pmsm_foc/blob/b4c91d7c452d364de68772ace6b8b91ad5e5fe4d/README.md)记录了原项目的开发和调试背景。

[合并核验记录](../../verification/firmware.md) · [许可范围](../../RIGHTS.md) · [返回首页](../../README.md)
