# B4 软件合并核验

本记录说明合并时能从工程文件与本机编译中确认的内容。B4 的带机调试记录由[原项目](https://github.com/NSING-Community/n32h473_pmsm_foc/tree/b4c91d7c452d364de68772ace6b8b91ad5e5fe4d)提供。此处没有重新上电、烧录或测量电机。

## 输入版本

| 来源 | 版本或校验值 |
|---|---|
| FOC840 硬件仓库合并前的 main | [8daa028](https://github.com/xiaotian-R/foc840-jlc-eda/tree/8daa028c6fba6c681ee5e750b4ec6b006db63fa9) |
| B4 固件来源 | [NSING-Community/n32h473_pmsm_foc](https://github.com/NSING-Community/n32h473_pmsm_foc/tree/b4c91d7c452d364de68772ace6b8b91ad5e5fe4d) · `b4c91d7c452d364de68772ace6b8b91ad5e5fe4d` |
| [B4 EDA 工程 ZIP](../firmware/B4/hardware/FOC_N32H473_PCB_B4.zip) SHA-256 | `bb12b661f28cdb403f1523f15fcdecc526e74ee48d4432ed605fd38950cffb64` |
| [N32Cube 配置](../firmware/B4/PMSM_FOC.ntfx) SHA-256 | `fb2563717c4f2a4baedd72ccd17db2154f2c1d53907e9bc94c7d38442a776046` |
| [FOC 应用源码](../firmware/B4/USER/src/foc_app.c) SHA-256 | `55224a6aede98b8705fa2783c50f72e8b04d15b6787db213188618b7bba71ad0` |

以固定提交中的 B4 工程为软件基准。固件子目录沿用上游目录结构和 BSD 3-Clause 许可，README 根据两种硬件的区别重写。通过 [prepare_b4.py](../tools/prepare_b4.py) 在本地恢复原厂依赖，保留上游的编译选项、控制参数以及自动对齐和默认位置目标。

## 离线核对

在仓库根目录执行以下命令。

```powershell
python -B tools/verify_release.py
python -B tools/verify_boards.py
node --check firmware/B4/web/app.js
```

- 硬件发布包内 24 个文件与 FOC840 原生工程逐字节一致，复现包内 17 个文件一致。原生检查结果见[硬件记录](README.md)。本次没有重新运行 EDA DRC。
- B4 工程 ZIP 和 N32Cube 配置通过 CRC 校验。逐项对照 32 个 N32Cube 引脚、U301 的 PCB 焊盘网络和 FOC840 的 U700 逐脚记录。[板卡差异](../docs/software/boards.md)列出主要冲突。检查仅针对网络和所选外设，不能证明驱动时序、模拟精度或保护响应。
- 控制台 JavaScript 语法检查通过。在未连接串口时加载[原始页面](../firmware/B4/web/index.html)，得到[首页截图](../docs/software/console.png)。未注入模拟遥测。

## 编译与链接

按 [B4 编译说明](../firmware/B4/README.md#在本机打开和编译) 测试。分别从本地上游克隆恢复依赖、通过远程固定提交复核，共 189 个文件。编译环境为 Windows、GNU Make 4.4.1、Arm GNU Toolchain 15.2.1。原项目提示词中记录的 GCC Arm 为 10.3.1。

| 配置 | 结果 | text / B | data / B | bss / B |
|---|---|---:|---:|---:|
| Debug | 生成 ELF、HEX、BIN | 38648 | 16 | 2052 |
| Release | 生成 ELF、HEX、BIN | 38648 | 16 | 2052 |

本次两种配置产生的 BIN 哈希相同。构建保留了上游 SDK 中的两处未使用变量警告、`nosys` 对 `_close`、`_lseek`、`_read`、`_write` 未实现的提示，以及链接器的 RWX 装载段警告。源码与链接脚本未因此改写。二进制产物未提交。

[返回首页](../README.md) · [B4 使用说明](../firmware/B4/README.md) · [两版硬件对照](../docs/software/boards.md)
