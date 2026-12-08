# 嘉立创EDA后台工具、CLI 与 API

在 Windows 的 PowerShell 中使用 Python 3.10 或更高版本及支持后台 CLI 的国内版嘉立创 EDA 专业版。脚本仅使用 Python 标准库。以下命令从本 README 所在的 `03_工具与接口` 目录运行，工作目录位于输入包的 `work/`。

## 1　预检和空工程保存、重开

将专业版安装目录加入 PATH，或将本机可执行文件的实际完整路径填入环境变量 `LCEDA_CLI`。也可在每个 EDA Python 命令中使用 `--eda $edaApp`。查找顺序为显式参数、环境变量、PATH、当前用户默认安装目录。先确认 CLI `--help` 标识为国内版 JLCEDA Pro，再核对本机返回的运行模式、会话类型及接口。

```powershell
$env:PYTHONDONTWRITEBYTECODE = '1'
$env:PYTHONIOENCODING = 'utf-8'
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$OutputEncoding = [Console]::OutputEncoding
# 非标准安装目录可先设置 $env:LCEDA_CLI 为实际 lceda-pro.exe 的完整路径。
$edaApp = python -B -c "from eda_run import executable; print(executable())"
if ($LASTEXITCODE -ne 0) { throw '请配置本机 EDA 的可执行文件路径' }
& $edaApp --help | Out-String
& $edaApp open --help | Out-String
& $edaApp invoke --help | Out-String
& $edaApp mode query | Out-String
python -B .\eda_run.py preflight
if ($LASTEXITCODE -ne 0) { throw '请按本机帮助核实 CLI、运行模式和接口' }
$work = Join-Path (Split-Path -Parent (Get-Location).Path) 'work'
$dir = Join-Path $work 'MotorControl'
python -B .\new_project.py $dir
if ($LASTEXITCODE -ne 0) { throw '创建、保存或重开空工程失败，详见上方返回值' }
$prj = (Get-ChildItem -LiteralPath $dir -File -Filter '*.eprj3').FullName
```

`new_project.py` 接受一个尚未创建的工程目录。它在同一工作路径下建本地索引，通过隐藏会话创建并保存图页、原理图和 PCB，关闭该会话后再打开物理副本。重开时按照索引核对所属原理图、全部图页、PCB 的 UUID 及板关联，激活图页和 PCB。成功输出包含 `reopened`，出现同步或关联错误时保留错误返回。先完成这一步，再以本次需求划分模块及建立电路表。

## 2　从型号选料，读取官方符号、封装与库存

已知厂家型号可先按型号查。示例使用需求中指定的栅极驱动。仅给型号命中多个条目时，程序列出候选 C 号，以规格书、器件属性和需求决定采购项。取得准确 C 号后，按 C 号和型号同时检索。

```powershell
python -B .\query_part.py --mpn FD6288T
$partCode = 'C97683'
$partModel = 'FD6288T'
$partDir = Join-Path $work ('器件\' + $partCode)
python -B .\query_part.py --code $partCode --mpn $partModel --out $partDir
```

查询脚本调用 `eda.lib_Device.search`、`getByLcscIds`、`get`，依照所选器件的原始绑定调用 `eda.lib_Symbol.getDocumentSource` 与 `eda.lib_Footprint.getDocumentSource`。它写出 `official.json`、`symbol.esym`、`footprint.efoo`，记录名称、UUID 和源码 SHA-256。保存原始绑定后，用官方 device UUID 放置器件。库查询与国内商城库存查询是两个接口。

```powershell
# 从商城搜索该型号，取核对过的国内商品详情 URL。
$itemUrl = 'https://item.szlcsc.com/98891.html'
python -B .\商城库存.py $itemUrl $partCode $partModel
# 已在目标机配置商城开放平台访问权限时可用其库存接口。
if (Get-Command jlc-openapi-cli -ErrorAction SilentlyContinue) {
    jlc-openapi-cli list /lcsc/openapi/stock/select/all/stock/by/id
    jlc-openapi-cli /lcsc/openapi/stock/select/all/stock/by/id --productCodeList $partCode
}
```

网页读取工具使用 HTTP 获取商品页结构化数据，核对商品 ID、C 号、型号，返回明确数量、分仓、单位与查询时间。数值为零按零处理；取不到数量时业务结果为待核。运营开放平台需目标账号已经取得商城业务权限。每次自行查询当日件数，分别记录单板用量、计划板数与预留。[商城开放平台说明](https://www.jlc.com/portal/q7i65324.html)

## 3　放置器件、绘制和读回

`place_part.py` 接受本次电路设计表产生的数据。先设置 `$sheet`、`$designator`、`$symbolX`、`$symbolY`，分别为自定图页名、位号、纸面坐标，再执行下列命令。坐标由本项目纸面布局给出。原理图 API 使用 10 mil，PCB 图元 API 默认使用 mil。多单元器件需由本次设计脚本处理同位号子单元的实例和脚号关系。

```powershell
python -B .\place_part.py $prj $sheet $designator $partCode $partModel $symbolX $symbolY
& $edaApp doc api --class-name SCH_PrimitiveComponent --method-name getAllPinsByPrimitiveId | Out-String
& $edaApp doc api --class-name SCH_PrimitiveWire --method-name create | Out-String
& $edaApp doc api --class-name PCB_Document --method-name importChanges | Out-String
```

批量绘图时，按设计表生成本次使用的 JS。将 JS 路径赋给 `$scriptPath`，以 `return` 返回本次操作结果，只关闭当前命令创建的会话。对创建、保存、导入分别检查方法返回值。若 CLI 返回错误，保留错误码、当前页与输入核对后再重试。

```powershell
$opened = & $edaApp open --headless true --path $prj | Out-String | ConvertFrom-Json
if (-not $opened.ok) { throw ($opened.error | ConvertTo-Json -Depth 6) }
$sid = $opened.value.sessionId
try {
    $reply = & $edaApp invoke --session $sid --code-file $scriptPath --timeout 120000 | Out-String | ConvertFrom-Json
    if (-not $reply.ok) { throw ($reply.error | ConvertTo-Json -Depth 6) }
    $reply.value
} finally {
    & $edaApp session close --session $sid --destroy true | Out-String
}
```

| 需要完成的操作 | 在上述隐藏会话中调用的 API |
|---|---|
| 创建和定位图页 | `dmt_Schematic.createSchematicPage(schematicUuid)`，`getAllSchematicPagesInfo()`，`dmt_Pcb.getAllPcbsInfo()`；用 `dmt_EditorControl.openDocument(uuid)`、`waitForDocumentReady(tabId)` 激活新工程实际页面 |
| 放置官方器件并取脚端 | `sch_PrimitiveComponent.create({uuid, libraryUuid}, x, y, subPartName, rotation)`，以 `getAllPinsByPrimitiveId(primitiveId)` 读取实际脚号及位置 |
| 绘制原理图 | 用 `sch_PrimitiveWire.create` 将横竖线段接至实际脚端，分支在接入处形成共用端点。跨页端口和局部电源／地符号接入后由符号赋名，避免另加可见组名。仅在需要保留本地网名时设置导线的电气名称属性。保存后从 `sch_Netlist.getNetlist("JLCEDA")` 核对连接 |
| 原理图转 PCB | 激活同一块板下的 PCB，按 `pcb_Document.importChanges(schematicUuid, true)` 导入；核对返回值，保存后回查器件数、采购 C 号、实际官方封装、焊盘网名 |
| 板框和层叠 | 查询 `doc format --search BOARD_OUTLINE`、`doc api --class-name PCB_Layer`，按本次机械输入建立原生单一闭合板框，读回 `TPcbPoly.polyType = BOARD_OUTLINE`、实际边界、铜层及层厚，并核对钻孔 |
| 放置布线及填铜 | 查 `PCB_PrimitiveComponent`、`PCB_PrimitiveLine.create`、`PCB_PrimitiveVia.create`、`PCB_PrimitivePour.create`；按本次设计给定网络、铜层和几何值，使用 `eda.pcb_PrimitivePour.rebuildAllCopperRegions()` 重铺并保存 |
| 图纸和铜皮复核 | `sch_Document.save()`，`pcb_Document.save()`。独立重开工程，按原生网表、实际焊盘和过孔、实际填铜轮廓、板框及孔位复核设计 |

表中以 `dmt_`、`sch_`、`pcb_` 开头的 API 使用 `eda.` 前缀调用。所有 UUID 和坐标由本次工程查得。可随时使用 `doc api --class-name ... --method-name ...` 查询本机签名和参数单位。

## 4　原理图网表门槛与原生 PCB 复查

在原理图完成时运行以下命令。输出目录必须是工程之外的新目录。检查用的私有副本和临时结果建立在该输出目录的父目录中，原工程继续保留供编辑。

```powershell
$schCheck = Join-Path $work ('原理图核对_' + (Get-Date -Format yyyyMMdd_HHmmss))
python -B .\eda_run.py schematic --project $prj --out $schCheck
if ($LASTEXITCODE -ne 0) { throw '查看严格 DRC 返回值和图页定位' }
```

该操作激活索引中的每一张图页，记录实际元件、导线数，等待全部图页数据一致，逐页激活检查严格 DRC 并保存每页的返回状态，输出工程级 `sch.enet` 和 `native_report.json`。继续完成下列实体连接和图面核查，然后导入 PCB。

### 按物理脚、导线与接点核验

绘图前，在本次 `work/` 中将冻结逐脚表保存为 UTF-8 JSON。根对象的 `pins` 数组每行至少包括位号 `ref`、字符串物理脚号 `pin`、采购 C 号 `code` 以及原始网名 `net`。明确不连接的物理脚写 `"net":"NC"`。多单元器件依官方物理脚编号合并到实物位号。把本设计实际用到的全部电源网列入 `powerNets`，全部地网列入 `groundNets`。若采用独立器件作地跨接，`netTies` 数组每项以 `ref` 标出该器件，用 `pins` 对象记录其各物理脚号和网名。若采用其他跨接结构，把该结构及依据写入模块设计表，在 PCB 实铜核验中单列验证。

```powershell
$frozen = Join-Path $work '逐物理引脚冻结.json'
$enet = Join-Path $schCheck 'sch.enet'
$audit = Join-Path $schCheck '实体连通核对.json'
python -B .\check_schematic_wiring.py --project $prj --enet $enet --frozen $frozen --out $audit
if ($LASTEXITCODE -ne 0) { throw '按报告定位原生网表或实体连通差异' }
```

若拆页或排版发生在已有原理图上，先保留调整前导出的 `sch.enet`，调整后再次导出。将 `--baseline` 及调整前文件的实际路径追加到上述命令。初次独立设计直接与本次冻结表比较。移机解压后以解压出的工程入口、重开时重新导出的网表再运行一次。报告覆盖逐脚网名、NC、跨页入口和局部电源／地连通，实际图元是否清晰可见还须核查原生渲染。

### 检查原生画布的实际显示

按照目标机帮助查询 `SCH_Document.renderRegion` 的参数和返回值，按当前工程的图页标识渲染整页和密集区域。逐页检查位号、参数、引脚、标题栏、端口名与局部电源／地文字。跨页信号的期望入口数从本次各页物理脚分布推导，在每个涉及的页面逐个核对。确认单页普通信号只沿实体导线连接，渲染结果中没有多余的同页线名。实际图像和检查记录保存至工程目录之外的 `work/`。

在专业版 **4.1.126** 上，命名导线的 `WIRE.NET` 在 `keyVisible=false` 且 `valueVisible=false` 时仍可能绘出文字。先在目标版本用一根本地命名导线核实显示效果。若复现该行为，可以仅为需要保存电气名称的同页导线保留这两个隐藏标志，将该组属性的 `fontSize` 设为 `0.001`（原生字号单位）。保留正常可读的跨页端口、标准电源地符号、器件位号和参数。该写法在 4.1.126 已验证；更小的值可能触发默认字号回退。目标机需保存、重开后再次导出网表，确认网名和物理引脚仍一致。可另取一个仅移除这项名称属性的临时对照副本，将相同区域、比例和主题的原生栅格图在 1×、4×、16× 逐像素比较，确认多余字形确已消失。最终在正式工程上运行实体连通核验。

### 原生 PCB 复查

```powershell
$pcbCheck = Join-Path $work ('整板核对_' + (Get-Date -Format yyyyMMdd_HHmmss))
python -B .\eda_run.py check --project $prj --out $pcbCheck
if ($LASTEXITCODE -ne 0) { throw '查看原生规则、飞线及图页检查结果' }
```

`check` 打开私有副本重铺全部铜区并保存，关闭该会话后另起隐藏会话。它重复全页原理图核对，运行 PCB 原生详细 DRC 和分页飞线检查，读取 `pcb.enet` 及 `copper-and-pads.json`。后一个文件包含有网络与层号的已铺铜轮廓、原生线段与弧、板框/钻孔记录、实际焊盘形状及位置、过孔和叠层。API 焊盘/孔与 PCB 源 LINE、VIA、POLY、POUR 的坐标单位为 mil（0.0254 mm）。实际 POURED 填充路径 getSource() 每单位为 10 mil（0.254 mm），填充的线宽保留原始字段，叠层按其自身 unit 解释。报告按同一实际过孔核对两套坐标，并保留闭合板框坐标。工具读取源板已经保存的填充，分层、分网规范化对比副本重铺前后以及新会话回读的填充几何。填铜缺失或改变时自动检查失败，先在正式源工程保存正确结果，再重新打包。对比逐脚表及实铜轮廓，尤其复核母线、相线、两侧地、回流、跨层连接、三路采样和 3.3 V 主干。DRC、飞线的自动判定记在报告的 `passed`；实铜核验和装配面核验依据实际几何单列结论。工作证据保存在 `work/` 的检查目录中。

## 5　打包、移机与复核

收工前保存并关闭源工程会话。将整个原生工程的 `.eprj3` 路径传给 `native_project.py`。本版输入包采用文件夹工程，已验证的必要类型为根目录的 `.eprj3`、`sch/<原理图>/` 中的 `.ecfg` 与所有 `.esch2`、`pcb/` 中的 `.epcb2`。图页、PCB 原生文档保存本工程嵌入的库对象。打包器核对索引、原生文档头中的 UUID、板与原理图/PCB 的关联及每一页所属原理图目录，压缩后核对 CRC、成员列表与源文件字节。归档只包含源工程目录的上述原生文档。若目标 EDA 版本要求额外原生配置或库资源，先按本机帮助确定其依赖与路径，扩展收录及校验规则，再用新目录重开确认。

```powershell
$zip = Join-Path $work 'MotorControl_可编辑工程.zip'
python -B .\native_project.py pack $prj $zip
if ($LASTEXITCODE -ne 0) { throw '检查项目文档及输出 ZIP 路径' }
python -B .\native_project.py verify $zip --source $prj
if ($LASTEXITCODE -ne 0) { throw 'ZIP 与工程文档不一致' }

# 在目标机的独立目录运行，$work 和 $zip 使用该机的实际路径。
python -B .\native_project.py verify $zip
if ($LASTEXITCODE -ne 0) { throw '项目压缩文件不完整' }
$restore = Join-Path $work ('移机重开_' + (Get-Date -Format yyyyMMdd_HHmmss))
Expand-Archive -LiteralPath $zip -DestinationPath $restore
$restoredPrj = (Get-ChildItem -LiteralPath $restore -Recurse -Filter '*.eprj3' -File).FullName
python -B .\native_project.py verify $zip --source $restoredPrj
if ($LASTEXITCODE -ne 0) { throw '解压后工程内容与源 ZIP 不一致' }
$recheck = Join-Path $work ('重开核对_' + (Get-Date -Format yyyyMMdd_HHmmss))
python -B .\eda_run.py check --project $restoredPrj --out $recheck
if ($LASTEXITCODE -ne 0) { throw '检查移机后的工程关联、网表、规则和飞线' }
```

`pack` 创建一个新的 ZIP，顶层保留项目的原目录名。`verify` 本身可离线运行，提供 `--source` 时逐文件比较归档与指定工程。最终交付这个可展开、可继续编辑的原生工程；前面的网表和报告仅作为本次设计的过程证据。

[嘉立创EDA客户端下载](https://lceda.cn/page/download) · [官方 CLI 文档](https://prodocs.lceda.cn/cn/api/guide/cli.html)
