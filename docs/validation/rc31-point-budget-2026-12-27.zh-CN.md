# RC31 点云分页与 Linux 内存探测复核

[RC31](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6b83014b10350ba54ec0b7fb6e627d968342ed37) 的点云测试在本次平台上原本就能完成，重复校验与淘汰扫描有可测的 CPU 开销。Linux 的系统内存探针确实缺少实现。[逐项记录和 SHA-256](rc31-point-budget-2026-12-27.json)列出两个版本、独立观测程序和失败项。源码候选的 native 树为 `88ba950426a7d6eb2172d2a1a01141efbfd53a1c`。

## 结果和分母

[RC29 原回归](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/27b112ab7ec9e43e243211d0c4698567be89e3ea/docs/validation/rc29-native-regression-2026-12-27.zh-CN.md)中，#76 两次注册测试及一次原程序直接运行都没有在 30 秒内稳定，三次的 RAM 预留均为 165,888 B。#160 在无图形上下文和 llvmpipe 两种情况下都停在 `systemMemoryKnown`。

本次沿用其编号，按原参数与时限直接运行七个入口。RC31 为 6/7，候选为 7/7。未重跑整套 194 个注册项。重复运行、附加观测和下表中的 QtTest 小项均不增加七项分母。QtTest 数量包含初始化和清理。

| 原入口 | RC31 | 候选 |
| --- | --- | --- |
| #44 资源预算操作 | 通过 | 通过 |
| #52 三语、双主题、150% 窄窗口 | 通过 | 通过 |
| #76 点云分页、清场和重试 | 3/3 | 3/3 |
| #105、#106 文本点云常驻、分页 | 2/2 | 2/2 |
| #159 共享资源账本 | 14/14 | 14/14 |
| #160 原探针测试 | 2/4，两个业务断言失败 | 4/4，使用原测试源码 |
| #160 加五项 Linux 解析检查 | 无 | 9/9，含上行四项 |

Debian 13 x86-64，GCC 14.2，Qt 6.8.2，`-O0 -DNDEBUG`。独立进程使用现有 cloudmesa 虚拟屏幕插件和 EGL，探针报告桌面 OpenGL 4.5 Core、Mesa 25.0.7 和 llvmpipe LLVM 19.1.7，两个渲染线程。Xvfb 无法建立本地显示套接字，XCB 启动失败，未进入测试。这里没有复现 RC29 的 XCB 环境，也没有用其他平台的通过结果覆盖原失败。

基线提交 `6b83014b10350ba54ec0b7fb6e627d968342ed37`，树 `e466102b2e3b2831aae11e5e84568c9e856a739b`，native 树 `376e0daf00a4b00df0caf0e583dc684f250d11ae`。复用既有依赖及桌面对象，重新链接未改动版本与原应用 SHA-256 相同。候选桌面只替换 NativeViewport、SystemResourceProbe 和 ResourceBudgetDialog 三个编译单元。测试入口、页面上限、上传时限和渲染参数保持不变。三语检查通过，2,957 条 UI 文本、3,095 个词条，配套测试 17/17。

## #76 的实测开销

[原入口](../../native/src/PointStreamingSmokeTest.cpp)通过 `setScene` 加载 48³ 个带颜色的点，用现有诊断开关进入正式八叉树路径。分辨率 640×400，RAM 128 MiB，图形预算 64 MiB，稳定窗口 30 秒，进程限时 60 秒。下表时间从开始设置场景计，含首次加载，不含后续清场与重试。数值来自未插桩应用。

| 版本 | 首次可见，毫秒 | 首次稳定，毫秒 | 稳定中位数，毫秒 |
| --- | --- | --- | ---: |
| RC31 | 979、815、842 | 16,155、17,034、16,751 | 16,751 |
| 候选 | 531、467、598 | 6,223、6,009、6,278 | 6,223 |

六次均通过清场、部分常驻时取消、重新打开和收回预留的断言。原始点 110,592，叶页 512，包含各层级缓存的常驻样本为 364,544，图形账本 5,832,704 B。六张稳定帧 PNG 逐字节相同，均有 70,371 个符合原颜色判别的像素。输入 SHA-256 为 `75412125f0db9a2dec8837315cc010116153d82456001a9d7f85eff8d06f4423`。共享环境的负载会变化，样本数有限。

另外在隔离副本用 QElapsedTimer 统计 [drawPointCloud](../../native/src/NativeViewport.cpp) 内 [isValid](../../native/src/PointCloudCache.cpp) 的调用和 `evictPointCacheUntilFits` 的耗时。每次校验都要查数据文件，并遍历 585 个节点。原版从第一次非空颜色绘制到首次 585 块常驻，共 160 次颜色绘制、45,619 次完整校验，累计约 4.48 秒。仅修改点云路径后为 74 次绘制、74 次校验，累计约 7.82 毫秒。首次完全常驻的单次绘制从 512 次完整校验降为 1 次。两次都没有淘汰任何页，淘汰函数累计时间约从 664.5 降至 62.8 毫秒。

原版在序号 52 和 141 的绘制中都预留 165,888 B，读取加待上传为 16 页，常驻块从 235 增到 523。该预留随后归零。它可以出现在正常进展中，未证实死锁、泄漏或 RC29 超时的唯一原因。候选只在同一绘制过程中复用校验结果，下一次绘制和每次读页仍会重新检查。若新页已能放入现有预算，直接跳过保护节点集合的构建。读取并行度、失败重试、取消、替代节点、可见性、坐标及源点均未改动。

## 超过默认编辑上限的实际拖放

额外使用只替换工作区拖放测试驱动的独立程序。关闭强制分页变量，生成 216³ 个点的二进制小端 PLY，六个 uchar 属性依次为 x、y、z、red、green、blue。按 z、y、x 三层循环从 0 写到 215，RGB 固定为 220、35、180。输入 60,466,358 B，SHA-256 为 `3b3763f31444901abc4f86d0fa9a9d97bcb95e774be786225f078859595a25c4`。两个版本各运行一次。

- 在真实主窗口触发资源预算动作，把 RAM 设为 1 GiB、图形上限设为 64 MiB。向 320×200 视口发送本地文件的 Qt drag-enter 和 drop 事件。两版均载入 10,077,696 个源点，超过默认可编辑上限，自动进入只读分页模式。逐叶合计为全部源点。
- 以正 Z 轴聚焦，首批有 25,165,824 B 读取预留。通过工作区文档隐藏图层，预留均回到 0。恢复显示后，原版与候选到稳定分别用 18,330 和 18,510 毫秒。这组数据没有显示速度收益。
- 稳定时均显示 176 页、4,092,288 个样本，常驻 4,190,592 个样本，图形账本 67,049,472 B。着色像素均为 25,407，RAM 和图形预留均为 0。随后拖入普通四点文件并切回大图层。两层仍存在，两个文件哈希、原图层平移、旋转和缩放不变。回切只验收层身份和分页状态，未要求相机自动恢复为第一次聚焦的画面。

## #160 和预算窗口

此前 Linux 未填写系统内存快照，1 GiB 的手动 RAM 设置仍受 512 MiB 回退限制。本次拖放中，修订后的窗口显示 2.37 GiB 当时可用内存，账本实际采用 1 GiB 上限。llvmpipe 的独立显存仍为未知。未更改共享账本、10% 保留规则、512 MiB RAM 最低预留或网格路径。Linux 可用内存的测量结果会影响使用同一账本的加载决策。

[系统探针](../../native/src/SystemResourceProbe.cpp)从 [procfs](https://docs.kernel.org/filesystems/proc.html) 读取 MemTotal 和 MemAvailable。只在[严格提交策略](https://docs.kernel.org/mm/overcommit-accounting.html)下使用 CommitLimit 减去 Committed_AS 的非负差额约束可用量。其他策略下，账本使用可用 RAM 作上界，窗口显示单个可用量。未把它标为 Windows 的进程提交余量。

根据进程的控制组归属及挂载信息，检查可见的 [cgroup v2](https://docs.kernel.org/admin-guide/cgroup-v2.html) 硬上限与当前用量，或 [v1](https://docs.kernel.org/admin-guide/cgroup-v1/memory.html) 的相应计数。取可见祖先余量的最小值。多重挂载用覆盖祖先范围更广的路径。已测出的零余量保留为零。非根控制组无法定位、有限上限缺少用量或关键计数无效时保留未知回退。

这台云机仅暴露根归属，未挂载可见 cgroup 文件系统。应用实测只用了可读的 procfs 物理内存，无法推断命名空间外的上限。严格提交、v1/v2 和零余量只用隔离的解析样例验证，未改系统设置或制造资源耗尽。早期实现遇到优先出现的子树挂载时漏掉父级零余量，新增回归断言先得到 4,194,304 B，修正后为 0。未把节流阈值或可回收页估计当成额外可分配空间。

## 普通场景对照和复验

1,271 点的文本导入分别走常驻和分页。每种模式下 CSV、XYZ、映射 PLY、两份重新导入 PLY 和结果 JSON 共 12 份文件前后字节相同。原测试各进程仍有一次临时锁清理警告，未改锁逻辑。分页截图一致。常驻模式原测试允许俯仰角超过 89.99° 就取图，首张 RGB 和强度图存在差异，原版自行重跑也有差异。独立观测记录到候选首次取图为 89.9954834°。在各次原检查完成后另外等待 1,100 毫秒补拍，双方均为 90°，两张补拍图分别逐字节一致。原验收没有加等待。

使用独立的测试构建、临时用户目录和支持桌面 OpenGL 的 Qt 软件渲染显示。以下变量指向对应构建的应用、探针和账本测试可执行文件。每项用新的临时工作区执行。文本证据输出到独立的 GSW_TEXT_POINT_EVIDENCE，点云帧输出到独立的 GSW_SMOKE_OUTPUT_DIR。

```bash
export LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe LP_NUM_THREADS=2
export QT_OPENGL=software GSW_EXPECT_SOFTWARE_RENDERER=1 GSW_USE_NON_NATIVE_DIALOGS=1
timeout 30s "$APP" --smoke-test-resource-budget --language zh_CN
timeout 60s "$APP" --smoke-test-resource-budget-ui --language zh_CN
timeout 60s "$APP" --smoke-test-point-streaming --language zh_CN
GSW_FORCE_POINT_PAGING=0 timeout 120s "$APP" --smoke-test-text-points --language en_US --theme dark
GSW_FORCE_POINT_PAGING=1 timeout 120s "$APP" --smoke-test-text-points --language en_US --theme dark
timeout 30s "$LEDGER"
timeout 30s "$PROBE"
```

额外计数、补拍和大样本操作使用独立驱动，不计入七个原入口，不随应用启用。未验证 XCB 正向路径、实际受限 cgroup、Windows、硬件 GPU、帧率、其他 RC29 失败项、训练、签名、安装和快捷方式。没有外部 CI 或发行操作。
