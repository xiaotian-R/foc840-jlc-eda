# v0.1.0 · 设计验证版

| 本地发布附件 | 用途 |
|---|---|
| [FOC840-EDA-v0.1.0.zip](FOC840-EDA-v0.1.0.zip) | 已验收的 21 页原理图及一块 PCB。解压后打开 `FOC840/FOC840.eprj3`。24 个原生文件与仓库的 `hardware/FOC840/` 逐字节对应。 |
| [FOC840-reproduction-input-v0.1.0.zip](FOC840-reproduction-input-v0.1.0.zip) | 在空目录独立设计用的 17 个输入文件，与仓库 `reproduce/` 逐字节对应。Windows、Python 3.10+ 和可后台运行的嘉立创 EDA 专业版为工具环境。 |

两份附件均沿用已验证的 ZIP 字节。原生工程的重开和网络核对使用嘉立创 EDA 专业版 4.1.126。跨机独立设计的非指定物料、位号、原理图分页与 PCB 走线由当次计算、选型及库存决定。温升、噪声和带机验证待样机完成。

从本目录在 PowerShell 中核对下载文件的 SHA-256，预期值见 [SHA256SUMS.txt](SHA256SUMS.txt)。

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath .\FOC840-EDA-v0.1.0.zip, .\FOC840-reproduction-input-v0.1.0.zip
```

仓库入口见[项目首页](../../README.md)，验收范围见[验证记录](../../verification/README.md)。
