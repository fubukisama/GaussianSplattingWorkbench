# RC29 独立原生测试回归 · 2026-12-27

使用 [RC29 产品基线](rc29-2026-12-27.zh-CN.md)和独立测试程序，在 Linux XCB 与 Mesa 软件渲染环境中执行。[完整测试矩阵](rc29-native-regression-2026-12-27.json)按测试项目和名称去重，编号只在对应项目内有效。原版手工对照与 CTest 的重复执行均不增加分母。

| 范围 | 注册 | 通过 | 失败或异常 | 超时 | 中断 | 未跑 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 主项目原有注册 | 190 | 179 | 7 | 0 | 0 | 4 |
| 主项目新增探针 | 2 | 2 | 0 | 0 | 0 | 0 |
| 更新器原有注册 | 1 | 0 | 1 | 0 | 0 | 0 |
| 更新器新增探针 | 1 | 1 | 0 | 0 | 0 | 0 |
| 合计 | 194 | 182 | 8 | 0 | 0 | 4 |

本轮运行 190 个不同的注册项。扣除 3 个附加探针，原有注册中 179 项返回通过、8 项失败、4 项未运行。其中 #43 在 Linux 上直接返回成功，未执行 Windows 标题栏检查。仍有 8 项失败，本报告不能作为发行验收通过的依据。

表格采用每项最后一次实际结果。按各项第一次尝试统计，172 项通过，15 项断言或进程失败，0 项异常，1 项超时，2 项中断，4 项未跑。所有尝试均保留在矩阵的 attempts 中。共 17 个批次，15 个有逐项 JUnit，另 2 个以已观察到的完成记录和中断状态为依据。批次结束时尚未启动的测试不算作该批次的一次尝试。探针每次按要求自动运行，重复结果只占一项。未运行的选配测试不计入当前配置的注册分母。

- 最后一次失败、异常或超时的项目为 #45 `native_resource_budget_mesh_transition`、#60 `native_window_appearance_ja_JP`、#76 `native_point_streaming`、#79 `native_adaptive_display_layout`、#118 `native_resource_budget_hidden_mesh`、#126 `native_mesh_default_complete_surface`、#160 `system_resource_probe`、更新器 #1 `update_ui_public_boundary`。
- 没有待续跑的中断项。
- 未运行的项目为 #50 `native_resource_budget_large_mesh`、#114 `native_gaussian_click_visibility`、#119 `native_gaussian_interaction`、#120 `native_light_gaussian_interaction`。

可读取到的小项汇总使用每个注册项末次日志。QtTest 报告 900 通过、8 失败、22 跳过，含测试初始化和清理。Python unittest 报告 701 项，其中跳过 56 项。两类小项和独立 smoke 检查口径不同，不相加。未逐条输出原因的 Python 跳过项只计数量。

## 运行记录和复核

- 命令行首轮 19 项共用 280 秒外层上限。前 10 项中 9 项通过，#2 的工作进程清空 PYTHONPATH 后找不到 plyfile，#11 运行时到达批次总限，尚未得到 CTest 结论。为原有解释器配置能直接解析同一份 plyfile 的隔离运行环境，并在后续命令行批次允许读取已有 Python 字节码。没有联网安装或调整断言。#2 的两项 unittest 通过，#11 在原 180 秒限制内完成，报告 94 项、跳过 2 项。其余首轮未启动的项在后续批次单独选择。
- 跨格式批次 15 项均通过，含 1 个软件 GL 探针。LAS 独立回读分别覆盖编解码 25 条、常驻 5 条、分页 5 条，E57 常驻、分页和站点字段通过。PTX 为原生扫描解析测试，文本同时有字段和真实窗口测试。几何产物、独立比例约束报告、恢复存储和可移植工程测试通过。工程可移植套件报告 29 项。三语上游导航、视口显示和多模型导出通过。
- #43 在 Linux 上由 CTest 记录为通过，但源码只在 Windows 下执行原生标题栏操作，日志也明确输出该路径不可用。此项没有验证最小化与还原。
- #40–42 初次运行时，每项在三种界面语言和两种缩放比例下都未能通过“桌面”导航断言。qtpaths6 确认临时 HOME 下缺少 Qt 指定的 Desktop 子目录。已在 #46 运行期间为当前虚拟账户补建该目录，之后的窗口外观测试使用该环境。复验使用另一个全新的临时账户。
- desktop 批次的外层 690 秒上限在 #58 运行时到达。我在运行期间修改了临时调度脚本，脚本的收尾命令报错并覆盖了该批文本日志，退出码为 127，未生成 JUnit。前 23 项（含探针）使用事先保存的结构化检查点。#55、#56、#57 的 CTest 完成行分别明确显示通过，耗时 287.11、13.18、22.92 秒。#58 首次仅记录中断，不计作 CTest 超时。用独立同配置目录续跑 #58–61 和 #78–82，保留各项既有上限。
- #14 首轮执行时 GSW_CAMERA_IMPORT_EDITOR 指向的 gsw_initialization_editor_ui_tests 尚未构建，三语 Qt 导入步骤报 FileNotFoundError。链接目标后 #14 的 12 项全部通过，含 test_qt_three_locales_to_worker。
- #152 首轮 QtTest 57 通过、6 跳过。设置导出解释器与仓库路径后，三个真实子进程坐标导出用例都通过，合计 60 通过、3 跳过。跳过的三项分别需要真实高斯训练模型、真实 SPZ 回读输入和真实 GPU 训练结果。
- 独立模拟批次有 11 个工作流注册和 1 个探针，全部通过。两种后端的恢复测试基于合成任务记录和辅助进程。
- #45 在独立两三角形参考面可见后，将 RAM 保持为 1,024 MiB，GPU 预算从 512 MiB 调至 64 MiB。加载 1,024 格边长的连接网格时报告网格预览及纹理预算不足。此消息可由多个拒绝路径给出，无法由此确认主机缺少内存。直接使用 RC29 原始程序相同参数，得到相同消息和失败断言，退出码 2。
- #46 首次在 120 秒上限终止。串行和同批加载各记录 1 个常驻和 1 个分页网格，图形内存用量 66,748,416 字节、预留 0 字节。首轮余下断言没有完整结论。结束其他批次后单独复核，原 120 秒限制下用时 113.41 秒，通过并记录了两种加载方式和预留资源归还。
- #49 在降低预算前的前置条件失败。红、蓝表面各显示 109,528 和 48,168 个像素，但图形内存为 66,236,640 字节，没有进入原测试要求的区间（大于 64 MiB，至多 80 MiB）。首轮未能检查随后降低预算时的缓存回收。单独复核时达到 67,771,536 字节，预算从 80 调至 64 MiB 后用量降至 67,089,360 字节，重载信号 0 次，两块表面均可见，原断言通过。
- #76 在 1,774 毫秒时已有彩色点云画面。其后 30 秒内未达到全部分页稳定且释放预留资源的条件，观测到 135 次换帧，分页尚未完成，RAM 预留 165,888 字节，图形内存预留为 0。单独复测时 1,724 毫秒出现画面，156 次换帧后条件仍未满足。直接调用未改动的 RC29 原程序时 2,025 毫秒出现画面，169 次换帧后也失败并返回 2。三次均预留 165,888 字节 RAM。未进入后续清场与重试断言。
- 未执行的高负载项按共享资源预算保留。#50 使用 5,120,000 个三角形和 4 GiB RAM、1 GiB 图形内存预算。#114、#119、#120 是 512,202 个高斯元的点击或交互场景，单项上限 600 秒。Windows 专用注册、真实 COLMAP、显式诊断抓图和签名更新夹具不在当前注册分母内。真实模型导出、硬件训练、私有数据等扩展场景没有作为合成结果计入。
- Python 内部跳过分布为 #5（1）、#7（5）、#8（2）、#10（1）、#11（2）、#30（41）、#31（4）。对应代码包含 Windows 路径及进程相关条件，以及 Torch、CUDA 和可选几何运行库的条件。隔离解释器未发现 torch、cv2、open3d、trimesh。用例未逐条输出跳过原因，不能把全部跳过都归因于缺模块。QtTest 的 22 个跳过项分别在 #148（2）、#152（3）、#153（1）、#155（1）和 #165（15），包含进程树 Windows 专项和外部模型输入。函数名保存在矩阵中。
- 已通过的工作区与原生检查还包括 #148、#149 工程文档和版本接纳、#162 持久产物、#163 外部备份、#164 数据集导入计划与 #170 场景格式。三种界面语言各自的明暗场景可见性和 #115 多高斯模型隔离通过。
- #55、#58、#61 从中文、英文、日文各自起始，按原 300 秒单项限制完成语言与主题切换，耗时分别为 287.11、280.33、289.88 秒。#80–82 三语任务操作全部通过。#127–132 三语明暗文字纹理全部通过。
- #79 在 100% 缩放时，项目和检查器面板的最小宽度为 0，任务面板初始高度 138 像素，均符合要求。任务面板最小高度 24 像素，超过标题高度 21 加 2 像素的上限。主构建目录复测和 RC29 原程序直接调用均为 24 像素及同一断言。检查位置为 [main.cpp](../../native/src/main.cpp#L2455)。
- #126 与 #45 使用同一数量级的 1,050,625 顶点、2,097,152 三角形网格。#126 测量默认策略，首轮 15,288 毫秒完成解析、18,139 毫秒完整显示，超过 10,000 毫秒门槛。排除同时运行的其他测试和编译后，解析耗时 16,606 毫秒，完整显示用时 18,658 毫秒，仍然失败。#123、#124 分页表面对照和 #125 小网格延迟通过。未开启编译优化且使用软件渲染，这两点都会影响耗时，不能用该结果推断硬件性能。
- #40–42 在临时 HOME 中先创建 Qt 解析到的 Desktop 目录后，沿用初始注册的 3 个检查全部通过。#59 日文拖放在辅助目录首轮没有接受第一个 PLY 拖入。换到主构建目录的全新 XCB 会话后，同一二进制下 #59 通过，包括 3DGS 和 2DGS 的另存与重开。第一次失败的直接原因未确定。
- #60 日文工具提示在 150% 缩放下超过 [WindowUiSmokeTest.cpp 的宽度上限](../../native/src/WindowUiSmokeTest.cpp#L744)。原程序设置 GSW_LANGUAGE_SCREENSHOT_DIR 指向空目录，使用 `--smoke-test-window-appearance --language ja_JP`，同样以代码 2 退出。DPR 为 1，明暗主题截图的提示框宽度在 90%、100%、150% 时分别为 301、330、502 像素，对应上限 318、348、498 像素。150% 比上限宽 4 像素。只记录尺寸，未发布截图。
- #118 先显示单个网格，随后重新显示早先隐藏的网格。[原断言](../../native/src/ResourceBudgetSmokeTest.cpp#L1298)在 20 秒内要求两种颜色分别超过 500 像素，图形内存用量大于 0 且不超过 64 MiB，加载数与 RAM、图形内存预留均归零。首轮在这条组合条件处失败。直接运行原版 RC29 相同入口也在该条件处失败，退出码 2。缺少各项分解读数，不能单独判定是资源释放或显示的问题，后面的隐藏点云和纹理导出步骤未得到结论。

## 与产品的边界

- 唯一产品基线为 [RC29](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1b101c3050b0c41971c9e29f0f47b28a7b77e063)，树 `2587e7c8d05e644baf277043db436bd087e1ac3f`，native 子树 `5530119727f15617e2c27d85c6f54f83537e4dc4`。原工作树保持干净。原程序和四个原生测试目标在测试前后均按 SHA-256 核对。
- 本分支移植[已审查的 7 个测试文件](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6a15ab7aca11ae83ab4b9a59acf1ed1b2387ca79)。逐一比对文件内容。两处 CMake 入口仅在 Linux 的 BUILD_TESTING 配置下加载平台检查，另有检查模块、探针和说明。两个内置 smoke 驱动位于 native/src 下，属于测试入口。其他产品文件与父提交相同，未更改真实恢复、校验、导入、渲染或测量逻辑。
- 原程序 SHA-256 为 `d067c1a39b34dfe705c12a540f83a6d2cd53d5a1d6a72bce4e3c7472512b0304`。独立测试程序 SHA-256 为 `f2529891e2a903d2c3865135b35e0475a339d277a7b06386c1bd13eee50a8697`。移除构建目录、源码根和 Python 路径差异后，203 条编译规则和最终链接规则一致。只重编两个 smoke 单元并替换链接输入，输出到隔离目录。原生几何、比例约束报告、恢复存储和可移植工程四个测试也核对过各自规则后复用。其他所需目标在隔离目录限并行度 2 构建。
- 逐项对照原始注册。主工程 190 项的命令和既有超时保持不变，114 个软件 OpenGL 和 6 个控件测试将固定的 Windows 平台切换到 XCB，并要求对应探针。13 个既有 offscreen 测试和另外 57 个注册保留原配置。独立更新器原有 1 个控件测试做同样的平台处理。Windows 条件分支未运行。
- 运行环境为 Debian 13.6 x86-64，4 核配额、16 GiB 内存上限。使用 GCC 14.2、CMake 3.31.6、Ninja 1.12.1、Qt 6.8.2、E57Format 3.4.1、Xerces-C++ 3.2.4、Python 3.12.14、NumPy 2.3.5、Pillow 12.3.0、plyfile 1.1.5、laspy 2.6.1 和 lazrs 0.7.0。主项目 Release 使用 `-O0 -DNDEBUG`，更新器单独按默认 Release 配置。GSW_RELEASE_DATE 沿用已有构建参数，不表示发行日期。
- 图形测试使用独立 Xvfb 1920×1080、24 位，Qt XCB。探针实际创建桌面 OpenGL 4.5 Core，上下文显示 Mesa 25.0.7、llvmpipe、LLVM 19.1.7。每个 CTest 目录内按 -j1 串行。部分时段同时有低优先级测试目标编译，或另一个隔离的测试批次。两个主项目 CTest 目录的注册文件在归一化构建路径后逐字节一致，后者只重新配置，通过硬链接复用相同文件，使用独立的虚拟显示、临时会话和测试报告。测试使用临时合成数据，带训练、恢复、安装或更新字样的用例只覆盖契约、界面和隔离的辅助程序。没有运行真实训练、硬件 GPU、Windows、用户工程、安装发布或网络更新。这里的像素误差不能用于推断物理测量精度。

## 原版入口和测试修订对照

| 入口 | RC29 原程序 | 独立测试程序 |
| --- | --- | --- |
| 照片审查 | 首轮 120 秒总限，9 通过、2 失败、1 未完成。第二次 12 个阶段全部结束，10 通过、2 失败，进程退出码 2 | #64 通过，12 阶段均完成，76.29 秒 |
| 常驻文本 | 退出码 0，1 次锁清理警告 | #105 通过，0 次该警告 |
| 分页文本 | 退出码 0，1 次锁清理警告 | #106 通过，0 次该警告 |

两次原版照片对照都在 3dgs-whole 和 2dgs-whole 的严格模式菜单选择处失败。第二次独立调用仍与部分命令行负载重叠。此处只列 RC29 实测。原版失败不会计入测试驱动通过数。

照片修订让移动和点击事件经按钮、菜单各自的 Qt 窗口送达，且要求动作恰好触发一次。两个后端均记录 `popup=1 actions=1 checked=1`。照片显示、视角保持和图像配准要求保留。合成标记大小按深度修正，为远近对照提供匹配的图像尺度。原始视图、旋转、平移缩放三种状态共 6 对近远标记，最大实际偏差 2.24 像素。输入夹具和操作驱动均发生变化，不能据此判定原菜单实现有缺陷或产品功能已修复。

文本测试让临时工作区留到主窗口销毁后再清理。两种模式各导入 1,271 个点并检查取消后场景保留和工程重开。每种模式的 result.json、mapped.ply、两份重导入 PLY、CSV 和 XYZ 在原版与独立测试中逐字节相等。没有更改锁实现或删除其他进程的锁。JSON 包含 12 份文件的对照摘要，未上传工程和截图。

### Linux 内存探针与连接网格拒绝

#160 的两个断言均停在 `snapshot.systemMemoryKnown`，分别在无 OpenGL 上下文及已创建 llvmpipe 上下文的情况下发生。[SystemResourceProbe.cpp](../../native/src/SystemResourceProbe.cpp#L34) 只在 Q_OS_WIN 下执行 GlobalMemoryStatusEx。其他平台的这一分支没有填充内存观测值。记录到的硬件和进程配额不能代替应用内探针的结果。

[ResourceBudget.cpp](../../native/src/ResourceBudget.cpp#L92) 在系统内存未知时使用 512 MiB。手动 RAM 设置取有效预算与用户上限的较小值。未知显存则有单独的手动上限逻辑。#159 的预算账本测试通过，#160 检查的系统数据来源仍有缺口。

#45 使用 [1024 格网格](../../native/src/ResourceBudgetSmokeTest.cpp#L440)，每边 1,025 个顶点，共 1,050,625 个顶点、2,097,152 个三角形。[分页首次构建的预算估算](../../native/src/PlyPointCloudLoader.cpp#L2537)可以解释加载拒绝。按代码，MeshVertex 为 48 字节，五个采样池合计 140,247,040 字节，分桶为 83,886,080 字节，精确页暂存为 25,427,968 字节。下式在未命中缓存、无纹理且仅计最小记录暂存时给出申请下界。

```text
2 × 8 MiB + 1,050,625 × 36 + 262,144 × 24
+ 2 × (140,247,040 + 83,886,080 + 25,427,968) + 4,096
= 560,017,444 B > 536,870,912 B
```

这一下界比回退预算多 23,146,532 字节。它来自源码推算，未插桩测量分配或显存峰值。该线索只针对 #45，无法直接解释其他超时或分页状态。没有修改资源策略、阈值或探针实现。

## 怎样复验

建议使用新的空输出目录。下列 Bash 片段从本分支仓库根目录运行，要求已有[原生构建依赖](rc29-2026-12-27.zh-CN.md)、Xvfb、xauth、XCB、Mesa、Python 3.12、NumPy、Pillow、plyfile、laspy 和 lazrs。先设置 QT_PREFIX、E57_PREFIX、QT_TRANSLATIONS、GSW_LAS_QA_SITE，分别指向已有 Qt、E57、翻译和 LAS Python 模块目录。TEST_PYTHON 指向隔离 Python 环境的可执行文件。此环境的 bin/python.exe 是同一 Linux Python 的符号链接，子进程即使清空 PYTHONPATH 也能导入 plyfile。按依赖布局设置动态库和 Qt 插件搜索路径。

以下给出常规复建路径，本次实际复用了已建好的 RC29 目标。保持产品构建目录独立。以下片段按照矩阵列出本轮涉及的目标，已具备相应二进制时可只运行需要的批次。不要把测试程序部署给最终用户。

```bash
set -eu
Q=$(mktemp -d)
export OUT="$Q/main" UP="$Q/updater" GSW_BACKEND_ROOT="$PWD"
export MATRIX="$PWD/docs/validation/rc29-native-regression-2026-12-27.json"
export CCACHE_DISABLE=1 PYTHONDONTWRITEBYTECODE=1
export LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe LP_NUM_THREADS=2
export QT_QPA_PLATFORM=xcb QT_OPENGL=software QT_SCALE_FACTOR=1
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 GSW_USE_NON_NATIVE_DIALOGS=1
opt=(-GNinja -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
     -DGSW_TEST_LINUX_QPA_PLATFORM=xcb
     -DPython3_EXECUTABLE="$TEST_PYTHON"
     -DCMAKE_PREFIX_PATH="$QT_PREFIX;$E57_PREFIX")
cmake -S native -B "$OUT" "${opt[@]}" \
  -DCMAKE_CXX_FLAGS_RELEASE="-O0 -DNDEBUG" -DCMAKE_C_FLAGS_RELEASE="-O0 -DNDEBUG" \
  -DCMAKE_AUTOGEN_PARALLEL=1 -DGSW_RELEASE_DATE=2026-10-29 \
  -DGSW_ENABLE_RENDER_DIAGNOSTICS_CAPTURE_TEST=OFF \
  -DGSW_TEST_OPENGL_BACKEND=software \
  -DGSW_QTBASE_zh_CN="$QT_TRANSLATIONS/qtbase_zh_CN.qm" \
  -DGSW_QTBASE_ja="$QT_TRANSLATIONS/qtbase_ja.qm"
cmake -S native/updater-ui -B "$UP" "${opt[@]}" \
  -Dqtbase_zh_CN="$QT_TRANSLATIONS/qtbase_zh_CN.qm" \
  -Dqtbase_ja="$QT_TRANSLATIONS/qtbase_ja.qm"
ctest --test-dir "$OUT" -N --show-only=json-v1 > "$Q/registrations.json"
ctest --test-dir "$UP" -N --show-only=json-v1 > "$Q/updater.json"
"$TEST_PYTHON" -B - "$Q" "$MATRIX" <<'PY'
import json, pathlib, sys
q = pathlib.Path(sys.argv[1])
data = json.loads(pathlib.Path(sys.argv[2]).read_text())
for scope in ('main', 'updater'):
    rows = [t for t in data['tests'] if t['scope']==scope and t['attempts']]
    targets = {t.get(k) for t in rows for k in ('target','requires')} - {None}
    if scope == 'main':
        targets.add('gsw_process_output_fixture')
    (q/(scope+'.targets')).write_text(''.join(n+'\n' for n in sorted(targets)))
    for b in data['batches']:
        if b['scope'] == scope:
            names = [t['name'] for t in rows if any(a['batch']==b['batch'] for a in t['attempts'])]
            (q/(b['batch']+'.tests')).write_text(''.join(n+'\n' for n in names))
PY
mapfile -t main_targets < "$Q/main.targets"
cmake --build "$OUT" --parallel 2 --target "${main_targets[@]}"
mapfile -t updater_targets < "$Q/updater.targets"
cmake --build "$UP" --parallel 2 --target "${updater_targets[@]}"
export GSW_PROCESS_OUTPUT_FIXTURE="$OUT/gsw_process_output_fixture"
ln -s gsw_process_output_fixture "$OUT/gsw_process_output_fixture.exe"
```

每个批次使用全新的临时目录。以下分别示范照片与文本、跨格式、独立更新界面。其余批次的名称、注册编号、历次结果和时间见 JSON。复验失败时可用精确名称的正则表达式替换 `--tests-from-file`。CTest 自动加入所需平台探针。单项有 TIMEOUT 时保留原值，没有时使用 100 秒的默认保护。大批次还设置独立的总时限。

```bash
run_batch() (
  batch=$1
  output=$2
  limit=$3
  folder=$(mktemp -d "$Q/run.XXXXXX")
  export HOME="$folder/home" XDG_RUNTIME_DIR="$folder/runtime"
  export XDG_CONFIG_HOME="$folder/config" XDG_CACHE_HOME="$folder/cache"
  export XDG_DATA_HOME="$folder/data" TMPDIR="$folder/tmp"
  export GSW_UNTITLED_ROOT="$folder/sessions" GSW_TEST_ROOT="$folder/tests"
  export GSW_TEXT_POINT_EVIDENCE="$folder/text" GSW_LAS_QA_TMP="$TMPDIR"
  export GSW_UPDATE_TEST_ROOT="$TMPDIR" MESA_SHADER_CACHE_DIR="$XDG_CACHE_HOME/mesa"
  mkdir -m 700 "$HOME" "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" \
    "$XDG_DATA_HOME" "$TMPDIR" "$GSW_UNTITLED_ROOT" "$GSW_TEST_ROOT"
  if [ "$batch" = desktop-check ] || [ "$batch" = desktop ] || [ "$batch" = desktop-tail ]; then
    mkdir -m 700 "$HOME/Desktop"
  fi
  if [ "$batch" = exports ]; then
    export GSW_CAMERA_SCALE_EXPORT_PYTHON="$TEST_PYTHON"
    export GSW_CAMERA_SCALE_EXPORT_ROOT="$GSW_BACKEND_ROOT"
  fi
  timeout -k 6s "$limit" xvfb-run -a -s '-screen 0 1920x1080x24 -nolisten tcp' \
    ctest --test-dir "$output" --no-tests=error -V -j1 --timeout 100 \
      --tests-from-file "$Q/$batch.tests" --output-junit "$folder/results.xml"
)
run_batch photo "$OUT" 400s
run_batch formats "$OUT" 560s
run_batch updater-check "$UP" 155s
```

要对照原始照片驱动，请把 STOCK_APP 指向单独构建的 RC29 原程序，STOCK_ROOT 指向该提交的源码根目录。在空白临时工作区内使用相同的 XCB、软件 GL、显示尺寸和独立用户目录。原版 Linux 注册固定了 Windows 插件，因此直接进入同一内置 smoke 入口。

```bash
(
  W=$(mktemp -d "$Q/control.XXXXXX")
  cd "$W"
  export HOME="$W" XDG_RUNTIME_DIR="$W" XDG_CONFIG_HOME="$W/config"
  export XDG_CACHE_HOME="$W/cache" XDG_DATA_HOME="$W/data" TMPDIR="$W"
  export GSW_BACKEND_ROOT="$STOCK_ROOT" GSW_PREFLIGHT_TEST_PYTHON="$TEST_PYTHON"
  export GSW_RECONSTRUCTION_REVIEW_ROOT="$W/fixtures" GSW_SMOKE_OUTPUT_DIR="$W/photo"
  timeout -k 4s 120s xvfb-run -a -s '-screen 0 1920x1080x24 -nolisten tcp' \
    "$STOCK_APP" --smoke-test-reconstruction-review
)
```

文本对照改用 `--smoke-test-text-points --language en_US --theme dark`，每次将 GSW_FORCE_POINT_PAGING 设为 0 或 1，并单独设置 GSW_TEXT_POINT_EVIDENCE。禁用照片专用环境变量。只比较自己生成的临时文件。

## 复核失败的入口

在上述构建和独立用户环境下，可用 `ctest --test-dir "$OUT" -V -R '^名称$'` 选择矩阵中的一个完整测试名。图形测试仍需 Xvfb 或等价的独立 X11 显示。表中参数可直接传给原程序。每个入口单独使用空白的临时目录和原时限。

| 编号 | 入口 | 关键观察 |
| --- | --- | --- |
| #45 | `--smoke-test-resource-budget-mesh --language zh_CN` | 先加载参考面，再降低图形内存预算后加载连接网格 |
| #46 | `--smoke-test-resource-budget-shared --language zh_CN` | 串行和同批加载、稳定性与回收 |
| #49 | `--smoke-test-resource-budget-cache-first --language zh_CN` | 确认是否产生超过 64 MiB 的初始压力 |
| #59 | `--smoke-test-workspace-drop --language ja_JP` | 首个本地 PLY 的 drag-enter 和 drop |
| #60 | `--smoke-test-window-appearance --language ja_JP` | 用 GSW_LANGUAGE_SCREENSHOT_DIR 保存不同缩放比例下的提示框图像 |
| #76 | `--smoke-test-point-streaming --language zh_CN` | 观察 POINT_STREAMING_VISIBLE 和 POINT_STREAMING_STATE。30 秒分页稳定门槛，60 秒进程上限 |
| #79 | `--smoke-test-display-layout` | 100% 时对照任务面板最小高度与标题高度 |
| #118 | `--smoke-test-resource-budget-hidden` | 先让可见网格显示，再显示最初被隐藏的网格，观察两种颜色与资源预留 |
| #126 | `--smoke-test-mesh-rendering --theme light` | 必须保留 GSW_MESH_TEST_GRID_SIDE=1024、GSW_MESH_TEST_DEFAULT_POLICY=1、GSW_MESH_TEST_MAX_COMPLETE_MS=10000 |
| #160 | `ctest --test-dir "$OUT" -V -R '^system_resource_probe$'` | 无上下文和已有 llvmpipe 两种条件 |
| 更新器 #1 | `run_batch updater-check "$UP" 155s` | 仅启动隔离的界面与测试辅助程序 |

#76 的 110,592 个点来自 48 × 48 × 48 的合成立方体，共 512 个非空叶节点。[读取队列](../../native/src/NativeViewport.cpp#L6549)最多暂存 16 页，单页 RAM 预留量为顶点数据的三倍，每个 PointPreviewVertex 是 16 字节。按平均每叶 216 个点计算，16 × 216 × 16 × 3 恰为 165,888 字节。数值相符只能说明首轮观察与排队中的读取工作相容，不能证明泄漏或锁死。未修改分页算法、等待策略或页数。

### 独立更新器的合成辅助程序

独立注册 `update_ui_public_boundary` 的 QtTest 汇总为 3 通过、6 失败。3 个通过包括初始化、清理和后台检查。窗口能启动已有测试辅助程序，多次等待下载或重试按钮启用的断言失败。运行的是仓库的测试夹具，全程不访问远端更新服务。

进一步用同一份测试辅助程序做进程对照。标准输入立即关闭时，检查进程在观测到的 66 毫秒处已经退出。输入管道保持打开时，即使事件日志写入 exited，进程到 2,001 毫秒仍未退出。再次对照时，父进程在 29 毫秒内从标准输出收到 checking 和 available。到 6,030 毫秒，已经超过测试中默认 5 秒的等待，进程仍在运行。父进程关闭输入后，在 6,035 毫秒时观测到退出码 0。

[测试辅助程序](../../native/tests/NativeUpdateUiHelperFixture.cpp#L41)里有一个分离线程阻塞读取标准输入，主线程先写 exited，再请求结束事件循环。[界面](../../native/src/NativeUpdateUi.cpp#L199)会等待进程结束，并在进程仍存在时将按钮视为忙碌。以上对照定位到 Linux 夹具的输入和进程存活差异。它可以解释首个按钮等待失败，其他断言可能受前序操作未完成影响。未验证真实 Windows 更新程序。

复验进程差异时，使用上文构建出的 UP 目录和临时文件夹。只复制测试目标，不能替换为正式更新程序。

```python
import os, pathlib, shutil, subprocess, tempfile
with tempfile.TemporaryDirectory() as temp:
    for mode in ("eof", "open"):
        root = pathlib.Path(temp) / mode
        (root / "bin").mkdir(parents=True)
        target = root / "bin" / "Gaussian Scene Workbench Update Helper.exe"
        shutil.copy2(pathlib.Path(os.environ["UP"]) / "GSW Update UI Helper Fixture", target)
        with subprocess.Popen([target, "--check", "stable"], cwd=root,
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
            if mode == "eof":
                process.stdin.close()
            try:
                process.wait(timeout=6)
            except subprocess.TimeoutExpired:
                print(mode, "still running")
            finally:
                process.stdin.close()
                try:
                    process.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    process.terminate()
                    process.wait(timeout=2)
            print(mode, process.returncode, (root / "ui-fixture-events.jsonl").read_text())
```
