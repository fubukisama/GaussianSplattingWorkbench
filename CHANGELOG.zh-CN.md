<div lang="zh-CN">

# 更新日志

[English](CHANGELOG.md) · [简体中文](CHANGELOG.zh-CN.md) · [日本語](CHANGELOG.ja.md)

按时间倒序记录 Gaussian Splatting Workbench 面向用户的变化。本次补记覆盖
2026-10-23 至 30 日，是经过整理的摘要，不声称还原全部更早历史。日期采用日本时间。
[完整源码提交记录](https://github.com/fubukisama/GaussianSplattingWorkbench/commits/main/)。

**状态说明：** **已实现**表示链接对应的源码修改已存在，不等于完成全部验证、
公开发布 Release，或已经安装到某台电脑；后三者分别需要对应版本的证据。
公开的 Windows 预览版见[下载指南](README_RELEASE.md)，托管安装见
[更新／回退指南](docs/NATIVE_UPDATES.md)。
CI 附件和本地预览版交付不会自动成为公开 Release。

以后新增、修改或修复面向用户的功能，必须在同一变更中同步更新三语日志，写明影响能力、
限制及验证或交付状态。“已实现、已验证、已发布、已安装”分别记录，不相互替代。

## 2026-12-27

- **[RC36 高斯 PLY 属性修复](docs/validation/rc36-splat-attributes-2026-12-27.zh-CN.md)** 已有 2DGS 或 3DGS 模型定尺度并旋转时，新 PLY 将整数四元数分量写成双精度浮点数，避免截断成全零。记录坐标导出和模型定尺度均以双精度计算对数尺度增量和四元数旋转。原件、不透明度与尺度轴数保留。仅用 Linux CPU 合成样本核验，未发布或安装。
- **[RC36 累计源码候选](docs/validation/rc36-2026-12-27.zh-CN.md)** 独立几何评价减少大坐标下阈值附近的距离误判。自动导入相机时，文件名以 `transforms_` 开头的 GSW JSON 也会按所选清单读取。旧托管相机文件和几何报告可读，复算距离可能更正。工程格式与训练默认值不变。仅用 Linux CPU 和合成样本验证，未发布或安装。
- **[已知相机文件选择](docs/validation/rc35-camera-consistency-2026-12-27.zh-CN.md)** 自动识别会按所选 GSW 相机 JSON 的格式导入，即使文件名以 `transforms_` 开头。按文件导入 Blender 相机时，请选择 `transforms_train.json`、`transforms_val.json` 或 `transforms_test.json`。误选备份文件不会再导入旁边的视图。
- **[RC34 独立几何评价修复](docs/validation/rc34-geometry-invariance-2026-12-27.zh-CN.md)** 修正大坐标下有限平面片的距离舍入，减少阈值附近的覆盖误判。拒绝变换后坐标非有限的平面片，计算极端距离的均方根误差时按需缩放。阈值、采样和文件格式保持不变。按旧报告复算时，受影响的数值可能更正。仅在 Linux CPU 上用合成数据验证，未发布或安装。
- **[RC35 累计源码候选](docs/validation/rc35-2026-12-27.zh-CN.md)** 在 RC34 基础上合入任务状态及日志选区修复。RC34 未优化构建的网格显示超时和符号链接路径下的保存失败仍待解决。
- **[任务状态和日志选区](docs/validation/rc33-training-log-2026-12-27.zh-CN.md)** 在任务启动或处理末条日志时，新任务不会抢占当前任务的结果。启动通知期间关闭任务监控会阻止进程启动。关闭日志跟随后，即使日志保留上限恰好切开 Windows 换行符，也能保留原选区。
- **[RC34 累计源码候选](docs/validation/rc34-2026-12-27.zh-CN.md)** 大点云在单次绘制内复用索引校验结果，Linux 预算窗口计入可用内存和可见的 cgroup 上限。保留 RC33 网格内存管理及按焦点响应 F11 的行为。点云细节、预算上限、工程格式和编译默认值不变。仅在 Linux 软件渲染环境用合成数据验证。部分未优化网格测试仍会超时。未发布或安装。
- **[RC33 累计源码候选](docs/validation/rc33-2026-12-27.zh-CN.md)** 保留 RC32 按焦点派发 F11 的行为，合入网格上传缓冲释放和分页缓存分阶段使用内存的修正。预算上限、显示质量、工程格式与编译默认值不变。仅在 Linux 软件渲染环境用合成数据验证。未优化构建仍可能超时。未发布或安装。
- **[RC32 · 浮动面板的 F11](docs/validation/rc32-2026-12-27.zh-CN.md)** 焦点在浮动面板内时，F11 切换该面板全屏。焦点回到中央视口后，F11 切换主窗口全屏。已用 Linux 和 Mesa 软件渲染验证合成工程。仍不支持将已加载模型的视口直接移到另一个顶层窗口。仅源码候选，未发布或安装。
- **[RC31 网格分页候选](docs/validation/rc31-mesh-2026-12-27.zh-CN.md)** 共享预算紧张时，大网格可在常驻与分页间切换，也能与其他图层一起重新显示。视口释放不再使用的上传缓冲，缓存构建分阶段使用临时内存。预算上限、显示质量和工程格式不变。使用 Linux 软件渲染和合成数据验证，未优化构建仍可能超时。未发布或安装。
- **[RC31 点云分页与 Linux 内存](docs/validation/rc31-point-budget-2026-12-27.zh-CN.md)** 视口每次绘制只完整校验一次点云索引，页面放得下时跳过淘汰扫描。Linux 资源预算窗口使用可用内存和能读取的 cgroup 限额。点云细节、用户上限和安全预留不变。仅在 Linux 软件渲染环境验证合成样本，未发布或安装。
- **[RC31 累计源码候选](docs/validation/rc31-2026-12-27.zh-CN.md)** 保留 RC30 的历史恢复与透视导航，扫描导入时在加入图层前拒绝截断的 PLY 记录。确认期间替换文件消失时保留未保存的删点。多文件拖放保留已完成图层，显示停止位置。工程格式和默认设置不变。仅在 Linux 验证合成数据，未发布或安装。
- **[扫描导入与替换](docs/validation/rc28-scan-batch-2026-12-27.zh-CN.md)** 基于 RC28 的候选在追加图层前核对 PLY 记录。替换文件临时移走时保留未保存的删点。多文件拖放遇到失败或取消时停止，保留先前导入的图层，并按文件显示停止位置。大型 ASCII 或含列表的 PLY 可能需要较长的检查时间。Linux Qt 合成扫描已核验，内存盘 PTX 定时取消用例偶尔未能点击。Windows 待验，未发布、未安装。

- **[RC30 累计源码候选](docs/validation/rc30-2026-12-27.zh-CN.md)** 合并 RC29 历史恢复检查和透视导航。可选浮点目标或读回缓冲不可用时，导航改用原方法，保留原精度限制。默认设置和画质选项不变。仅在 Linux 软件渲染环境验证合成场景，保留已加载网格直接跨窗口迁移的问题仍存在。未发布或安装。
- **[RC29 源码候选](docs/validation/rc29-2026-12-27.zh-CN.md)** 选择单文件工程快照时，若工作 PLY 缺失，窗口会提示放回原件并重新选择。若有模型从未打包，则优先提示打开包含该模型的已存工程。恢复时仍核对已记录的 SHA-256 摘要。工程格式未变，未发布安装包。 基于 [RC28](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729) 和 [e1a31478](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e1a31478222f0d39a6a44b535f06f96628ba2188)，已用 Linux 合成工程验证。

- **[透视旋转中心](docs/validation/rc28-nav-unit-2026-12-27.zh-CN.md)** 锁定观察后双击远处表面，在支持时使用命中片元的线性相机深度，减小点云、网格、2DGS 和 3DGS 的跨单位支点偏移。拾取顺序、模型坐标、测量、显示设置和工程格式不变。仅在 Linux 软件渲染环境验证合成场景，未发布或安装。

## 2026-12-26

- **[RC28 历史选择提示候选](docs/validation/rc28-history-status-2026-12-26.zh-CN.md)** 选择单文件工程快照时，若工作 PLY 可能缺失，窗口会提示放回原文件并重新选择。恢复校验保持不变。已用 Linux 合成工程验证。
- **[RC28 源码候选](docs/validation/rc28-2026-12-26.zh-CN.md)** 拒绝恢复含未打包模型占位标记的旧快照，保留当前编辑。新增旋转中心提示和默认关闭的深度诊断。导航与测量算法不变。仅在 Linux 使用合成数据验证，未发布或安装。
- **[历史恢复候选](docs/validation/rc27-temporary-history-2026-12-26.zh-CN.md)** 基于 RC27 `dae3f3ac`。历史模型未打包时明确提示无法恢复，并保留当前编辑，兼容无摘要旧快照。需要保留替换层时，请先另存包含该层的工程。工程格式、性能设置和打包范围不变。仅验证 Linux 合成工程，未发布或安装。
- **[旋转中心提示](docs/validation/navigation-pick-2026-12-26.zh-CN.md)** 轨迹球提示区分导航与测量，未命中时提示近处表面消失可先后退。可选日志显示相邻深度读数的敏感性。远处偏移仍存在，拾取、裁剪、单位和测量算法不变。仅在 Linux Qt 以合成数据验证，未发布或安装。
- **[RC27 源码候选](docs/validation/rc27-2026-12-26.zh-CN.md)** 合并 LAS/LAZ 导入窗口修复和历史恢复时的工作 PLY 核对。使用 Qt SHA-256，不增加运行依赖，工程格式版本不变。仅在 Linux 验证，未发布或安装。
- **快照完整性候选（基于 RC26 `a31f9bbc`）** 新历史快照记录工作 PLY 的 SHA-256。恢复前先核对，遇到不一致会保留当前编辑并停止写入。旧快照仍可用，缺摘要时明确提示无法确认原内容。另存后保留记录，允许路径改变。每次生成新快照和核验恢复均需读取所引用的 PLY。只用 Linux Qt 合成工程验证，未发布、未安装。
- **[LAS 和 LAZ 导入窗口](docs/validation/las-import-dialogs-2026-12-26.zh-CN.md)** 基于 [RC26](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f)。取消后停止更新进度。导入失败时，进度框不再弹出遮挡错误提示，单击确定即可重试。文件格式、坐标和默认设置不变。已在 Linux Qt 和 Mesa 下用合成数据验证三种语言。未验 Windows 或硬件 GPU，未发布或安装。
- **RC26 候选（基于 RC25 `c1ecc731`）** 关闭重建检查时停止未完成的辅助进程。取消 E57 和 PTX 导入后，进度框保持关闭。锁定编辑时，双击设置旋转中心优先取光标下的可见采样点。导航精度、裁剪、工程格式和默认值不变。
- **关闭重建检查（基于 RC23 `7b8c9a8b` 的候选）** 关闭窗口或重新检查时，只停止当前检查的辅助进程。Qt 确认其退出后再释放进程对象，避免提前销毁警告。已有报告、保存方式和质量设置保持不变。已用合成输入在 Linux 离屏 Qt 核验。Windows 与硬件 GPU 待验，未发布、未安装。
- **[取消扫描导入](docs/SCAN_IMPORT_RESPONSIVENESS.zh-CN.md)** 取消 E57 或 Cyclone PTX 导入后，清理临时扫描站文件时进度框不再重新弹出。同批拖入中已完整导入的文件仍保留。读取规则、精度、单位与工程格式不变。基于 RC23 `7b8c9a8b`，已在 Linux Qt 和 Mesa 使用合成扫描验证。未发布或安装。
- **[多图层双击定位](docs/validation/surface-picking-2026-12-26.md)** 锁定编辑工具后双击可见表面，旁边另一图层的前景点不再抢走旋转中心。像素距离相同时仍取较近表面。物体选择、裁剪、坐标和工程格式不变。远距深度误差仍在。已在 RC23 基础上用 Linux Qt 和 Mesa 软件渲染验证合成场景。未验 Windows 或硬件 GPU，未发布或安装。
- **RC25 候选（基于 RC24 `82c7703e`）** 远距离图层成组平移时保留微小位移，恢复版本后同步刷新变换属性。定尺度操作适配较小屏幕。托管工作区不再带入上级目录的无关位姿，定位近垂直相机时保留微小倾角。原工程内容和默认值保持不变。
- **多图层变换（基于 RC22 `c3af10bf` 的独立候选）** 图层原点相距很远时，每个选中图层也能按输入的小距离平移。恢复当前图层的旧版本后，面板立即刷新位置、旋转和缩放。文件格式和默认值不变。已用 Linux Qt 离屏环境和合成数据[验证并记录限制](docs/validation/group-translation-2026-12-26.md)。Windows 和实体 GPU 待验证。未发布，未安装。
- **小屏定尺度与对齐（基于 `08edf867` 的候选版）** 窗口打开时按可用桌面大小为操作按钮留出空间，解决屏幕较矮或启用缩放时底部按钮超出屏幕的问题。空间充足时保留原始尺寸。手动调整大小、停靠布局、控制点和工程数据保持不变。已在 Linux Qt 离屏环境用合成数据[验证并记录限制](docs/validation/coordinate-desktop-2026-12-26.md)。Windows 和实体 GPU 待验证。未发布，未安装。
- **单文件工程搬移（基于 RC22 `c3af10bf` 的候选）** 打开和保存时，旧式相机查找止于托管工作区根目录，避免把上级目录的无关位姿带入工程。保留工程内共享位姿和已打包文件。仅完成 [Linux 离屏合成验证](docs/PROJECT_PORTABILITY_QA.zh-CN.md)，Windows 待验。未发布、未安装。
- **近垂直相机定位（基于 RC22 `c3af10bf` 的候选）** 定位接近竖直朝上或朝下的相机时保留微小倾角，避免视口光心偏离导入位姿。照片选择、工程文件和默认设置保持不变。已在 Linux 离屏 Qt 和 CPU 投影中核验合成 COLMAP 视图及米、厘米导出物。Windows、GPU 渲染与实拍数据待验，未发布、未安装。
- **RC24 候选（RC23 `7b8c9a8b`、几何 `b33d4067`、图像质量 `e9340969`）** 在质量对照中可核对已保存的几何评价，搬移原件后重新选择文件复算。文件夹内容改变后需再次核对图像配对。沿用原有计分规则，保留原报告。
- **独立几何复算（基于 `95e193f4` 的候选）** 搬移或改名后可打开报告，按候选和参考分别重选原件，核对完整哈希后在新目录复算。缺少请求或必要哈希时保留只读回看。仅完成 [Linux 离屏合成验证](docs/GEOMETRY_REPLAY_QA.zh-CN.md)。Windows 待验，未发布、未安装。
- **独立几何评价（基于 RC19 `4703c9b1` 的候选版）** 运行或重看报告时可核对阈值、单位、双向 RMSE、采样条件和输入标识。超阈值与缺测分列。旧版摘要可回看，计算默认值和文件格式不变。仅通过 [Linux 离屏合成验证](docs/GEOMETRY_REPORT_QA.zh-CN.md)，Windows 待验，未发布、未安装。
- **图像实测进度与遮罩（基于 `e09ccec0` 的候选改动）** 文件夹实测从启动起显示已复核的配对总数。仅在分块内没有完整有效窗口时跳过该块的 SSIM 滤波。采用报告时仍逐字节核验，省去相同 JSON 的重复解析。默认值、哈希核验与计分规则不变。仅用合成图像在 Linux CPU 与离屏 Qt 验证。未验证 Windows、GPU 渲染或训练，未发布、未安装。
- **图像质量实测（基于 RC19 `4703c9b1` 的候选改动）** 文件夹配对变化后需刷新复核。高级清单可核对双方声明的针孔相机、裁剪范围和文件摘要。实测与对照显示集合划分及有效样本数，拒绝明细与汇总不符的完整实测报告。沿用旧配对默认值与 PSNR、SSIM 算法。声明不能证明独立验证或几何精度。仅用合成图像在 Linux CPU 和离屏 Qt 验证。未验证 Windows、GPU 渲染或训练，未发布、未安装。
- **RC23 候选（RC22 `c3af10bf`、单位 `d1d28914`、导航 `576e299a`）** 打开活动层隐藏的工程时，可见层加载完成后会自动取景。若已手动缩放，则保留你的视图。比较测量值前，可在属性面板核对冲突的单位声明。原有坐标与单位优先级不变。
- **[图层单位冲突提示](docs/UNIT_CONFLICT_CHECKS.md)** 属性面板和坐标报告会标出 PLY 内部或与投影文件之间的单位冲突，并说明当前沿用的单位。原有优先级、尺度校验和几何保持不变。已在 Linux Qt 上用合成工程与 `9b170d2b` 对照验证。Windows 和实机 GPU 待验。未发布、未安装。
- **活动层隐藏时打开工程（接续 `21c9cff4`）** 可见图层加载完成后，初始视图会按它们的实际范围完成取景。加载期间已用滚轮缩放时，保留调整后的视图。设置、画质和工程文件不变。已用 Linux 桌面和 Mesa 软件渲染验证，尚未验证 Windows 和硬件渲染。未发布、未安装。
- **重置视图和滚轮缩放（基于 RC19 `4703c9b1` 的候选）** 当前图层隐藏时，按 Home 和滚轮缩放在单次操作内复用可见图层变换后的精确角点。每次计算投影时也只求一次相机位置。画质、设置和工程文件保持不变。已用 Linux 离屏 Qt 和合成图层验证，Windows 和 GPU 渲染尚未验证。未发布、未安装。
- **RC22 候选（RC21 `52d04605` 与 E57 `ab71751b`）** 重开站级 PLY 时不重复应用站位姿。保留历史工作副本检查，尺度观测表继续分别记录源单位和拟合倍率。既有工程和默认设置不变。
- **E57 扫描站导出与重开（基于 RC19 `4703c9b1` 的候选）** 重开工作台的站级 PLY 时恢复站号、原始位姿和强度开关。保留显示设置请保存工程。LAS/LAZ 修正了 8 位颜色偏暗的问题，导出彩色站需有明确且受支持的 RGB 范围。导出说明提示哪些格式会丢失站点信息。已用合成扫描在 Linux 离屏 Qt 和原生导出器上核验，Windows 与 GPU 待验。未发布、未安装。
- **RC21 候选（工程历史 `4696aaf5`、尺度观测表 `9b170d2b`）** 恢复标有 `obj_info units cm` 的 PLY 图层后，即使控制点拟合出每单位 0.02 米，CSV 仍将源单位记录为厘米、每单位 0.01 米。历史副本不完整时，可继续编辑当前图层，补齐后再试。本次源码更新保留既有导出文件和默认设置。
- **尺度观测表 CSV（基于 RC19 `4703c9b1`）** 对没有尺度附属文件的 PLY，现同时识别 `obj_info` 和 `comment` 中单独成行的单位声明。若声明冲突，输入单位记为未知，换算倍率留空。原有控制点约束、拟合尺度和工程格式不变。已在 Linux 离屏 Qt 上用合成数据验证，Windows 待验。未发布、未安装。
- **工程历史（基于 RC19 `4703c9b1` 的 RC20 候选）** “文件 → 版本历史”在切换图层前检查所选快照的 PLY 工作副本。复制中断时保留未保存图层，放回完整 PLY 后可以重试。保存和另存单文件工程时也检查当前图层，包括隐藏图层。工程格式不变。检查覆盖声明的记录长度和数量，无法识别所有数值变化。仅用合成工程在 Linux 离屏 Qt 验证，未发布、未安装。

## 2026-12-24

- **高斯 GLB 来源（RC15 `3d961d5b` 独立候选）** 新导入的图层标明 PLY 工作副本、图层 ID、原文件名和可取得的 SHA-256。原始 GLB 需单独保管。旧工程不推断来源。旧 RC15 另存会丢失当前场景的来源标注。仅在 Linux 离屏 Qt 用合成数据验证，未发布、未安装。

- **查找图层（基于 RC15 树 3d961d5b 的私有候选）** 在“视图 → 查找图层…”或工程树内用 Ctrl+F 按名称、完整 ID 或工程记录的模型路径查找。确认后标记对应行，保留多选、视角和显隐。F 键、相机照片搜索与工程格式不变。仅用合成数据在 Linux 离屏 Qt 下核验，Windows 与真实 GPU 待验。未发布、未安装。

- [直接导出带贴图的 OBJ 和 PLY](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4703c9b1aabfce691993e098d3571dece0e783f3) 时，在最终写入前收到取消将保留原文件。最终写入期间禁用取消，随后显示实际结果。OBJ 和 PLY 导出失败时还会防止进度窗口再次弹出并遮挡错误提示。集合导出保持原行为。

- **GLB 与三角网格导出（RC14 fa2c0467 独立候选）** 单文件 GLB 在最终写入前收到取消时保留原文件。最终写入期间关闭取消入口，随后报告实际结果。无顶点色的网格导出 OBJ 和 GLB 时不再写入占位色。另存的 PLY 与便携工程保留 UV 网格匹配的同名贴图。已声明的贴图缺失时须先恢复原图。仅在 Linux CPU 环境测试，未发布、未安装。

- **相机照片（基于 RC13 `ede3309e` 的独立候选）** 3DGS 和 2DGS 工程可按完整视图 ID 或部分相对路径查找。按 Enter 依次选中匹配照片，保留相机顺序与当前视角。有对应记录时显示模型文件坐标系和数据划分。修复照片缺失、被替换或不可读时仍提示核验成功的问题。仅在 Linux 离屏 Qt 使用合成数据验证，未发布、未安装。

- **高斯内存估算（8ef45bb5、RC12 树 24fca709 私有增量）** “视图 → 资源预算”分列共享账本、3DGS 与 2DGS 额外数组、近期显存请求和待替换量。加载计数标明包含所有模型。未增加上限，不改设置、工程或训练。仅在 Linux 离屏 Qt 和模拟上传下验证，Windows 与真实 GPU 待验。未发布、未安装。

- **深度点云对照（基于 13401fd3 的独立原型）** 可预览两份同合同 XYZ 成果，在新工程中按参考框架转换一份副本或恢复原始两层。只接受明确声明的公制单位。主窗口默认行为不变。仅经 Linux CPU 验证，未发布、未安装。

- **比较深度点云（基于 c3e44aa7 的独立候选）** 工作流菜单可只读预览同一训练合同的两份原始 XYZ 深度点云，明确确认后创建独立工程。保留原件，不切换当前工程，不处理高斯模型。仅限 Linux Qt 离屏测试，未发布、未安装。

- **训练监视（基于 RC10 树 13401fd3 的独立私有候选）** 3DGS 和 2DGS 在暂停、取消、失败、完成及训练结束后的交付阶段隐藏训练剩余时间。晚到的事件不再覆盖已确认的状态和进度条。训练中的计时与日志处理保持不变。仅在 Linux CPU 和离屏 Qt 核验，未发布、未安装。

- **已知相机导入（基于 RC11-build `caec9eb2` 和上游 `8ef45bb5` 的私有候选）** 新增两个手动选择的 [Metashape XML 2.0.0 试验选项](docs/METASHAPE_CAMERAS.md)，可保留内部坐标或应用一次局部块变换。仅接收明确零畸变标定和配套去畸变照片，尺度保留未知。XML 和 COLMAP 命令行支持逐图指定完整划分，省略时全部训练。重导托管数据时若原相对路径缺失，会校验归档标定。仅用合成数据通过 Linux CPU 和离屏 Qt 检查。未验收厂商实导文件，不读取原生工程。未发布、未安装。

- **桌面独立几何评价（8ef45bb5、重建树 01b781bb 私有增量）** 在“工作流 → 质量对照… → 独立几何评价…”选择已有请求，可选精确 CPU BVH，重开窗口时默认关闭。每次成功运行单独保存结果，可查看已有报告摘要，不改工程和质量对照。仅做 Linux 离屏 Qt 合成检验，未发布、未安装。

- **Cyclone PTX 导入（基于 55812a7d 的私有增量）** “导入模型”和拖放可在确认米制 Cyclone ASCII 约定后分站导入。保留各站测量值与扫描仪位姿，标记缺色，坐标参考系保持未知。仅在 Linux 上验证了合成数据，其他导出方和 Windows 待验。未发布、未安装。

- **独立几何评价（8ef45bb5、重建树 a5934b0f 私有增量）** CLI 可显式用 `--mesh-search bvh` 启用带计算上限的 CPU 点到三角面检索，报告标明实际使用索引的方向。默认 NumPy 穷举、采样与覆盖判定不变。大量重叠可能耗尽索引预算。仅做 Linux 合成检验，未发布、未安装。

- **已知相机准备（8ef45bb5、RC12 树 24fca709 私有增量）** [独立命令行工具](docs/CAMERA_UNDISTORT.md) 按明确给出的 OpenCV 四参数标定去畸变，在新目录保存有效掩码并保留位姿和分组。全组像素均有效才生成锁定导入清单。默认导入与训练不变。仅做 Linux 合成 CPU 检验，未发布、未安装。

- **桌面四参数去畸变（bc815230 私有增量）** “工作流”新增[准备已知相机去畸变…](docs/CAMERA_UNDISTORT.md)。可先确认原片、输出 K、分组和有效范围，再后台准备、取消或重读掩码。准备不改工程，全有效结果才可另行锁定导入。仅完成 Linux Qt 合成测试，未发布、未安装。

- **E57 扫描站导出（RC10 私有候选，a5934b0）** 删点后导出的 PLY 记录保留点数及有效强度数。烘焙后的场景坐标与原始站位姿分开标明，保留测量值及全文件强度范围。仅经 Linux CPU 验证，未发布、未安装。

- **文本点云单位（RC10 私有候选，a5934b0）** 新导入的 XYZ、CSV 若在所选三轴表头中一致标明 m、cm 或 mm，工作副本会保留该单位和原始数值。标注不全或冲突时单位仍未知。仅经 Linux CPU 验证，未发布、未安装。

- **网格分页（RC10 私有候选，a5934b0）** 读取分页时若换源失败，原网格可再次请求该页。迟到的结果不会清除同一页的新请求。仅做 Linux CPU 验证，未发布、未安装。

- **LAS/LAZ 测量点云（RC10 私有候选，a5934b0）** 新导入的自定义投影 GeoTIFF 网格不再误用基础地理坐标系的 EPSG 代码标注点坐标。旧工程保留已保存的标签。导入复用点记录缓冲区，后台导出减少一次中间文件复制，原始测量值、投影记录与最终写入检查均保留。仅做 Linux CPU 合成数据验证，未发布、未安装。

- **视口内存（RC10 私有候选，a5934b0）** 上传后释放 CPU 暂存，关闭或挂起场景时释放排序缓冲。启动前设置 `GSW_SHARE_GAUSSIAN_ORDER=1` 可让 3DGS 和 2DGS 的索引渲染复用完整排序结果，默认关闭。仅做 Linux CPU 验证，未发布、未安装。

- **界面修复（RC10 私有候选，a5934b0）** 关联和恢复数据集的路径、媒体导入任务名及训练实验建议名保留名称中的 %1 和 %2。仅用 Linux Qt Core 验证，未发布。

- **坐标报告（RC9 路径版私有增量，8ef45bb5）** JSON 和 CSV 导出前核对文件身份，拒绝经链接等方式指向当前源模型的目标。仍可替换独立报告。仅做 Linux 合成测试，未发布、未安装。

- **固定相机导入（RC9 私有增量，8ef45bb5）** 受管文件与元数据或其他路径冲突、名称不兼容 Windows 时，在替换数据集前停止。不同目录仍可使用相同文件名。仅做 Linux 合成验证，未发布、未安装。

- **尺度观测表（RC13 `ede3309e` 私有增量）** 在模型和相机定尺度窗口按原始顺序导出逐条观测 CSV，分列记录输入单位、参考单位和检核结果。修复保存或重用约束时未编辑的结构化来源丢失。请保留 JSON 以便重放。求解、训练和版本创建规则不变。尚未发布或安装。

## 2026-12-23

- **旧版 COLMAP 初始化（RC7 私有增量，8ef45bb5）** 原生 3DGS 和 2DGS 按相机模型的同格式稀疏点核对已有 `points3D.ply` 的坐标和颜色。输入有歧义或训练重跑会替换该文件时停止。重新对齐请用独立副本。显式外部点云与随机初始化不变。已有批次请保留原运行环境。仅做 Linux CPU 验证，未发布、未安装。

- **多对象编辑（RC4 私有增量，8ef45bb5）** 切换变换工具时整组取消上次预览。组内有模型尚未就绪时不能提交变换。替换源文件后，旧对象快照的整批变换会被拒绝。打开工程时，即使对象 ID 和路径相同，也会清除上一工程的历史和选择，已保存的删点仍可撤销。仅做 Linux Qt CPU 验证，未改文件格式，未发布、未安装。

- **定尺度与对齐（RC4 增量，8ef45bb5）** 独立控制点对超差时，新增资料不全的点不会掩盖失败。模型按已核验副本烘焙，窗口保留原报告字节，创建和采用前核对估计与回执。命令行可用 `--expected-solution-sha256` 绑定估计。旧批次请在原版本续训。仅云端候选，未发布。

- **锁定相机导入（RC5 私有增量，8ef45bb5）** 选择 COLMAP 的 cameras、images 或 points3D 文件后，仅从同一目录读取同格式相机对和可选稀疏点。相机对不完整或格式冲突时拒绝导入。自动选择目录时，同一模型仍优先使用二进制。已导入版本不变，绑定源码的续训请保留原运行环境。仅做 Linux CPU 验证，未发布、未安装。

- **训练指标与内存检查（RC3 候选，8ef45bb5）** 两个训练后端最多评估五个不同的训练视图，PSNR 按通道样本汇总平方误差。零误差会清除旧显示值。图像实测拒绝分块不完整或校验失败的 PNG，配对图仍为未验证。增密前拒绝异常张量布局，分配器计数矛盾时取消缓存折抵。固定源码版本的批次与质量计划续训请保留原运行环境。仅完成 Linux CPU 测试，未发布。

- **RC4 批量续训保护**　训练源码与队列记录不符或无法核验时，工作台不再显示可继续，也不会为该请求改写协调器回执。请用创建队列的原版本继续。Linux 云端候选，未发布。

- **SPZ 交换（RC3 私有候选）** 导入拒绝无法表示有效旋转的数据、非零的 v4 保留字节和检测到的源文件变化。替换导出目标前检查读取大小与内存上限，重复度极高时可选 v3 或 PLY。修正 Y 轴翻转时四阶球谐最后一项的符号。旧文件无法自动识别写入程序，这一项可能有差异，建议从原始 PLY 重新导出。仅做 Linux CPU 验证，未做 Windows 验收、发布或安装。

- **RC3 分块导入**　若任一二进制分块不足以容纳已声明的顶点标量，工程会拒绝整组分块，并保留原活动场景。

- **原始点云裁剪（RC2 候选）** 修正共享分界面的舍入误差。LAZ 分块表不完整或 PLY 暂存行数据不足时停止发布。每块完成后及时释放该块暂存行，降低多块任务的空间峰值。单块裁剪仍需暂存空间。已做 Linux 无界面验证，Windows 验收、发布和安装尚未进行。

- **高斯 GLB 导入与集合导出（RC2 候选）**　3DGS、2DGS 在提交工作副本前核对局部位置范围和属性布局。最后一次进度回调后若发现源文件已变化，整批停止发布。工程和源文件格式不变。仅通过 Linux CPU 检查，Windows 和渲染待验收，未发布。

- **运行环境检测（8ef45bb5 + RC3）**　导入及 3DGS、2DGS 预检拒绝不匹配的报告和未完成的自检。视频检测区分 FFmpeg 和 ffprobe，保留 OpenCV 回退。训练预检保留选定的虚拟环境入口。源码安装脚本在仅检查模式下跳过 Miniforge 安装和运行目录创建。已绑定源码的批次请用原版本打开。仅通过 Linux CPU 检查和 PowerShell 静态复核，Windows 与 CUDA 待实机验证，未发布。

- **RC2 场景保护**　追加或替换模型时，若文件长度不足以容纳二进制 PLY 声明的顶点标量，工程会保留当前场景和变换。存在未保存的删点时，先检查文件再询问是否放弃修改。该检查不扫描变长列表的全部内容。

- **选点与精细编辑（候选）**　点云、3DGS、2DGS 的笔刷单击按显示半径选点，开放笔划不再填充内部。
  透视下的“仅可见”选择增加深度限制，每格以最近点为准，向后最多容许 0.6%。近距拾取遵循近裁剪面。
  微小旋转和跨轴细调可撤销、保存，溢出的变换输入会被丢弃。坐标文字与 CSV 保留双精度差异。
  源模型和工程格式保持不变。基于 [8ef45bb5](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166) + RC1 完成云端 CPU 与 Qt 离屏检查，Windows 和 GPU 待验，未发布。

- **深度点云和网格生成（RC2 候选）**　3DGS 和 2DGS 在报告完成前核对模型、坐标框架、单位和输出文件。渲染器关闭失败或关闭期间取消时保留深度证据，不发布完整点云。四种网格方法拒绝截断的二进制训练数据、尺度维数不符、模型目录内的输出和非整数面索引。TSDF 检查渲染依赖和 Open3D。GS2Mesh 核对帧号、采样遮挡掩膜与模型摘要，旧版缓存可能需要重新生成。默认值和深度定义不变。在 8ef45bb5 + RC2 上完成 Linux CPU 测试。Windows 和 GPU 待验证，未发布、未安装。

- **训练恢复与坐标导出（候选）**　3DGS 和 2DGS 的新检查点以整数列表保存 NumPy 随机状态，支持受限读取。
  旧检查点不自动转换，已暂停的显式质量计划请保留原运行环境。拒绝空工程根目录、链接或超限的恢复记录，
  POSIX 路径查询失败时报告错误。PLY 导出清理冲突单位声明，减少同坐标系重复导出的精度损失。
  以 [8ef45bb](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166) 为基础，尚未发布。

- **训练队列与进程恢复（RC1 上的候选增量）**　重新打开队列可查看已核实的活动进度和完成、失败项数。
  旧窗口无法停止接替的训练进程。显式恢复前会核对原写入进程和中断任务。损坏的事件保留在日志中。
  即使退出码为零，界面也能辨别训练进程已报告的失败和取消。仅在 Linux 的 CPU 测试样例和离屏 Qt
  中验证。Windows、CUDA 尚待验证，未发布、未安装。

- **媒体导入与内存占用**　所选文件消失、归档文件名后缀不受支持、内容为空或大小核对失败时，
  托管导入会停止并保留原场景，修正输入后可以重试。3DGS 和 2DGS 共用的 COLMAP 文本观测读取和
  求解图像校验改为分块处理。项目格式与训练默认值保持不变。基于
  [8ef45bb](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166)
  的云端 CPU 合成夹具测试已通过，尚未验证 Windows 桌面端、发布或安装。

- **工程依赖文件（RC5 私有增量，8ef45bb5）** 单文件工程保留外链 Full Mip 模型的质量记录和声明的滤波宽度文件。如果定尺度或初始化历史文件缺失，或模型、相机、纹理与记录的散列不符，工作台会停止保存。恢复原文件后可重试。工程格式不变。仅做 Linux CPU 验证，未发布、未安装。

- **单文件工程保存（候选）**　保存和另存为会先核对当前数据集清单登记的照片、标定文件、
  初始化资源和归档原件。发现缺失或校验不符时保留上次的 `.gsw`，按原路径恢复文件后可重试。
  工程格式和训练身份不变。基于 [8ef45bb5](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166) + RC1 完成 Linux CPU 合成工程验证。
  尚未验证 Windows、发布或安装。

- **锁定相机轨迹导入（RC6 私有增量，8ef45bb5）**　TUM、GSW CSV 和 JSON 以实际解析的字节核对来源。拒绝标定覆盖位姿或像素约定、无效 ID、含下划线的数值、同一文件的重复引用、无法解码的帧及托管路径冲突。四元数范数容差包含两端。3DGS 和 2DGS 共用此入口。匹配规则与保存格式不变。已有批次保留原运行环境。仅验证 Linux CPU，未发布或安装。

- **标定照片（RC2 候选）**　3DGS 和 2DGS 手动调整训练分辨率后，若原图内参、训练内参和照片绑定一致，仍可叠加已核验的原图。标定冲突或声明畸变时停用对应叠加，仍可查看原图。自由环绕时，不透明贴合照片会避开更近的其他模型。手动选图复用已核对的相机行。基于 [8ef45bb5](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166) 与 RC2。已做云端 Qt 和软件 OpenGL 检查，Windows 与硬件待验证，未发布。

- **照片叠加防漏底：** 3DGS 和 2DGS 的「照片贴合与背景延展」在前置且不透明度为
  100% 时，照片范围内不再因深度缺口或透明像素露出高斯。此模式下深度图长边上限
  提高至 2048 像素，局部深度估算从四分之一分辨率提高至二分之一。切换机位时，
  新露出的区域优先取同一张照片中同层可见的邻近颜色，减少前景重影。
  补色复用当前帧已核验的颜色，避免对每个邻点重复投影。修复开始拖动或调整
  视口大小时照片在首帧消失的问题。
  补色仅供查看，不用于测量。严格表面投影、半透明和后置叠加保持原行为，
  不改原图或模型。[之前的显示逻辑](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ed7bb0f6ea7ece0ca172daa78101c7228ad115b8)

- **二进制 PLY 加载**　3DGS、2DGS 和普通点云的常驻预览对不超过 64 KiB 的定长顶点
  按行读取。可提前识别的截断数据会在分配预览前被拒绝，读取失败时释放未完成的点和
  球谐数组。属性、坐标、抽样和项目格式保持不变。基于 [8ef45bb](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166)
  在云端 CPU 上以合成数据验证。Windows 验收、发布和安装均未进行。

- **视频导入（RC4 私有增量，8ef45bb5）**　视频改用独立归档副本，照片和视频帧重名时分别保留。导入检查 0.2–10 FPS 范围，用 Pillow 逐张验证抽出的 JPEG。部分解码失败或重建输入恢复时校验不符会中止操作。3DGS 和 2DGS 共用这条路径。旧队列请保留原运行环境。仅验证 Linux CPU，未发布或安装。

## 2026-12-20

- **重建质量诊断：** 3DGS、2DGS 和网格／深度生成设置新增只读风险简报。可查看逐图
  匹配点数、均方根和 P95 像素误差、清晰度与异常提示，定位少于三个视图的区域，
  导出全部结果到 JSON。连接点实测覆盖与指定高斯迭代的估算可见度分开显示。
  缺少有效轨迹时误差保持未知，不改变训练输入、相机位姿和准入阈值。
  [算法与限制](docs/RECONSTRUCTION_DIAGNOSTICS.md) · [此前的质检](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/181382ddec18edda2dc1fd41483cec0bd6dbb4d0)

## 2026-12-17

- **选择和视角旋转（已实现）：** 编辑时从空白处拖动可旋转视角，保留已选模型和点；
  单击空白处才取消选择。深浅主题统一为静止时显示角标，变换时显示完整边线。
  「视图 → 紧致包围盒」默认关闭，开启后记住选择，按保留点中心在各局部轴上的
  中间约 98% 估算选框。点数不足或仅有预览时保留完整框。只改变显示，不裁剪数据，
  不改变拾取范围、变换中心或导出结果。

- **编辑历史：** 删点、移动、旋转和缩放按提交顺序撤销与重做，切换工具不会改变顺序。
  悬停按钮可查看下一步；从“编辑”或“视图”打开历史面板，选择一步回到当时的状态。
  新编辑清除后续记录。历史仅限当前会话，重开后每个可编辑图层的已保存删点显示为合并步骤。
  工程格式和源文件不变。[修复前的版本](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/911bc15fe71e4ed4add16f6004f7aa238bb0fa56)

- **深色视口：** 静止时用角标提示模型边界，留出边线中段，避免遮住稀疏点和高斯轮廓。
  拖动时显示完整边框。模型在画面中较小时，边线变细、角标缩短。
  浅色主题、模型几何、选择范围和工程文件不变。
  [原包围盒实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b4d609b07e93ba645b76a12ba2fae807d03355f9)

## 2026-12-16

- **编辑包围盒跟随剩余模型。** 点云、3DGS 和 2DGS 删点、撤销、重做或重开已裁剪的工程时，
  选框、“查找模型”和变换操作器都会按保留部分更新。近边用细实线、背边用淡虚线，
  角点以短线强调。原始坐标、网格和导出基准不变，无需转换工程。

- **视口和悬停提示（已实现）：** 鼠标停留在模型或初始化预览上时不再弹出操作长条。将鼠标移到“观察轨迹球”可查看快捷键。工具栏、对话框、列表等处的长提示会按屏幕和界面比例换行，超长内容仅在浮窗中省略中段。提示框在深浅主题下沿用原有文字颜色，不影响操作、文件或训练。

- **照片优先与自由环绕（候选）：** 默认左键可上下左右连续旋转 360°，越过
  顶底不停顿。需要保持竖直时可选择“竖直环绕”。3DGS、2DGS 的前置叠加
  在可见表面优先显示标定照片，轨迹球不再给照片蒙上底色。深度估算仅供显示，
  不改变严格投影、定位相机或原文件。[上一版照片轮廓](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/817afaf1905a92cd226f0406187a290facc8c0db)

- **照片轮廓（候选）：** 使用“照片贴合与背景延展”时，暂时隐藏当前 3DGS
  或 2DGS 模型在照片投影边界外的高斯。关闭叠加后完整恢复。仅影响显示，
  不删点、不移动相机，也不改变其他照片模式。[上一版叠加](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aadd14251391681683c9ad45ee2935223e5e4fca)

## 2026-12-15

- **环绕方向一致：** 使用场景相机位姿确定竖直方向。即使任务照片尚未加载或
  已关闭，左键环绕也不会切换旋转方式。[照片叠加改动](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/dc9ba798f36d0adfc256322f4b85f01c79529acf)

- **照片叠加与环绕（候选）：** 默认使用「照片贴合与背景延展」，主体按表面深度对齐，
  周围的照片背景随视角连续变形。延展区域仅供查看，不能用于测量。
  仍可选择「照片贴合表面」、倾斜整图、居中整图和严格表面投影。
  在有标定照片的场景中，无论是否显示照片，左键均保持竖直环绕；
  按住 Alt 拖动彩色弧线才绕轴旋转。「定位相机」切到拍摄机位并显示对应的
  完整标定照片；开始环绕时恢复表面贴合，保持原有镜头视场。
  适用于 3DGS 和 2DGS，仅改变显示，不修改数据或测量精度。

- [场景照片与视口操作的修改](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bcad881f083fa6795344df25b2c4637c970a3e29)

- **场景照片与自由旋转。** 3DGS 和 2DGS 默认在模型附近显示整张照片，随视角倾斜，不再被模型深度切碎。接近侧视时仅限制照片平面的倾角。开关照片默认不改变视口旋转和平移操作。保留照片空间配准、严格表面投影、物体环绕、地形导航和「定位相机」。照片平面仅供查看，不用于测量，无需重训或转换工程。

## 2026-12-14

- **开启照片也能自由旋转。** 3DGS 和 2DGS 的配准照片现在投到当前视角。拖动可看到模型的其他侧面，松手或换照片不会跳回拍摄机位。要进入拍摄视角，请使用「定位相机」。照片背景补齐仅供查看，不修改模型，无需重训。

- [照片配准导航实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0eba8241d64d86f22c5cd5738c6901e8ed7c55b5)

- **照片空间配准的导航。** 3DGS 和 2DGS 在换片之间也能连续拖动照片和模型，远处的场景中心不再导致自由视角选图时照片不显示。「物体环绕」用左键环绕，右键水平拖动才滚转；「地形导航」保持水平，右键转向。中键或 Ctrl+左键平移。整张场景参考照片、严格表面投影、相机标定、模型文件和训练不变。[视口源码](native/src/NativeViewport.cpp)

## 2026-12-13

- 「显示照片」默认使用**照片空间配准**。模型和完整照片共用拍摄机位。旋转时自动选择相近照片，也可锁定当前照片，让照片与模型一起平移、旋转和缩放。照片显示前用蓝框标出范围。定位相机时，即使视口较窄也先显示完整照片。原来的居中预览保留在「整张场景参考照片」，核对深度仍可用「严格表面投影」。适用于 3DGS 和 2DGS，不修改相机位姿或原始数据。[此前的显示方式](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a1a9faae962d1bd321870fac0d1c6c87e421358f)

- **重建质检**：照片列表的六列表头按语言和字号分配宽度，仍可手动调宽或横向滚动。首屏保留原始输入、已注册、未注册和训练照片数；点击「数据集与诊断」或按空格展开完整路径、清单来源和准入原因。窄窗大字号下为照片行预留空间，定位相机后恢复统计摘要。窗口保持只读，不更改 3DGS、2DGS 或其他流程的训练输入和判定阈值。 [此前的布局](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a1a9faae962d1bd321870fac0d1c6c87e421358f)

## 2026-12-12

- **整张场景参考照片**现在按原比例显示完整的已核验照片。旋转视角时自动换片，也可锁定当前照片。整图不再随高斯表面变形或用邻近颜色补洞。自由观察时，相机卡片和轨迹球避开前置照片。默认不透明度从 50% 改为 **100%**；可调低或放到模型后方对照。需要按深度对齐时请选择「严格表面投影」。3DGS 和 2DGS 共用此改动，不修改原图、相机位姿或模型。[此前的显示方式](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01456391ba2bcafc25c228e39490e556efb4dfd5)

- **自适应工作区**：工具栏先收起部分文字，再将放不下的按钮移到“更多操作”，笔刷半径标签和输入框始终成组。默认侧栏按窗口宽度给模型留空间，长路径自动换行。底栏在空闲时保持紧凑，有任务、训练或日志时为正文留出空间。保留手调尺寸，可用“重置工作区布局”恢复自适应。矮视口会重排工具并缩短选中提示，完整快捷键可在视口详情中查看。不改变模型数据、相机位姿和训练参数。[调整前的工作区](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01456391ba2bcafc25c228e39490e556efb4dfd5)
- **渲染工具栏**：「显示相机」旁的「显示照片」会利用整行余量显示文字。窗口变窄时先收起照片文字，再把放不下的完整按钮收进更多选项。照片开关与下拉箭头分开占位，球谐显示箭头垂直居中。照片快捷键 **Ctrl+Shift+I** 和显示模式不变。[调整前的工具栏](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4f15c3390ea6aa6cb31e0c977bd4bb80b7524aad)
- 修复在 3DGS 和 2DGS 场景中缩放、绕转或平移时，整张参考照片可能碎裂或消失的问题。照片放在后方时，前景模型仍然可见。严格表面投影、拍摄相机标定和原始文件不变。另修复 Windows 裁剪验证结束后临时 PLY 文件仍被占用的问题。[此前的参考照片实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e93e3a97ad670f559ef3741586c323f2ded14e32)
- **转动视角时的照片叠加。** 开启“显示照片”后，按住鼠标拖动也会自动换图，照片核验完成后同步更新“相机照片”列表。用“锁定当前照片”可固定照片并自由环绕。整张场景参考照片分开处理实测表面和平面背景，避免前景跨过深度断层拉丝；仅在新露出的边缘使用相邻且颜色一致的低纹理背景作目视补齐，不作为测量依据。核对深度时请用严格表面投影。不会修改原图、位姿或模型。[此前的显示实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4f15c3390ea6aa6cb31e0c977bd4bb80b7524aad)。
- **在场景中对照整张相机照片。** 单击「显示相机」旁的「显示照片」，或按 **Ctrl+Shift+I**。默认整张参考照片随场景缩放、绕转；放到模型后方时，前面的模型仍然可见。只想看有深度支持的区域，可用右侧箭头选「严格表面投影」。没有可靠深度的部分仅供目视对照，不用于测量。两种模式都不会自动移动相机，也不改动或重训 3DGS／2DGS 模型。[视口实现](native/src/NativeViewport.cpp) [此前的严格表面叠加实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d2fb76acaeee2a317fb636a6aab00375ae3729a)。
- **原始点云分块裁剪。** 在「场景 → 原始点云分块裁剪…」提取一个三维区域或不重叠的网格。分页时仍逐块读取原始 PLY、LAS/LAZ 记录，排除已删除点，保留源坐标和属性。结果可加为可携带的新图层或另存到新目录；取消或失败不修改原件。原有网格及高斯编辑不变。[操作说明、限制与命令行](docs/SOURCE_CLOUD_CROP.md)。 [实现提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9ce18e61a1cbf7369bb9976406860940c3d26414)。 E57 分块保留原扫描站名与位姿，工程树另列分块文件名。

## 2026-12-10

- **标定照片可叠加到多层半透明的 3DGS／2DGS 表面。** 只累计同一表面的可见度，继续核对深度、正反面及遮挡。没有可对齐区域时，在一旁明确标为「仅预览」，不移动视角。模型、「定位相机」、照片透明度和原图不受影响。只改显示，不改变训练或实测精度。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d2fb76acaeee2a317fb636a6aab00375ae3729a)

## 2026-12-09

- **保存工程会保留删点和裁剪结果。** 可编辑的点云、3DGS 和 2DGS 在保存、另存并重开后保持裁剪结果，原模型不会被改写。含裁剪记录的单文件工程需要新版打开；旧工程仍可读取。只想交付保留点时请另行导出裁剪 PLY。后台任务写入时仍只更新恢复工作区，不替换已保存的单文件工程。[工程与兼容说明](docs/PORTABLE_PROJECTS.md)

- **绕转时标定照片与模型保持对位。** 3DGS 和 2DGS 用可见的显示深度把照片重投影到相符区域，不再把平面照片插在场景中。遮挡或缺少深度的区域仍显示模型。前后图层、不透明度、归档原图及「定位相机」处的完整对照仍各自独立。只改显示，不重训、不修改模型，也不用于精度测量。[视口源码](native/src/NativeViewport.cpp)

- **在中文、日文路径下保存训练检查点。** 修复 Windows 旧版 PyTorch 把已存在的目录误判为不存在的问题；3DGS 和 2DGS 均在原路径保存定时检查点。写入失败不会替换上一份完整文件。完整状态仍按原有暂停、续训和兼容性核验流程处理；保留的 PLY 或旧式定时文件不等于完整续训。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/56f2bf4afecf155a213c094d12bfdea5d4024070)。

- **场景照片叠加不再跳视角。** 3DGS 和 2DGS 都在场景参考面上显示核对后的标定照片。旋转、平移、缩放或换照不会自动切到拍摄相机；「定位相机」单独保留。参考面仅供显示，不代表实测表面，也不需要重训或修改模型。 [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14108f8c19f44779939ea6107207a863491bf17e)

## 2026-12-08

- **打开照片位置。** 在「相机照片」侧栏选中照片，点击「查看原图」旁的文件夹图标，即可在资源管理器中选中这台相机绑定的照片。训练任务定位到已核实的原图档案；照片缺失或被替换时，不打开同名文件。预览、模型和照片文件保持不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a9e135d2f22b314592d265826b99fa56f7d1a252)。

- **相机原图适应侧栏。** 点击「查看原图」或双击相机牌时，按原比例显示完整照片；调整侧栏大小也不会把照片裁成局部。仍使用更清晰的图像数据，原图文件和标定照片叠加不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98e6db0eab48dcf133ad706f047a92f624e552b7)。

## 2026-12-03

- **工程重开后可继续导出测量点云。** 另存后立即打开同一图层的新副本时，视口会载入最新的工作文件；可见点云和「导出模型」不再停留在旧会话。[此前实测的源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/176b724e0a2ad7616a57a4b56f6ba86103426e95)。

- **损坏的 LAZ 不再带退出工作台。** 解码前先核对压缩分块表，在独立后台进程中处理外部测量数据；取消或编解码失败时不改变当前图层、工程和既有输出文件。[格式说明](docs/LAS_POINT_CLOUDS.md) · [首次发现问题的源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fea61f03cd96c90986ee9ef3b1b11bb7dad467ce)。 编解码器随软件交付，桌面用户无需安装用于独立验收的 Python 工具。

## 2026-12-02

- **LAS/LAZ 点云读写。** 菜单或拖放导入标准非波形激光雷达数据，按 RGB 或强度显示，从完整源点导出 LAS 或无损压缩的 LAZ。可搬工程保留原始整数坐标、比例、偏移和测量属性；不支持的记录或中断的写入不会静默覆盖数据。[格式与边界](docs/LAS_POINT_CLOUDS.md) · [升级前的读写行为](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2c91e2556ce2029a653db46c12b1f4333078a6d8)。
- **批量高斯 GLB：** 在「所选模型」或「全部可见模型」中可为每个对象导出独立 GLB，保留共同场景位置、变换、裁剪，以及 3DGS 椭球或 2DGS 盘面的外观。显式选中的隐藏对象只计入「所选」。默认格式仍是 PLY；尺度未知或无法保真时整批不写出，不覆盖已有文件。[格式与查看器兼容性](docs/GAUSSIAN_GLB.md) · [文件及画面对照用例](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8d5b1754f81639ccbfc6e4e7e9eb9846557ad25a)。


- **XYZ/CSV 点云导入。** 工作台导出的标准文本可直接导回；外部文件可预览并指定坐标、颜色和强度列。工程保留原始测值与缺测标志；取消或坏行不会追加半个模型。现有六列导出布局不变。[操作及边界](docs/TEXT_POINT_IMPORT.md) · [升级前的导入入口](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2b00eef5d31b1d667d3af32815afd5a1a61d120c)。 模型文件窗口列出六种扩展名时，切换语言或主题仍会保留手动调整的宽度。

- **E57 多站激光扫描：**按站导入并单独显隐，工程保存重开后保留原始位姿、双精度坐标、RGB 及原始强度。可切换「按强度显示扫描站」，区分零值与缺测，不改源文件。取消或出错不留下部分导入。分页预览仍为只读，已有磁盘预览缓存首次使用时重建。[范围与操作](docs/E57_STATIONS.md)。
  [升级前导入入口的对照源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa7df18c79e27a752ef8f77f03fa4c9c49ce60c0)。

- **模型导出：** 高斯 GLB 保留形状、朝向、不透明度和球谐外观，不再只保存中心点。3DGS 使用标准椭球；2DGS 保留真实盘面，两者均可在工作台重新打开。其他查看器读取 2DGS 需支持[盘面扩展](docs/GAUSSIAN_GLB.md)。不猜测未知尺度，不近似不支持的外观。普通网格／点云 GLB 和所选／可见模型的 PLY 批量导出不变。
  [高斯 GLB 实现源码 (939060d)](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/939060d6e7ea221044bfa23b0d245688272c4086).

## 2026-12-01

- **多模型导出的大字号布局。** 窄窗口或放大界面时，范围与输出目录表单自动换行并靠顶部排列；选择父目录的按钮不再挤占路径输入框，缩放窗口不改变已选范围或路径。

- **一次导出所选或可见模型。** 「文件 → 导出模型」（Ctrl+E）可将多个模型写入一个新目录。每个模型保留独立 PLY、共同场景坐标、名称、裁剪、高斯属性与引用的贴图；取消、素材缺失或无法保真转换时不发布部分结果。原来的单模型格式和工程保存方式不变。[原单模型行为对照](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/09e1a430120556e771736c653b024cca29f552a7)。

- **Windows 安装包校验。** 发布前下载校验遇到临时服务错误（HTTP 502、503 或 504）时，会对同一个 ZIP 最多重试三次。文件标识、大小和 SHA-256 仍须全部匹配才能交付。此项只改变构建验收，不改变桌面自动更新器或工程格式。
  [此提交已复现原故障](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa5fb08abe518f8dce3d7bdc4eb2c7278615a2f9)；专项通过不能替代完整安装验收。

## 2026-11-30

- **密集拍摄的相机显示。** 蓝色相机框按机位间距留白，选中照片以暖色轮廓突出。可在「视图 → 相机显示 → 相机大小」输入数值，或用 Shift + 滚轮单独调大小。缩略图和点选范围跟随同一像面；不改原图、标定或训练数据。

- **相机框随场景缩放。** 透视视图中相机框近大远小；正交视图中，同样大小的相机框
  不会仅因前后位置不同而改变大小。放大或缩小时，蓝色相机框、选中轮廓、照片缩略图和
  点击区域同步变化。不改变相机位姿或训练数据。

- **修复旧版 PyTorch 上的 3DGS 和 2DGS 训练启动。** 照片缓存和优化器的存储统计现在兼容
  PyTorch 1.12.1／Python 3.7 和新版环境，避免相机配准成功后因缺少 `untyped_storage`
  而在首轮迭代前退出。共享同一块内存的张量仍只计一次；不改变训练参数、内存预算或用户环境。
  [实现提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ccbcc4b6cdb36623584dd35818599b3d3a461b28)。

- **整个工程保存为一个文件。** 保存或另存为默认生成 `.gsw`，内含托管数据、链接的数据集、
  所有模型及其相机旁文件和纹理。只移动这个文件即可重新打开。旧 JSON 加目录工程仍可打开，
  转换后保留原件；写入不完整时不会覆盖上次保存。[格式与限制](docs/PORTABLE_PROJECTS.md)。
  [实现提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98382c919b444b2087ec0ca06c5c595b0d18e4d2)。
  扩展名已是 `.gsw` 的旧 JSON 工程仍可原地保存并恢复训练；使用“另存为”才转换为单文件包。

## 2026-11-29

- **主菜单键盘操作。** 在工作台主窗口按 F10 可打开首个可用菜单，使用方向键导航，
  按 Esc 返回。打开菜单不会执行命令，也不会改动模型或训练任务。
  模态对话框和带修饰键的快捷键仍按原方式处理。
  [实现源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/18002cedd3dd77d5ea52fbff75e99e328c57f9a4)。

## 2026-11-26

- **修复：已完成检查点的照片关联。** 重新打开保留为内部检查点的 3DGS／2DGS 结果后，
  即使导出失败，也可以查看所属任务的已核实原图并使用标定照片叠加，无需重训。
  任务归属不匹配或有冲突时仍不会借用其他照片。

- **新增：相机标签与标定照片比较。** 可在相机牌显示照片名称和引线；拥挤时优先显示
  选中项。也可从标定相机位姿叠加核实过的照片，选择模型前方／后方、不透明度及锁定
  当前照片。关闭叠加可返回原视图。3DGS、2DGS 和有明确归属的训练预览共用此功能，
  不修改模型或训练。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fc8074a8d0909daecb27ba4c9e5db310ab06fd42)
- **照片兼容性：**仅比较能核对针孔标定的图像。注册／去畸变图与「查看原图」
  分开管理，无法核实或不匹配时不会拿其他照片替代。

## 2026-11-25

- **修复：列表和表格的隔行底色。** 媒体导入列表和任务记录的普通行在深浅主题下
  使用统一底色。选中、悬停、键盘焦点和任务状态的提示保持不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fecf2b5e697c42dccadc59d5fee0194efbd87349)

- **修复：Python 3.8 下无法查看原图。** 3DGS／2DGS 共用的照片核对兼容现有训练环境，
  无需升级 Python 或重新训练。原图与路径仍按原有规则核验。

- **修复：滚动条贴住表单控件。** 原生表单、列表、表格和面板在内容与横向／纵向
  滚动条之间统一留空，100% 界面缩放下为 8 个逻辑像素，随缩放调整。滑块原有
  宽度与操作保留，留白不占用按钮。Windows 验收与本地交付另行记录。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5e56686832be65ae1f655985640c678e77473179)

## 2026-11-24

- **修复：任务预览可查看原图。** 3DGS／2DGS 在训练中，以及暂停、取消后保留的预览，都可从该任务自己的数据集查看对应原图。不能核实原图时不会用同名训练图代替，也不用重训或改动照片。

- **修复：工程栏选择。** 卸载最后一个模型后，单击某一行不会误选整棵工程树；点击空白可取消选择，Ctrl+A 只选模型行。原始模型文件不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/516af6cee79879f61b91b3f422453636bbdd2df2)

## 2026-11-23

- **相机牌与实拍照片。** 视口用小型蓝色相机牌显示位置和朝向。实拍缩略图、
  完整视锥和按记录顺序连线可分别切换；可从相机牌查看对应照片，也可从照片
  定位相机。仅从绑定数据集读取可核实的图像，缺失、变化或无可靠关联时保留
  蓝色相机牌。相机标定、模型变换与训练不变；编译、运行验收、发布和安装分别记录。

- **Windows 托管预览：**新增独立启动包，首次在空目录中从固定启动器启动；开启自动下载后，正常退出时应用已校验的新版。经典向导版只检查预览更新，仍从官方发布页手动运行 Setup，不会在退出时自动启动下载来的安装程序。正式签名通道不变。[更新说明](docs/NATIVE_UPDATES.md#github-preview)

- **修复：** 独立 COLMAP 重建及 3DGS／2DGS 的稀疏准备阶段中，迟到的旧快照不再替换较新的点云预览。新快照允许正常减少点数，验收后的最终点云优先显示。不改变重建和训练输出。
  [修复源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4d5d8196160bdd7c54b0efdd0f7678e25c8e306e)

## 2026-11-20

- **网格设置与视口详情：**勾号、下拉箭头和数值增减箭头改用矢量图标，保留原控件与键盘操作。
  视口详情使用当前语言的界面正文字体，原始任务日志仍为等宽字体。不改变模型坐标或网格数值。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b444467292723a0fe45e7692502ede69cd4c1cc7)。远端验收和桌面交付另行记录。

- **Windows 预览版更新：**向导安装和未接入正式信任源的托管安装均可检查本项目不可变的 GitHub 发布。开启自动下载后，已校验的新版在正常退出时安装；取消退出、包损坏或被 Windows 策略阻止时保留旧版。不要求商业代码签名证书，正式签名通道不变。[更新说明](docs/NATIVE_UPDATES.md#github-preview)

- **稀疏重建预览：**关联数据集时即显示场景工具栏，首张点云快照不会把视口和属性栏向下挤；尚不可用的编辑操作仍禁用。连续稀疏快照沿用第一张有效点云的网格基准，点云真实范围照常更新；仍可导航和切换到世界零平面。本条为源码变更，不代表已发布或安装。
  [修复源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6de4af73b99a8132f31eb333bd8db5e54bd0478c) · [回归诊断源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fbecef12c4cf958a2660c1bf6cc9bd9ff8a918b6)

- **新增（已实现；远端验收待完成）：**3DGS／2DGS 训练和适用网格／深度／贴图流程
  共用只读重建质检。分开核对原始输入、所查分组注册图和已验证训练清单，可筛未注册
  照片、查看原图及切换可核验分组。有有效位姿时只在独立稀疏预览中定位并可返回，
  不跳到无来源关系的主模型。缺失、歧义、过期来源明确提示；不启动生成、不写工程或
  原数据，不改准入门槛、预设、续训及规范相机网格限制。含三语即时切换及有界异步读取。
  逐图误差、未支持的畸变相机定位仍不可用。见[范围与验收](docs/RECONSTRUCTION_QUALITY.md#read-only-image-review-2026-11-20)。
  此变更未公开发布，也未替换本机软件。
  后续保护修正空目录的取消传播，歧义身份不冒报未注册，重查预览根目录链接，并将按需
  解码限制为单图可取消队列；仍需对应源码的远端重验。
  质检相机快捷入口不能以第一个相机代替所选行；异步定位保留点击时的视角。窗口回归
  同时核对原图真实像素、150% 窄窗口和过期上下文隔离。
  独立预览明确标注显示中的稀疏点子集、相机数和只读状态。
  修正真实窗口筛选失败：筛选项和分组项显式保存字符串身份，不依赖有歧义的 Qt 重载。
  关闭或隐藏质检后不再触发延迟初检或轮询；验收夹具使用显式构建临时目录。
  相机回归按 COLMAP 世界到相机约定计算期望，并记录中心、朝向、上方向数值；0.0001 容差不变。
  锁定相机的 SfM 准入标为不适用；旧模型有评估划分或自定义图像目录而缺少可信训练清单时，不推断训练成员。
  [筛选修正源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/68bc3b7a263e6f260f454eb0c1d2a5dc8e7bf0dc)。
  [逐行导航保护](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ae81c54508b7d17f1ae86831c72428805b95df65)。
  [实现源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/87116348a54d719f2556cbddbd1913aa759313b6)。
  [只读保护与所选网格来源修正](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ca6dd21c200c8395bc81b1065845b3ad39f00ebf)。

## 2026-11-18

- **发布：**[11 月 18 日原生预览版](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview.20261118)
  的 Windows 安装包包含实时训练观察和可选的 LichtFeld 投影。[11 月 17 日版](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview)
  仍可下载。两版都只提供手动下载，不开放公共自动更新。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/390847cdc1238db7a1025eb417672e9c4dac95bf)

- **修复：**Windows 原生包补齐了 3DGS／2DGS 实时训练预览所需的后端模块。
  构建前新增来自实际打包目录的独立导入检查，原有安装包验收继续执行。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9c6b00ce898c97761359c48e52a1cb436cfddfb3)

- **修复：**Windows 上重连运行中的批任务，或向它发出暂停、取消请求时，若读取批任务租约
  遇到短暂的文件共享冲突，会有限重读并重新校验进程与会话身份。租约仍不可读或已关闭时，
  不发出命令。原有超时不变；完整 CI 和交付另行记录。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3e230eff66db5d535d1a95da5128e82767f2afde)

- **发布：**[0.3.9 Windows x64 原生预览版](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview)
  提供 Setup 手动下载和 SHA-256 校验文件。这是通过验收的 11 月 17 日构建，不含下方较新的
  训练预览改动。安装包未签名，未开放公共自动更新通道。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/726f32a42ea807e2df32255ce235706e23f4e139)

- **训练预览：**3DGS／2DGS 实时观察绑定任务、输入数据和训练坐标。原生视口校验
  快照哈希，恢复观察时接最新帧；2DGS 保留双尺度。独立 GPU 样本验证了自由导航、
  模型更新、实际增密／删点和完整状态恢复。不代表完整 LS 渲染器、CUDA／OpenGL
  共享缓冲或发布验收通过。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/645872411c0ec7369f9c6c0990665c7fc7730208)

- **实验功能：**[LichtFeld 训练预览投影](docs/LICHTFELD_VISUALIZATION.md)
  为兼容的 3DGS 训练观察提供可选的移植投影与覆盖范围限制。默认关闭，退出不保留。
  不修改训练、原模型或导出；2DGS 和 Full Mip-Splatting 保留原生路线。这是第一段源码
  移植，尚不是完整 LS 渲染器或已通过 GPU 实训验收的安装版。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c0560be52a28187867c9cbbb1602c150ff6e70da)

## 2026-11-17

- **更改：**[原生软件更新](docs/NATIVE_UPDATES.md)在启动约 10 秒后静默检查，
  此后每 4 小时检查。开启自动下载后，运行期间只下载和验签，正常退出才安装。
  不强制重启，不改训练任务的退出保护；固定启动器和签名校验不变。
  本次变更不启用公开更新源。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/726f32a42ea807e2df32255ce235706e23f4e139)

## 2026-11-16

- **已实现：**[受管版首次安装](docs/native_auto_update/FIRST_INSTALL.md)先核验引导包，
  再通过现有签名更新流程安装到新目录。拒绝已有目录，不迁移旧版。本次源码变更
  不发布公开安装器，也不启用生产更新源。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/499e9ae963eb586612ca70af247d81e1e560681e)

- **首装下载：**复用已验证的元数据 HTTPS 客户端，首次安装不再依赖 Schannel 的隐式外发凭据。
  保留签名安装包校验，已有安装的更新路径不变。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d52c290eb3536ace94ebeb1ef5b944b9707a048)

## 2026-11-13

- **修复：**开启「视图 → 显示帧率」后，点云、网格、3DGS 和 2DGS 视口停止操作也继续绘制，
  显示实测 FPS；关闭后恢复按需绘制。隐藏、最小化或暂停预览时不持续刷新，训练预览的刷新
  限制不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3f146c26bcbf7864bc02e0605789ee3d849d5239)。已实现，远端验收与安装包校验另行记录。

状态：**已实现**，远端验收另行记录；本次不公开发布或更新本机安装。

- **改进：**原生视口直接采用 SIBR Core 的 60 帧间隔计数核心，活动时显示
  实时帧率与平均呈现帧间隔，例如 `125.00 FPS (8.00 ms)`。窄视口优先
  显示 FPS，详情保留间隔。点云、网格、3DGS 与 2DGS 预览共用统计。
  间隔不是 GPU 执行时间、屏幕刷新率或训练速度。
- **新增：**「视图 → 显示帧率」默认开启并记住选择，只控制显示。保留空闲、
  等待及预览暂停的状态，不启动持续重绘。
- **兼容性：**不更换渲染器，不修改训练、工程格式或更新器。固定版本的
  Apache-2.0 SIBR 源码及声明随对应源码和二进制分发。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/050672c6884ccf74502bb9266546be2b501fa9cf)。

- **修复：**150% 界面缩放下，视口状态区不再给不在同一行的导航控件预留宽度。
  窄视口保留完整 FPS；放不下时只留详情按钮，平均帧间隔仍可查阅。Windows
  构建探针也已补齐 SIBR 头文件依赖。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/92ac8101cf178ba913c9bfe92f40f0fe447b1121)。

## 2026-10-30

状态：**已实现**；此节是源码记录，不是发布或安装回执。

- **调整：**恢复按日期整理的中、英、日更新日志及首页入口；将持续维护日志列为项目共用
  规则，并同步到 Codex 项目分叉聊天。文档校验同时检查三语历史、日期、源码引用和首页入口。
- **修复：**任务栏重新启动信息从正在运行的程序资源读取显示品牌，同时保留固定启动器
  作为启动目标。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e1ec20a69f7a44523bc747fbbb71000984864684)。
- **改进：**自动外观、空闲时的暂停和不可用的继续菜单项，通过可访问性接口提供原因说明，
  避免只显示无法使用的操作。[外观说明](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa09ab26ba637387f3b1049dc11492916cce2b11) · [暂停／继续说明](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d87343fa215389815c6cf037aef85153a5bf6b91)。

## 2026-10-29

状态：**已实现**；验证和交付仍以单独记录的对应源码版本为准。

- **调整：**产品显示名称改为 **Gaussian Splatting Workbench**，保留原有程序文件名、设置键
  和应用标识的兼容性。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b0aacf85bb5e87b82b6bfcde0ce0a6ba5728b93b)。
- **改进：**初始化和批处理表单在受限窗口内更一致地适配；补充字段可访问性和任务状态说明。
  [表单布局](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c170af833aa8b35bed560da0a403d1160b4657c0) · [字段与任务呈现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c3e667a249e0de1b4384aa3d97d29172e08a474b)。
- **新增：**独立恢复入口及显式重新验证的恢复选项；下载开始前检查可用空间。
  这些更新组件不代表已开放公共签名更新通道，也不证明完整首次安装／更新流程已验收。
  [恢复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3ed5a4857ded622e9c188847494bc4d2c59ed650) · [空间预检](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9db10d37bb0e9d2ce60d38d91c573dab530a6d2e)。
- **文档：**加入真实 3DGS／2DGS 训练阶段与原生界面操作视频，明确说明使用合成输入和
  已保存阶段回放；演示不作为重建画质、精度或性能基准。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7222c1203ebdc791d89d02768baf81cf27275915)。

## 2026-10-28

状态：**已实现**；隔离组件检查不等于整套软件或公共更新通道验收。

- **改进：**初始化内容可在受限窗口内滚动，保留底部操作按钮可达。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa1c39fe2fcf5cacd3bb39e266a2b0bc10dc9b7b)。
- **新增：**默认静默的**帮助 → 软件更新**界面，支持三语即时切换。联网仍需兼容的可信引导
  组件和已配置的签名更新源，不表示已有公开服务。[更新界面](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/55064f8c5c5b26d99f6feab1d063423e20af1e7e) · [主程序接入](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ce3e4e044647dfd59a9508674f77c2ed5db74320)。
- **安全：**加强完整压缩包／源码验证、长 Unicode 更新路径、离线启动检查和显式回退验证。
  这些保护不构成生产签名或公共更新源批准。[路径与回退](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa1c39fe2fcf5cacd3bb39e266a2b0bc10dc9b7b) · [离线启动与源码证明](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ce3e4e044647dfd59a9508674f77c2ed5db74320)。

## 2026-10-27

状态：**已实现**；存在源码提交不代表已有桌面安装完成更新。

- **新增：**随工程保存的自动／固定网格间距、网格／坐标轴可见性、显示单位和只读视口详情。
  用空闲／等待状态替代过期 FPS；显示设置不改变模型尺度，也不代表重建精度。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d9e1d361fa5daee23617852bcacf11cd64156d50)。
- **修复：**隐藏最后一个可见模型时保留画布布局和参考平面，避免改变视口尺寸或重置参考基础。
  [画布布局](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6ea81a50c0f8641c03056d9f5fa0922096ec8d70) · [参考范围](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/17cef1e1222b07c7e4109de59deab5a3e4294d7d)。
- **新增：**固定原生启动器和经校验的版本目录原子发布；后续修复快捷方式选项保留与活动版本
  指针替换。正在运行和用于回退的版本，与新准备的版本目录相互独立。
  [启动器与发布](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8653293e4ce7209ce9396cc597a89e199ead4da4) · [快捷方式保留](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/32f8e8d904ea462d5ace2717211170fb54466045) · [原子替换](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/87a797bd2fe5072df1a72e5587414841f62ee494)。
- **修复：**worker 原子发布状态文件时遇到 Windows 短暂文件共享冲突，采用有界重试，
  不再立即失败。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b87448ece4bb5664b713881a00ebd553bebb085e)。

## 2026-10-26

状态：**已实现**；后台渲染检查不替代录屏所示前台异常的实际复测。

- **修复：**静态高斯对象拾取改用只读路径；混合模型选择、叠加层独立处理并恢复 OpenGL
  状态和像素读回，选择操作不应修改模型数据或其他模型的渲染状态。
  [高斯拾取](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c8901e2ff70845d23f97a724da34afe8d6552bb6) · [混合模型状态隔离](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14be3f9aba02d166a5f25db817f67887c5c6cb0f)。
- **修复：**翻译生成统一由共享资源目标负责，避免多个使用方在语言切换时并行读取未完成的目录。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d8df7867e475e4f271eb9c1a505895c6c47b8d90)。

## 2026-10-25

状态：**已实现**；不据此承诺通用加速比例或内存硬上限。

- **改进：**隐藏模型保留坐标身份，视口重绘和资源调度按需进行；隐藏数据推迟不必要的 GPU
  资源申请。[按需调度](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/253b35fec2ebea58822066ce2b280129745f8207) · [隐藏数据资源](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/68186326266ef9cd6abc7a3a0294e4599cc630e9)。
- **修复：**磁盘分页数据导出时保留原始数据来源；包启动检查隔离旧运行残留，不接受过期文件。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bd521628558d62612c8d077df0bd6a655fd70f03)。

## 2026-10-24

状态：**已实现**；这些查看控件不会自动配准或合并独立重建。

- **新增：**工程树逐模型眼睛按钮，显示／隐藏状态随工程保存；名称选择与可见性更新保持分离。
  [可见性控件](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b7c91307813c46b9258d48e2fdb3c9c365cee3a0) · [保留选择](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3552eb20374f321cf19a60dbb352681d05761597)。
- **调整：**采用 Blender 衍生轴向导航：点击轴进入对应正交视图，从轴向视图自由旋转时恢复
  透视；平移和缩放保持当前投影，移除中心投影切换控件。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4627ae3db353f027dbb01e695d0563f3e8ac6ea5)。

## 2026-10-23

状态：**已实现**；实验性方法执行不等于最终画质或独立几何精度验收。

- **新增：**完整源数据的 3DGS／2DGS PLY 变换烘焙，保留属性保真度。不支持的非均匀变换
  与方向球谐组合明确拒绝，不静默近似；双尺度 2DGS 不添加虚构厚度。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0a7116bba76ee83ad53b0567df91e60e5f079dba)。
- **新增：**默认关闭的实验性质量计划及 Mip 感知交付。3DGS／2DGS 共享工作流身份和遮罩／深度监督，
  但不会把体积方法直接当作等效的面元算法；MCMC 仍需独立验收，在桌面选择器中不可用。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bc09c7dbe3b103c7b54617b123bd5a89ee1d4120)。
- **修复：**处理等价 Windows 结果路径和持久元数据共享，避免已记录的成果发布／暂停失败。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0bbea50994a0dea6431672977887d6fc5b9bc470)。

</div>
