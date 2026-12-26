# RC28 独立测试组合 · 2026-12-26

**本轮组合测试在云端 Linux 通过选定的 5 项测试及 2 项前置检查。** 原始 RC28 上轮的照片审查仍为 8/12。组合候选的照片审查为 12/12。这里只提供测试候选，未改动交互产品逻辑或发布版本。

## 来源与范围

单一基线为 [RC28 aba4ad15](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729)，目录树 `f8c3c37128699f84707cd5cddea4a23d908e151e`。三个输入没有交叠的文件。前两项原以 RC26 为基线，相关文件在 RC28 上与各自的原始输入逐字节一致。

| 输入 | 组合方式 |
| --- | --- |
| [Linux CTest 注册 2bd42730](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2bd42730e45be20c08350cc6629c25930b2eea87) | 保留五份文件原样，含两处仅在 Linux 且 BUILD_TESTING 开启时加载的 CMake 注册和 [Qt 探针](../../native/tests/LinuxQtTestPlatform.md)。 |
| [照片测试 98760b70](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98760b703c7c58805d5b7328331f48f34a392405) | 保留原测试文件和[当时的测试说明](reconstruction-review-2026-12-26.md)。通过 Qt 窗口输入选择菜单，要求目标动作恰好触发一次。合成标记的投影尺寸有调整，保留宽度大于 4 像素和对齐误差不超过 8 像素的断言。 |
| [文本测试目录对照 eb83efd3](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/eb83efd3bf37beae351f5496167ec4af6a06ed65/docs/validation/rc28-text-lock/fixture-only.patch) | 只应用原测试补丁，使用主窗口销毁后才清理的隔离目录。没有修改工作区、锁、并发保存和错误处理。 |

除上述八个路径和本记录外，Git 文件对象与 RC28 一致。native/src 下只有两个内置 SmokeTest 文件变化。它们会链接到测试用的桌面程序，因此两个可执行文件的摘要不同。原始 RC28 源码目录和原程序均单独保留。需要退出测试组合时，直接使用上述基线。

## 注册检查

使用 CMake / CTest 3.31.6、Qt 6.8.2、Linux xcb、software，关闭渲染诊断捕获。对同一配置目录先后生成原版和组合版注册清单，逐条核对 CTest JSON 属性和生成文件中的 add_test 命令。

- 主项目原 190 项全部保留。114 项软件 OpenGL 测试和 6 项控件测试将 Windows 插件设置替换为 xcb 环境并绑定前置检查。13 项显式 offscreen、57 项未指定平台的测试属性保持一致。增加两个前置检查，共 192 项。
- 单独的更新器界面项目从 1 项变为 2 项，新增控件前置检查。只核对注册，未运行更新器。
- 保留原命令、超时和其他无关设置。Windows 注册的原有代码保持不变。两项内置测试修订跨平台生效，未在 Windows 实际编译或运行。

## 实际执行

复用 RC28 的 GCC 14.2、Ninja、Release、`-O0 -DNDEBUG` 对象。核对目录与 Python 路径归一化后的 203 条编译命令及链接规则。单独构建探针和控件测试。用与当前两份测试源码逐字节匹配的既有测试对象，替换原链接命令里的两个测试对象，生成独立程序。未全量重编。两个目录的程序 SHA-256 分别为

- 原始 RC28，`451986540e95c352c5cbe14cab99eb6c5dbb217a746e744e6d0543e21f4dac8a`
- 组合测试，`32021d75542d56d61466512d430a1a422c736cabce3d4867aff01b73078c8758`

无 DISPLAY 的预期失败对照中，控件和软件 GL 探针均失败，ui_overlay_raster 与 native_quality_comparison_ui 均为 **Not Run**，CTest 返回 8。

在 Xvfb 1920×1080、XCB、Mesa 25.0.7 llvmpipe 上，软件 GL 探针实际创建 OpenGL 4.5 Core 上下文。以下测试由 CTest 自动带入两项前置检查，串行执行共 50.38 秒，退出码 0。

| 选定测试 | 实际结果 |
| --- | --- |
| native_reconstruction_review | 40.04 秒，12 个阶段通过。3DGS、2DGS 严格模式菜单均记录 popup=1、actions=1、checked=1。 |
| native_quality_comparison_ui | 1.74 秒，通过。 |
| native_text_points_resident | 3.99 秒，通过，无锁清理警告。 |
| native_text_points_paged | 4.16 秒，通过，无锁清理警告。 |
| ui_overlay_raster | 0.04 秒，QtTest 报告 8 项通过，含初始化与清理。 |

两种文本模式均检查了取消、错误行 32 和工程重开。分别与原版对应模式比较，结果 JSON 和映射 PLY 逐字节一致，退出后未发现残留锁。合成照片的 12 个阶段名称与上轮一致。[上轮原版记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2f50a919f90c437021a94e64fd96d4ab4a892e6a/docs/validation/rc28-regression/results.json) 中 3dgs-whole、2dgs-whole、3dgs-depth、2dgs-depth 失败，进程返回 2。本轮未重新运行原版，也不能用修改测试后的数字推断产品照片精度提升。

## 复验

从已具备项目开发依赖的独立 Linux 测试工作区运行。使用与基线分开的构建目录。下例假设源码根目录为当前目录，OUT 为新建的外部工作目录。沿用[已核验的依赖配置](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a/docs/validation/rc26-linux-build/README.md)。本次使用临时 python.exe 符号链接指向已有 Linux Python 3.12，以满足后端定位时的文件名检查。该别名未改动系统 Python 或产品源码。

```bash
set -eu
mkdir -p "$OUT/bin" "$OUT/sessions" "$OUT/fixtures"
ln -s "$(command -v python3)" "$OUT/bin/python.exe"
export GSW_BACKEND_ROOT="$PWD" GSW_USE_NON_NATIVE_DIALOGS=1
export GSW_UNTITLED_ROOT="$OUT/sessions" GSW_TEST_ROOT="$OUT/fixtures"
export GSW_TEXT_POINT_EVIDENCE="$OUT/text" LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe
cmake -S native -B "$OUT/build" -GNinja -DBUILD_TESTING=ON \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O0 -DNDEBUG" \
  -DCMAKE_C_FLAGS_RELEASE="-O0 -DNDEBUG" -DPython3_EXECUTABLE="$OUT/bin/python.exe" \
  -DGSW_TEST_LINUX_QPA_PLATFORM=xcb -DGSW_TEST_OPENGL_BACKEND=software \
  -DGSW_ENABLE_RENDER_DIAGNOSTICS_CAPTURE_TEST=OFF
cmake --build "$OUT/build" --parallel 2 --target gsw_linux_qt_probe gsw_ui_overlay_raster_tests GaussianSceneWorkbench
ctest --test-dir "$OUT/build" -N --show-only=json-v1 >"$OUT/registration.json"
xvfb-run -a -s '-screen 0 1920x1080x24 -nolisten tcp' \
  ctest --test-dir "$OUT/build" --no-tests=error -V -j1 \
  -R '^(ui_overlay_raster|native_quality_comparison_ui|native_text_points_resident|native_text_points_paged|native_reconstruction_review)$'
```

上面的标准构建命令在空目录会编译完整应用。本轮采用前述对象复用方式。负向对照单独运行以下命令，确认两个依赖测试为未运行，保留非零状态。

```bash
env -u DISPLAY ctest --test-dir "$OUT/build" --no-tests=error -V \
  -R '^(ui_overlay_raster|native_quality_comparison_ui)$'
```

未运行完整 192 项、默认 desktop 后端、Windows、硬件 GPU、真实用户项目、更新器或安装器。未触发 CI、训练、发布或安装。
