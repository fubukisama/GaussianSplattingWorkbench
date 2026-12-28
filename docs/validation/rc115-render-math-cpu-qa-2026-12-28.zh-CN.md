# RC115 · 针孔相机与导航数学的 CPU 验收

**本轮新选 5 个已有 CTest，首轮 5/5 通过，失败 0，跳过 0。** 基于 [RC114 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/4f905dd2ae20c97d60aa5d783761aa993bfb580e)。没有改动产品、测试或容差。

[编译前冻结的清单与余项](rc115-render-math-cpu-qa-2026-12-28-selection.json) · [逐项结果、退出及 SHA-256](rc115-render-math-cpu-qa-2026-12-28.json) · [上一轮](rc114-native-cpu-qa-2026-12-28.zh-CN.md)

## 针孔相机数值

[独立 C++ 用例](../../native/tests/RasterizerPinholeOracle.cpp)在 CPU 上调用[共享数学头文件](../../gaussian-splatting/submodules/diff-gaussian-rasterization/cuda_rasterizer/pinhole_bounds.h)。非中心主点案例为 640 × 360，焦距 600、450 像素，主点 (100, 70)，取 x/z = 0.8，z = 1。在该案例中，横向坐标为 600 × 0.8 + 100 − 0.5，协方差分量为 600² × (0.01 + 0.8²)，梯度为 2 × 600² × 0.8。

| 量 | 手算值 | CPU 打印值 | 绝对偏差 | 原容差 |
|---|---:|---:|---:|---:|
| 横向像素 | 579.5 | 579.500000000 | 0 | 0.00001 |
| 协方差分量 | 234000 | 234000.006866455 | 0.006866455 | 0.02 |
| 梯度 | 576000 | 576000.008583069 | 0.008583069 | 0.02 |

同一程序还通过了居中主点的旧边界对照、绕 Y 轴旋转 90° 并平移后的边界，以及边界上和边界外的梯度检查。该程序退出 0，仅计 1 个 CTest。没有编译或运行 CUDA 内核。

## 其余四个无窗口入口

| 正式测试 | 核对内容 | 通过行数，扣除初始化与清理 |
|---|---|---:|
| [viewport_camera](../../native/tests/ViewportCameraTests.cpp) | 相机过极点连续性、模型包围框、参考轴裁剪、正交投影、网格与场景单位 | 30 |
| [blender_view_navigation](../../native/tests/BlenderViewNavigationTests.cpp) | 以光标为锚点的缩放、平移、斜视与限幅。含 3 种画幅 × 2 种投影 × 3 个滚转角 × 2 个朝向的 36 行对照 | 42 |
| [transform_overlay_key](../../native/tests/TransformOverlayKeyTests.cpp) | 几何、深度及交互状态变化能否区分，超限拒绝及可见范围裁剪 | 3 |
| [navigation_gizmo](../../native/tests/NavigationGizmoTests.cpp) | 投影轴长度、轴向选择、等距顺序和命中区域 | 14 |

QtTest 合计 97 行通过，含初始化和清理 8 行，实际检查 89 行。每个程序均退出 0。四项采用 `QTEST_GUILESS_MAIN`，使用 Qt 的数学类型，未开启窗口或创建图形上下文。

## 选测与复跑

对照 [RC114 余项](rc114-native-cpu-qa-2026-12-28-selection.json)和可查的既有直接测试记录。Python 包装用例会再次编译同一针孔程序，未重复。球谐和 LichtFeld 两项源码均建立 OpenGL 上下文，本轮排除。此前 RC110、111、114 分别选过 25、5、4 项。加上本轮，190 个注册项中仍有 **151 项未整组选测**。先前的失败和跳过保持原记录。

Linux x86-64，Qt 6.8.2，GCC 14.2.0，CMake 与 CTest 3.31.6，Ninja 1.12.1。核对 1,047 个原生文件、41 项依赖摘要和 5 条正式命令。原生树为 `a9182867429d0c96402eb1be4a063a16bec19dd2`。隔离目录的源码子集缺少针孔共享头文件，从已有本地副本补齐，先核对其 Git 对象 `791672cd3842ad0e7963831b497081b6137b87b5` 与 RC114 一致。编译前的清单 SHA-256 为 `cfee5db70b7d32433e9cc7d4f672e82ceabaf3312c81b8649cbd1e766f6d8d87`。

仅增量编译 5 个目标，退出 0，30.401 秒。串行 CTest 退出 0，0.14 秒，无重试。复核主程序 ELF、测试二进制、源码、清单和依赖摘要。未重链或启动主程序。以下命令使用已经配置好测试的匹配 Linux 构建目录和完整固定源码。

```bash
set -eu
q=$(mktemp -d)
mkdir "$q/home" "$q/tmp"
export HOME="$q/home" TMPDIR="$q/tmp" TMP="$q/tmp" TEMP="$q/tmp"
export XDG_CONFIG_HOME="$HOME/config" XDG_CACHE_HOME="$HOME/cache"
export XDG_DATA_HOME="$HOME/data" XDG_STATE_HOME="$HOME/state"
unset DISPLAY WAYLAND_DISPLAY
printf '%s\n' rasterizer_pinhole_bounds viewport_camera blender_view_navigation transform_overlay_key navigation_gizmo > "$q/names.txt"
cmake --build build --parallel 2 --target gsw_rasterizer_pinhole_oracle gsw_viewport_camera_tests gsw_blender_view_navigation_tests gsw_transform_overlay_key_tests gsw_navigation_gizmo_tests
ctest --test-dir build --tests-from-file "$q/names.txt" --show-only=json-v1
ctest --test-dir build --tests-from-file "$q/names.txt" --output-on-failure --no-tests=error --timeout 120 -V -j 1 --output-junit "$q/selected.xml"
```

仅覆盖合成数值。未验证真实视图、着色器、Windows、硬件 GPU、训练、实景标定、物理测量精度、安装或发布。
