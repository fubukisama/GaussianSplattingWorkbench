# RC26 Windows / Qt 静态兼容性审阅

2026-12-26。比较 [RC19](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4703c9b1aabfce691993e098d3571dece0e783f3) 与 [RC26](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f)。差异共 70 个文件，工作流未变。以下行号指 RC26，C++ 产品文件位于 `native/src/`。只检查新增路径及其调用链，未确认需要修改产品默认行为的跨平台缺陷。没有运行 Windows、Qt、CI 或 GPU 测试。

## 优先补齐的验收缺口

1. **几何报告选件依赖 Qt 控件。** `native/tests/GeometryEvaluationDialogUiTests.cpp:68–76,314–325,369–390` 用定时器查找活动的 `QFileDialog` 及名为 `fileNameEdit` 的子控件。测试入口没有强制选用控件对话框。产品 `GeometryEvaluationDialog.h:213–215,254–274` 调用静态文件和目录选择器。原生选择器不保证暴露同一控件树。工程和扫描探针已分别在 `native/tests/ProjectPortabilityUiTests.cpp:218–220` 与 `ScanImportUiTests.cpp:413–419` 设置 `AA_DontUseNativeDialogs`。建议仅在几何自动化探针创建 QApplication 前采用同一设置，另用正常桌面程序核验原生文件选择、取消和重开。不要从控件探针推断原生选择器通过。
2. **扫描内存数字依赖 Linux。** `native/tests/ScanImportUiTests.cpp:111–117,317,332,361–364` 只读 `/proc/self/status` 的 VmRSS、VmHWM，读不到返回 −1。Windows 记录中应把该值列为不可用，不能拿它算节省量。若需要 Windows 证据，可另记当前及峰值工作集、单位与采集时点，分平台对照。该限制位于测试探针。
3. **Ctrl+E 键盘路径尚缺直接证据。** `MainWindowUi.cpp:1335–1340` 绑定快捷键，`MainWindow.cpp:3187,3267–3269,5864` 控制可用性并分派单个或集合导出。RC26 改动涉及 E57 格式说明及 LAS 颜色范围检查（`ModelExportDialog.cpp:355–366`、`LasModelExport.cpp:75–82`）。`LanguageSmokeTest.cpp:1332–1336,1363–1364` 检查快捷键再调用 trigger，`MultiModelExportSmokeTest.cpp:198` 也直接触发动作。建议在正常 Windows 主窗让视口、场景树、可编辑文本框依次获得焦点，实际按 Ctrl+E，记录谁处理按键。对照菜单打开同一导出框、取消后无新文件、编辑锁定下单次导出。文本编辑器自身快捷键需单独判读。

## 文件与进程的边界条件

- **大小写及 Unicode。** 新增 `CameraFileLookup.h:12–24` 逐层查固定拼写 `cameras.json` 并在工程边界停止，显示和打包分别从 `CameraTrajectory.cpp:704`、`PortableProject.cpp:200–206` 调用。后者用原拼写查 entries，入包则按 NFC 和大小写折叠做冲突检查（56、128–140 行）。请用两种目录大小写策略检查祖先层 `Cameras.json`，核对显示、保存、搬移重开是否仍用同一份记录。不要将不同名称自动合并。图像文件夹对照按完整文件名精确匹配（`QualityMeasurementDialog.cpp:381–413`），大小写不同的配对应保持明确拒绝。
- **路径长度和回执。** `GeometryEvaluationDialog.h:167–178,282–285` 追加 `geometry-<UUID>`，并在统一分隔符后逐字比较回执。无末尾斜杠的父目录到 `distances.npz` 新增 60 个 UTF-16 单元，200 单元的父目录便得到 260 单元的可见路径。此为长度算例，不能单凭它判定 Windows 失败。`native/backend/atomic_file.py:106–131` 同级暂存名至多 32 个字符，暂存成功不能证明最终路径可用。`native/backend/geometry_evaluation.py:734–752` 在文件关闭后新建结果目录的发布步骤使用 rename。建议保留当前系统策略，记录实际长度及 LongPathsEnabled，用中文、日文、空格和不同盘符大小写分别检查回执与最终文件。失败应保留原报告，不能为通过检查而放宽文件身份要求。
- **编码与提交。** 几何 worker 已显式设置 UTF-8 管道（`native/worker/geometry_evaluation.py:68–75,116–126`）。`native/worker/test_geometry_cli_utf8.py:25–27,84` 设置 cp932，`native/tests/PathHandoffTests.cpp:161–188` 覆盖相机数据准备的深层路径，均不能代替 E57 读入与 LAS 写出。`E57Import.cpp:113–115,178–179,210` 将 UTF-8 路径交给 E57 库，按站提交临时 PLY。`LasPointIO.cpp:38–43,200–212` 在 Windows 用宽路径，区分私有交接与用户目标提交。`PortableProject.cpp:673,724–735` 禁用直接覆盖回退，已有工程在归档提交后仍可能单独报告恢复记录更新失败。建议只在临时副本上检查目标被占用、取消、解除占用后重试，分别核对旧文件摘要、暂存目录和归档与恢复记录的提示。
- **辅助进程的关闭时序。** `ReconstructionReviewDialog.cpp:314–339,411–422` 将仍活跃的本次检查进程交给应用对象，Starting 等到 started 再 kill，NotRunning 后延迟释放。`ReconstructionReviewSmokeTest.cpp:1682–1695,1836–1845` 检查关闭后等待释放、无旧回调及切换工程。等待时仍有事件循环，不能覆盖立即退出整个应用。几何框普通关闭走管道取消，父对象析构才等 1500 ms 后兜底（`GeometryEvaluationDialog.h:131–139,184–204`）。图像框另有取消及析构超时保留暂存的逻辑（`QualityMeasurementDialog.cpp:323–332,632–649`）。Windows 应分测启动中关闭、运行中关闭、启动失败、立即退出应用和重开，观察各自子进程、旧报告、临时文件及是否误报完成。

## 现有 Windows 计划的适用范围

- `.github/workflows/native-windows.yml:43,59,97,104–125` 有 Windows 2022、Qt 6.8.3、软件 OpenGL 及重建检查分片。`native-reconstruction-diagnostics.yml:38–42,75–83` 专项入口要求候选为单父提交并核对变更范围，RC26 是四父合并提交，不能直接作为该专项的候选输入。保留既有约束。两个独立探针 `native/tests/ProjectPortabilityUi.cmake:1–17`、`ScanImportUi.cmake:1–15` 需显式注入并替换 main，普通构建不自动包含它们。
- `.github/workflows/native-multi-export.yml:94–101` 包含三语言多模型导出及文件测试。`native-scene-visibility.yml:82–99,146–150` 配置软件 GL 和场景可见性测试。Linux 记录见 [表面拾取](surface-picking-2026-12-26.md) 和 [导航](scene-navigation-desktop-2026-12-26.md)。`NativeViewport.cpp:3165–3174,9273–9302,9557–9593` 的世界坐标拾取仍需读取颜色与深度，静态高斯的部分命中判定可走 CPU。应在 Windows 记录实际 GL 厂商、渲染器、版本和缩放比例，分别检查多层遮挡、邻近像素和上下文恢复。Linux llvmpipe 记录不能替代 Windows 软件 GL 或实际显卡结果。

复核范围可用 `git diff --name-only 4703c9b1 a31f9bbc`、`git show -s --format=%P a31f9bbc` 与 `git show a31f9bbc:路径` 离线检查。上述建议未执行，未更改任何工作流、权限、程序或测试默认值。
