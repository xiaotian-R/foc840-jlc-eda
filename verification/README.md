# 工程验证

这些记录对应仓库的 [FOC840 原生工程](../hardware/FOC840/FOC840.eprj3) 和 21 页[原理图 PDF](../docs/schematic/FOC840.pdf)。验收工具为嘉立创 EDA 专业版 4.1.126 后台 CLI/API。可在 [checks.json](checks.json) 核对签核工程 ZIP、其中 24 个原生文件和 PDF 的 SHA-256。

## 已从工程验证的结果

| 项目 | 核验范围 | 结果 |
|---|---|---|
| 归档重开 | 在独立目录解压 ZIP，校验 CRC、24 个成员及逐文件内容，再在新的后台会话打开工程 | 21 张图页、1 块关联 PCB，重开后各物理脚的网名与签核版一致 |
| 原理图网表 | 原生网表逐脚对照冻结设计表，再比较拆页前、排版后和归档重开后的端点 | 233 个实物位号、240 个已放置符号单元、711 个物理引脚、111 个命名网络、25 个明确 NC |
| 实体导线 | 暂时忽略导线组的网络名称属性，从官方符号脚端、旋转位置、线段端点、分支和电源／地锚点重建连接 | 1,339 个线段形成 370 个连续导线分支。55 个普通跨页网络共用 117 个可见入口，实体端点匹配冻结表 |
| 地跨接 | 分别追踪 R100 两端及各自连线 | R100.1 属于 SENSE_PGND，R100.2 属于 GND，两个端点位于独立导线分支 |
| 原理图规则与印图 | 保存后重开，运行原理图原生 DRC。将所有图页与原生输出逐页对照，核实位号、参数、端口、标题、说明和标题栏净空 | DRC 0 项。899 项文字及 1,339 个线段与原生图面相符 |
| PCB 原生检查 | 同一 PCB 文件曾在后台重开并检查。终审工程中 PCB 的 SHA-256 与该检查版本逐字节匹配 | PCB DRC 0 项，飞线 0 条，233 个封装全部置于顶面，49 个可编辑铺铜对象 |

4.1.126 在部分导线命名属性已经隐藏时仍会绘出线名。本版的 50 个同页普通导线名称保存在组属性中，隐藏标志关闭文字显示，并把组属性字号设为 0.001。归档前逐处对照临时移除该属性的图面，1×、4×、16× 渲染时的可见像素一致。同页电气连接另行按真实脚端及实体线段复核。[逐页索引与普通跨页端点](../docs/schematic/README.md)

## 在本机复核原理图

在 Windows PowerShell 中切到仓库根目录。安装 Python 3.10+ 和支持后台 CLI 的国内嘉立创 EDA 专业版。将 `lceda-pro.exe` 所在目录加入 PATH，或按工具说明设置 `LCEDA_CLI`。[环境和工具说明](../reproduce/03_工具与接口/README.md)

```powershell
$env:PYTHONUTF8 = '1'
$edaTools = Join-Path $PWD 'reproduce/03_工具与接口'
$project = Join-Path $PWD 'hardware/FOC840/FOC840.eprj3'
$frozen = Join-Path $PWD 'verification/frozen-pins.json'
$reportDir = Join-Path $PWD ('work/verify-' + [guid]::NewGuid().ToString('N'))
python -B (Join-Path $edaTools 'eda_run.py') schematic --project $project --out $reportDir
if ($LASTEXITCODE -ne 0) { throw '原生图页或 DRC 核查失败，请检查 CLI 返回值' }
python -B (Join-Path $edaTools 'check_schematic_wiring.py') --project $project --enet (Join-Path $reportDir 'sch.enet') --frozen $frozen --out (Join-Path $reportDir 'wiring.json')
if ($LASTEXITCODE -ne 0) { throw '逐脚或实体连通差异，详见 wiring.json' }
```

工具从当前工程副本重新导出原生网表，并给出发生差异的页、位号、物理脚或网络。签核时网表的摘要也保存在 `checks.json`。EDA 在新的目录或会话中导出时，可能重新分配工程或通道标识，复核以位号、物理脚号、网名和 NC 状态为准。原生 PCB 的重新铺铜、DRC、飞线与实际铜连通核验方法见工具说明第 4 节。

## 待样机验证

10 A RMS 连续相电流和 15 A 瞬时峰值是板级设计目标。需要在明确的供电、冷却、峰值持续时间和电机负载下，测量热稳态温升、栅极与死区波形、三相采样噪声、保护阈值及关断时间，并进行带机闭环验证。
