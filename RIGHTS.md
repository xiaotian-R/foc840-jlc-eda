# 资料来源与许可范围

## FOC840 硬件与本仓库新增资料

FOC840 的硬件设计、原生图页预览、计算说明、复现输入及本仓库新增的整合文档与工具尚未指定统一的开源许可证。固件子目录中的许可证只适用于其注明的上游内容。

元器件的官方符号和封装随嘉立创 EDA 原生工程保存。采购料号、厂家型号与相关资料链接见[设计资料](docs/design/README.md)和[复现输入中的产品需求](reproduce/01_需求与设计规范/产品需求.md)。第三方器件库、商标和厂家资料各有其来源与使用条款。项目文件中的元数据保留原生工程重开和复核所需的标识。

首页原理图取自本项目终审图页。对应 PCB 视图的来源和显示范围见 [PCB 说明](docs/pcb/README.md)。

## B4 软件与配套资料

[firmware/B4](firmware/B4/) 引入 [NSING-Community/n32h473_pmsm_foc 固定版本](https://github.com/NSING-Community/n32h473_pmsm_foc/tree/b4c91d7c452d364de68772ace6b8b91ad5e5fe4d) 的项目文件、应用代码、Web 控制台和配套资料。上游自有代码和文档沿用 [BSD 3-Clause 全文](firmware/B4/LICENSE)，版权归 Nsing Technologies Inc.。本目录的 README 是合并版说明。首页[控制台截图](docs/software/console.png)由该版本 Web 页面在未连接设备的状态下渲染。

B4 的 EDA 归档、PDF、参数图和第三方器件资源保留原有归属。原厂 SDK、CMSIS、SVD 和烧录算法各有其许可声明，仓库通过[准备脚本](tools/prepare_b4.py)从上游获取至本机。公开再分发前请核对相应文件的条款。上游贡献者与厂商名称用于标注来源。

## B4 演示视频

[PMSM_FOC_demo_10mb.mp4](docs/software/PMSM_FOC_demo_10mb.mp4) 来自 [NSING-Community 原项目的演示视频章节](https://github.com/NSING-Community/n32h473_pmsm_foc/tree/5237df994b77e05872079746cbf454cf409e04bc#演示视频)。仓库保留 [GitHub 原附件](https://github.com/user-attachments/assets/be204267-ed15-42f0-83d7-9360641a973d) 的逐字节副本，未剪辑或转码。视频权利归原权利人所有。

SHA-256 `af0916486a9be36f67ec05344fd3138004fbaaa04c5932e15ad9e430c3b6a4b9`
