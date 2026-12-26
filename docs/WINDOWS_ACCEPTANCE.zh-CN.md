# 两台 Windows 的离线验收清单

**准备状态 · 两台 Windows 均未验收。** 本清单面向独立测试工程，当前分别登记累计 RC24、RC25 和 RC26。未提供 Windows 候选程序、安装包或更新授权。脚本只核对已收集的材料，不启动 Workbench，不更改设置，不联网，不解压证据。

## 先确认测试对象

[旧下载页](../README_RELEASE.md) 的 Windows 预览版为 `v0.3.9-native-preview.20261120.1`，页面指向 `f4b5886`。RC24 的 [CMake 项目版本](../native/CMakeLists.txt) 仍为 `0.3.9`。即使安装器文件名、关于页和版本号相同，也不能据此确认候选。

1. 由已授权的构建方独立提供目标提交、源码树、Windows x64 应用程序 SHA-256 与对应构建凭据。选择包内 `bin/Gaussian Scene Workbench.exe` 的摘要，排除 Setup、启动器、源代码 ZIP 及整包摘要。缺少任何一项时保留未验收状态。
2. 由测试负责人核实来源，从下表固定本轮的 **RC24、RC25 或 RC26**，把程序文件的原样字节副本以 `workbench.bin` 存放在专用合成验收目录。只用于核对，不运行该副本。两台机器实际被测程序的摘要均须在测试时分别测量并记录。任何重新构建或更换测试材料均需新计划和新记录。
3. 在测试前选用原 [RC24 计划](windows-acceptance/plan.template.json)、[RC25 计划](windows-acceptance/plan.RC25.template.json) 或 [RC26 计划](windows-acceptance/plan.RC26.template.json)，核定所有摘要，冻结为 `plan.json`。把最终文件的 SHA-256 通过独立可信渠道交给复核人。复核时从该渠道取值，避免在待审目录中现算现信。模板中的空值故意不能通过核对。

| 历史来源 | 提交 | Git 树 | 引入或累计的检查 |
|---|---|---|---|
| RC19 | [`4703c9b1aabfce691993e098d3571dece0e783f3`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4703c9b1aabfce691993e098d3571dece0e783f3) | `13233163c9ceea8fe2e4a20f374d63c0e12fdc46` | 工作副本与快照 |
| RC20 | [`4696aaf5041b6609c515f5c8d70389ea28b36563`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4696aaf5041b6609c515f5c8d70389ea28b36563) | `a9172a8edb1bf4b5517d18500917d03f63a24b54` | 历史恢复与保存 |
| RC21 | [`52d04605ccff2dcfe991bdca53f3fa0d0a9c159a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/52d04605ccff2dcfe991bdca53f3fa0d0a9c159a) | `00fedf466e91755c2a7547f3c74ea4562e783c12` | 源单位与拟合值 |
| RC22 | [`c3af10bf4937fd6202948fb9790b6756ed7d27c5`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c3af10bf4937fd6202948fb9790b6756ed7d27c5) | `c3a1e8053bbf2c89e177f812e4b388bdf8a92c8d` | 扫描站与颜色 |
| RC23 | [`7b8c9a8b40a735bbb8dc06d574f8c0027bcf6971`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7b8c9a8b40a735bbb8dc06d574f8c0027bcf6971) | `f8cf795bb7d4e88f68fe93965a421ae2c59dfad8` | 单位冲突、导航、Ctrl+E |
| RC24 | [`82c7703e841ef04595f4ebb3e1c43f4948212c1b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/82c7703e841ef04595f4ebb3e1c43f4948212c1b) | `9fdb39bd592d8b5a93109d04d9cc18fb7fc81f2b` | 独立几何复算、图像配对 |
| RC25 | [`c1ecc7314d89408c9c73b1357ef0ccd0718c380b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c1ecc7314d89408c9c73b1357ef0ccd0718c380b) | `00d24022ed532850249fed2dc6dbe0d5add1b24f` | 远距平移、属性刷新、小屏、工作区相机边界、近垂直投影 |
| RC26 | [`a31f9bbcc05b48abb639d8768d6861ca0ab2be2f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | `f174a35d047768472ec3904de62644315e132967` | 辅助进程、扫描取消、跨层定位、照片检查和远距导航 |

RC19 至 RC23 仅说明检查来源。每台电脑都要在同一份目标构建上重新执行全部适用检查。各版本使用各自的目录、计划摘要、应用程序摘要、运行 ID 和实际测试记录。即使共用相同的合成输入，也不能直接搬用另一版的运行索引、结果或附件。清单所在分支的工具提交也不能代替被测源提交。

## RC24、RC25 和 RC26 共同的八个独立工程

为每行准备独立、已保存的合成 `.gsw` 母本和输入 ZIP。把内容、精度、单位、坐标、采样与判定阈值写在该组输入说明里。A、B 各用单独可丢弃的工作副本，不在母本、证据目录或用户工程上试验。原件保持只读。这八组每台共 45 个检查点，逐项记录 `passed`、`failed`、`skipped` 或 `not_run`。记录前先检查当前窗口指向的是获准测试的程序。

| 工程 | 在实际 Windows 桌面执行的操作 | 预期结果及需保留的证据 |
|---|---|---|
| `workspace` | 在物理 GPU 上打开带可见与隐藏图层的合成工程。中英日三语各检查菜单。取消一次另存，再正常另存并搬移副本，原输入离线后重开。 | 保留渲染器类别、三语画面、取消前后工程状态、图层 ID、变换、显隐和原件摘要。仅软件渲染时不能勾选物理 GPU 已通过。 |
| `history` | 用含已保存快照和未保存修改的工作工程，在「文件 → 版本历史」选择一份预制的未复制完整的测试 PLY 工作副本。尝试恢复及保存，再放回匹配的完整测试副本并重试。 | 不完整时原场景和未保存图层保留，保存受阻且旧包摘要不变。完整时能恢复和保存。避免在真实原件上制造缺失。 |
| `units` | 在尺度观测 CSV 中检查 `obj_info units cm`，控制距离使拟合结果为每单位 0.02 m。另用依次声明 cm、m 的四点模型查看属性与坐标尺寸报告。 | 源单位仍为 cm，每单位 0.01 m，拟合值单列。冲突有提示，优先采用 cm，尺寸 100 × 200 × 300 cm。保留 CSV 和结构化报告。见[冲突样本](UNIT_CONFLICT_CHECKS.md)。 |
| `scans` | 导入双站 E57，并按米确认 Leica Cyclone ASCII PTX。使用带位姿、缺测、有效零强度和已知颜色的合成站。切换强度视图并重新打开站级 PLY。 | E57 站位只应用一次，原始强度、零和缺测分开，颜色可恢复。PTX 保存局部坐标、网格索引与空格，点矩阵只用一次。参见 [E57](E57_STATIONS.md) 和 [PTX](PTX_SCANS.md)。 |
| `navigation` | 打开活动层隐藏、可见层稍后加载的场景。一次完全等待，一次在等待时滚轮缩放。使用 Home 后修改视图，另存、移动并重新打开。 | 无干预时可见层正确入框，已缩放时不强行重置。记录 Home、滚轮和重新打开后的视图以及原有图层变换。见[导航基准](validation/scene-navigation-desktop-2026-12-26.md)。 |
| `ctrl_e` | 在有效硬件视口选中 West 站。每种语言均实际按 Ctrl+E，分别导出并重读 PLY、LAS、LAZ。使用颜色范围 0–255、强度为可表示整数且无缺测的独立输入。 | 每台应有 3 种语言 × 3 种格式共 9 个读回结果。保留快捷键触发、站级 PLY 位姿以及 LAS/LAZ 的坐标与颜色。RGB (229,43,27) 的 16 位通道应为各值乘 257。LAS/LAZ 不要求站号和位姿。不可用或只直接调用导出器时不能勾选实际快捷键通过。 |
| `geometry` | 在「工作流 → 质量对照 → 独立几何评价」使用 1 m 正方形角点和独立参考，候选偏移 0.125 m。各取 4 点，种子 3，阈值 0.125 m。试旧报告、角色不匹配、取消、搬移改名后复算。 | 无哈希旧报告只读，错选或取消时原报告不变。正确复算另建结果，双向 RMSE 均为 0.125 m，覆盖 4/4。比较两次距离数组和对应的归档摘要。见[复算示例](GEOMETRY_REPLAY_QA.zh-CN.md)。 |
| `image_pairs` | 在质量对照的图像实测中复核同名配对，随后增减一对合成图像。刷新后核对数据集划分、遮罩、有效数和保存后的对照。 | 旧配对应被拦下，刷新并确认后才能运行。相同样本与遮罩的结果应符合预先冻结的参考报告。保留配对表、有效数和重开记录。输入视图的 PSNR/SSIM 不能证明独立几何精度。 |

## RC25 和 RC26 另加五个独立工程

以下五组共 30 个检查点。每台 Windows 都要在各自的候选构建上执行前八组和下列五组。RC25 合计每台 75 项、双机 150 项。每组附件都要注明测试目标、计划摘要、设备代号、运行 ID、输入及原件前后摘要、实际操作与判断依据。一个检查包含多组条件时，只有全部完成且符合预期才填 `passed`。缺少设备、受控样本、测量手段或可用屏幕配置时记录未执行或跳过并附原因。

| 工程 | 在独立副本执行 | 必须复核的证据 |
|---|---|---|
| `group_move` | 依照[双层坐标样本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/docs/validation/group-translation-2026-12-26.md)准备相距较远的双精度 PLY，X、Y 各相差 120000 m。Ctrl 多选，在「场景 → 移动模型」分别从初始状态沿 X 平移 1 mm 和 5 mm。再以 m、cm 混合图层各当一次活动层测试 1 mm。 | 每层四点的场景坐标导出都应反映相同物理位移，核对误差不超过 1e-8 m。混合层平移量分别为 0.001 m 与 0.1 cm。切换活动层后撤销一步同时复原，重做同时恢复，另存重开后再核对坐标。附历史条目和逐点差值。 |
| `restore_inspector` | 使用同一[历史恢复样本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/docs/validation/group-translation-2026-12-26.md)中的四点厘米层、米参考和定尺度副本。平移后留快照，再旋转和缩放。重开后保持同一层活动，在「文件 → 版本历史」恢复平移后的快照。 | 中英日各留一份切换其他图层之前的属性面板，Z 轴旋转应立即显示 90°，缩放为 (2, 1, 0.5)。核对场景导出首点 (3, −1, 1.25) m 与恢复后的工程一致。 |
| `desktop_scale` | 在 [1366 × 768 的 100%、125% 和 1920 × 1080 的 100%、150%](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/docs/validation/coordinate-desktop-2026-12-26.md) 配置下检查「工作流 → 设置当前模型尺度」和控制点页。各配置覆盖中英日，附实际工作区、缩放和窗口边界。 | 两排按钮均可见、可点击，Tab 可达。记录加载四点、估计和导出观测 CSV，与冻结样本比较。再按下文单列中文小屏首次和重复读取、活动图层保持情况。 |
| `camera_boundary` | 使用[四点墙面工程](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/docs/PROJECT_PORTABILITY_QA.zh-CN.md)，将无相机工程搬到隔离测试环境。让另一份合成测量的 `cameras.json` 位于**解包工作区的上级**。对照组保留工作区根内的有效位姿。 | 无相机组的照片面板与视口均不出现外部位姿。内部有效位姿仍可用。取消另存时工程、工作区、原包不变。正常另存和保存后检查没有带入无关文件，移走外部合成文件再重开，相机仍为零。仅在受控测试目录内操作。 |
| `near_vertical` | 用[近垂直样本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/ReconstructionReviewSmokeTest.cpp#L103-L132)分别定位接近朝上及朝下的相机，再恢复原视图。以同一组场景和相机分别制作 m、cm 变体，预先冻结预期相机和可见控制点。 | 记录两极的实际方向、图像向上方向、光心与恢复前后视图。附独立 CPU 投影的逐点计算、米厘米换算及实测误差。可视截图不能单独证明数值精度，缺少实测姿态或投影数据时不能记为通过。 |

**中文小屏坐标警告**　Linux 组合验证曾出现首次读取间歇，重复对照通过。Windows 需独立复验。在中文 1366 × 768 的两档缩放下，先打开边长 2 m 的立方体，再追加相距 6 m、未声明单位和坐标系的第二个立方体。保持前者活动，核对后台图层的未确认坐标警告。预先约定加载完成判据与观察时间，保存每档首次打开与相同条件重开的分时记录。分别填写 `zh_warning_first`、`zh_warning_repeat` 和 `active_layer_kept`。首次失败或未取到证据时，重复通过也不可覆盖首次状态。

**CPU 核对依据**　样本采用 OpenCV 相机到世界变换。令 s = 0.0002，c = ±√(1 − s²)，前向为 (0, −s, c)，图像向上为 (0, −c, −s)，光心为 (0.25, −0.5, 3) m。与样本相同的局部场景下，方向向量误差上限 1e-6、局部光心误差上限 1e-5。用预置姿态独立计算相机坐标 (X, Y, Z)，仅对 Z > 0 的已选可见点，用 (1050 X/Z + 391.25, 985 Y/Z + 305.75) 得到 800 × 600 参考像素。厘米组将世界点和光心同步乘 100，预期像素不变。事前在输入说明中固定逐点容差与单位。分别记录实测及差值，另核对恢复后的视图状态。CPU 投影与物理 GPU 桌面记录各自保留。

## RC26 另加五个独立工程

使用 [RC26 空白计划](windows-acceptance/plan.RC26.template.json)。同一台电脑、同一份 RC26 构建必须重做前 13 组和以下 5 组，共 18 个工程、115 项，两台共 230 项。下表的 40 个新增检查点是 Windows 验收要求。不要用 Linux 样本计数填入 Windows 记录。

| 工程 | 操作与应保留的独立证据 |
|---|---|
| `review_helpers`（7） | 在中英日三语分别让[重建检查辅助进程](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f/native/src/ReconstructionReviewSmokeTest.cpp#L1681-L1695)处于工作中，关闭对话框并另测重新检查。保存三个语言场景、关闭时序、重启隔离、退出后释放、无迟到结果的证据。仅涉及当前检查，其他运行及已保存报告不变。 |
| `scan_cancel`（8） | 按[导入用例](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f/docs/SCAN_IMPORT_RESPONSIVENESS.zh-CN.md)分别通过菜单和拖放导入多站 E57 与 Cyclone PTX，写工作副本后段实际单击取消，保存两种格式的点击与进度时间线。检查清理时进度框不重弹、无未完成站、旧图层和修改状态保留、同批先完成的文件保留、保存关闭重开、重试成功。没有实际点击证据时该项记 `not_run`，重试另留记录。 |
| `orbit_center`（7） | 按[前后墙样本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f/docs/validation/surface-picking-2026-12-26.md)锁定编辑工具，双击后旋转。记录最近覆盖像素、等距时近深度、隐藏前景、交换图层顺序、活动层不变、大偏移和保存重开。重开后重新取景和双击，不假设保存临时中心。 |
| `photo_review`（12） | 另测完整重建照片检查，不能用辅助进程退出结果代替。事前在输入说明中冻结 12 项与 `photo_01` 到 `photo_12` 的对应、判据、版本和顺序，每项附原始结果及错误。保留首轮及复验记录，不猜测历史失败项编号。没有可信的 12 项对应表时保留未验。 |
| `depth_writeback`（6） | 用约 100 m 处同一份双精度墙面做 m、cm 等价对照。记录相同视口和命中像素、眼点和深度、米制及厘米制写回中心、统一到毫米后的差、预先冻结的判据。缺少数值读数或独立判据时不得以视觉相似填通过。 |

### 必须保留的未决事项

以下是 RC26 联合测试的 Linux 交接记录，本轮未重跑原生程序。三语辅助对话场景共 42 个，确认的扫描取消 10 次，视口对照 12 次。这些范围与前述独立分支的测试次数分开记录。显式指定 RC26 时，命令行始终返回独立字段 `openLinuxIssues`，包括无效材料和两台记录齐全两种情况。记录文件不能覆盖该字段。

- **完整照片检查**　RC25 与 RC26 各为 8/12。每版均有 4 个既有断言失败，仍待定位。
- **扫描取消**　另有 5 次 PTX 尝试未确认实际点击，已排除在通过数之外。
- **远距导航**　约 100 m 的等价米、厘米场景，写回中心仍相差约 48.8 mm。这是特定条件下的导航风险，不是验收容差，也不能推断建筑测量精度。

保留前述中文小屏首次与重复读取两项，不得只取重试结果。即便 Windows 的记录齐全，也要独立复核上述未决事项。输出始终不授权更新。

## 证据目录与记录格式

只使用明确指定、已冻结的本地合成验收目录。所有文件放在同一层。不要放入登录信息、个人文件、真实测量数据或可识别机器的名称。目录与文件不要使用符号链接或重解析点。缺少已引用的文件或摘要不符时，输出会标出相应文件名，省略本机路径。核对期间不得另行写入。同名的合成样本在两台电脑上使用相同母本和原始输入。

| 固定文件名 | 内容 |
|---|---|
| `plan.json`、`workbench.bin` | 计划模板补全摘要后的原始字节，及被测应用的只读字节副本。模板和检查器按版本固定组名与组内检查顺序。 |
| `history.gsw`、`history.inputs.zip` 等 | 每个工程各一份独立母本和输入归档。按对应模板的 8、13 或 18 个工程键命名。使用归档本身的 SHA-256。两个工程不得复用同一份母本字节。 |
| `A.json`、`B.json` | 两台设备各一份运行索引，独立运行 ID。缺少一台即该台尚未测试。 |
| `A-history.json`、`B-history.json` 等 | 已记录项目的逐项结果。按运行索引中的摘要核验，内含对应的设备、运行 ID、计划、工程、输入与附件摘要。 |
| `A-history.proof`、`B-history.proof` 等 | 非空结果附件，如脱敏的实际操作记录、读回报告及截图组成的单个归档。跳过和未执行也要记明原因。工具只比较原始字节摘要，复核人另行审阅内容。 |

以下运行索引示例使用 RC24。RC25 和 RC26 的 `sourceCommit` 和 `sourceTree` 必须改用上表各自版本对应的完整值，其他摘要也必须重新核定。尖括号是占位符，须填入实值。所有 JSON 使用 UTF-8，单份上限 256 KiB。摘要为 64 位小写十六进制，运行 ID 为每次独立分配的 32 位小写十六进制，无需记录设备标识。先固定计划，再生成附件、项目结果文件，最后生成运行索引。不要在计算摘要后重新格式化 JSON。

**运行索引示例**　`cases` 的值是相应结果 JSON 的 SHA-256。尚未记录的工程可以暂时省略，核对时显示为 `not_run`。

```json
{
  "schema": "gsw.windows_run/1",
  "slot": "A",
  "platform": "windows-x64",
  "runId": "<独立运行 ID>",
  "planSha256": "<冻结计划的 SHA-256>",
  "sourceCommit": "82c7703e841ef04595f4ebb3e1c43f4948212c1b",
  "sourceTree": "9fdb39bd592d8b5a93109d04d9cc18fb7fc81f2b",
  "compiledExecutableSha256": "<本次实际运行程序的 SHA-256>",
  "cases": {"history": "<A-history.json 的 SHA-256>"}
}
```

**单项记录示例**　`checks` 必须逐个列出该工程的全部检查名称。未测试和跳过不可写成通过。

```json
{
  "schema": "gsw.windows_case/1",
  "slot": "A",
  "runId": "<与 A.json 一致的运行 ID>",
  "planSha256": "<冻结计划的 SHA-256>",
  "case": "history",
  "projectSha256": "<history.gsw 的 SHA-256>",
  "inputsSha256": "<history.inputs.zip 的 SHA-256>",
  "proofSha256": "<A-history.proof 的 SHA-256>",
  "checks": {
    "short_copy_rejected": "not_run",
    "unsaved_kept": "not_run",
    "save_blocked": "not_run",
    "restore_retry": "not_run"
  }
}
```

## Windows 离线复核

使用已有的 Python 3.10 或更新版本，在包含 [核对脚本](../scripts/check_windows_acceptance.py) 的源码根目录执行。以下 PowerShell 示例只运行 Python 核对脚本。先由测试委托确定版本，选择对应的一行，将前两个参数替换为该版合成目录绝对路径和独立可信的计划摘要。末尾的目标版本必须与计划、程序来源和记录一致。省略版本时仅兼容旧 RC24 命令，不会从目录自动升级目标。目录名称仅为示例。无需管理员权限。

```powershell
python.exe -I -B -S .\scripts\check_windows_acceptance.py "D:\GSW-QA\RC24" "<独立确认的 RC24 计划 SHA-256>" RC24
$LASTEXITCODE
python.exe -I -B -S .\scripts\check_windows_acceptance.py "D:\GSW-QA\RC25" "<独立确认的 RC25 计划 SHA-256>" RC25
$LASTEXITCODE
python.exe -I -B -S .\scripts\check_windows_acceptance.py "D:\GSW-QA\RC26" "<独立确认的 RC26 计划 SHA-256>" RC26
$LASTEXITCODE
```

| 退出码 | 返回状态 | 判读 |
|---:|---|---|
| 0 | `records_complete` | 两台记录及证据摘要一致，对应版本的检查均记录为通过（RC24 共 90 项，RC25 共 150 项，RC26 共 230 项）。仍需人工确认两台实际机器、目标程序出处及证据内容。 |
| 1 | `failed` | 一项或多项实测记录失败。 |
| 2 | `invalid` | 版本未知、身份不匹配、计划缺项、已引用文件缺失、摘要不符或记录格式错误。不能采信。 |
| 3 | `incomplete` | 有设备或检查尚未执行，或存在跳过项。保留待验。 |

同一组包含多种状态时，按 `failed`、`not_run`、`skipped`、`passed` 顺序显示组状态，`reportedExceptions` 分列已记录的未通过项。缺失整组时看 `slots`。输出始终包含 `authorizesUpdate: false`。程序仅核对模板规定的文件，忽略未列入清单的其他材料。它不能证明二进制来自何处、附件的真实性、实际使用的设备数或操作是否真实发生。

## 后续候选与边界

RC27 及之后的版本须先从授权的候选分支回读确切提交和树，审查实际合入的新增测试。在脚本的 `REVISIONS` 单独追加版本、完整提交、完整树及该版应累计的新增检查组。保留 `CORE`、`RC25_EXTRA` 和 `RC26_EXTRA`，新组不能覆盖既有检查。为它创建对应的独立工程和新版模板，重新固定程序及输入摘要。未登记的版本一律不能通过。不能把独立候选分支的结果直接计入累计版。

现有 [制品核对](../scripts/verify_native_artifact.py) 校验原生包及对应源码，[远端发布门槛](../scripts/verify_native_release_gate.py) 核对在线发布证据，[界面证据核对](../scripts/check_native_ui_surface_evidence.py) 覆盖界面范围。保留这些流程及其已有要求。此工具只补充双机离线清单，不写发布证明、不触发 CI、不执行安装或升级。

本次只在 Linux 上运行了 [27 组合成元数据单元测试](../scripts/test_windows_acceptance.py) 和 32 组命令行对照。所有程序、工程与附件字节均由短文本代替。未运行任何 Windows 桌面、GPU 或安装流程。可在独立开发环境中用 `python3 -I -B -S scripts/test_windows_acceptance.py -v` 复验解析逻辑。单元测试自行生成临时样本，不作为用户验收记录。
