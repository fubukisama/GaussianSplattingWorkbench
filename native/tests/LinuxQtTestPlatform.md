# Linux 上的 Qt / CTest 平台检查

适用范围为开启 `BUILD_TESTING` 的 Linux 原生测试构建。Windows 注册、原有离屏测试、测试命令、超时和产品启动逻辑保持不变。独立的 `native/updater-ui` 测试项目使用相同规则。

## 运行

在已具备项目依赖的 Linux 桌面上，从仓库根目录运行。以下示例需要可访问的 X11 显示、Qt xcb 插件，以及支持桌面 OpenGL 3.3 的环境。

```bash
cmake -S native -B build-linux -DBUILD_TESTING=ON -DGSW_TEST_LINUX_QPA_PLATFORM=xcb -DGSW_TEST_OPENGL_BACKEND=software
cmake --build build-linux --target gsw_linux_qt_probe gsw_ui_overlay_raster_tests GaussianSceneWorkbench
ctest --test-dir build-linux -N --show-only=json-v1
ctest --test-dir build-linux --no-tests=error -V -R '^(ui_overlay_raster|native_quality_comparison_ui|native_quality_measurement_ui)$'
```

只构建指定目标时请同时构建 `gsw_linux_qt_probe`。完整测试构建会自动包含它。若将构建目录放到仓库外，可将 `GSW_BACKEND_ROOT` 指向完整源码根目录。

- `GSW_TEST_LINUX_QPA_PLATFORM` 默认为 `xcb`。选择其他已安装的 Linux QPA 插件时，显式传入一个插件名并重新配置。CTest 将该平台传给探针和对应测试。保留运行环境的 Qt 插件查找路径。原先明确使用 `offscreen` 的测试不受影响。
- 对带 `QT_OPENGL` 的测试，先在同一平台创建 Qt 上下文并验证桌面 OpenGL 版本、当前表面和渲染器。原来的 desktop 与 software 设置分别保留。software 额外请求 `LIBGL_ALWAYS_SOFTWARE=1`。请以日志中的 GL_VERSION 和 GL_RENDERER 判读实际环境。未指定 GL 的控件测试只检查平台和屏幕。
- 从 CTest 直接选业务测试时会自动加入相应的 fixture。缺少显示、插件、可用上下文或探针时，前置检查失败，关联测试为 **Not Run**，CTest 返回非零。不要用 `-FA` 或 `-FS` 排除该检查。跳过、未运行和前置检查通过均不代表业务测试通过。前置检查也不能代替真实窗口、渲染内容或物理 GPU 验收。

## 候选版核对范围

基于 RC26 `a31f9bbc`，CMake / CTest 3.31.6、Qt 6.8.2。原版在外部已设 xcb 时仍将两个选中的测试设成 windows，均报找不到 Windows 平台插件。Linux 软件 GL 且开启渲染诊断注册时，逐项对照 191 个原测试，121 项改用目标平台，13 项保留离屏，57 项不指定平台。新加两项前置检查。默认桌面 GL、诊断关闭时有 190 个原测试和三类前置检查。单独的更新器测试只核对 CMake 与 CTest 注册。

| 条件 | 前置检查 | 业务测试 |
|---|---|---|
| xcb，无 DISPLAY | 平台和软件 GL 均失败 | 3 项 Not Run |
| 显式 offscreen，关闭 GLX 且无 DISPLAY | 控件可用，软件 GL 失败 | 控件绘制通过，质量对照 Not Run |
| 另行提供的虚拟 QPA、Mesa llvmpipe 4.5 | 两项通过 | 控件绘制、质量对照、图像实测均通过 |

最后一行使用既有 RC26 应用二进制副本和已有虚拟屏幕插件，单独构建探针与小型控件测试。Xvfb 在该云端环境无法建立显示套接字，未取得 XCB 正向运行结果。Windows 仅静态检查 Linux 条件及既有注册，无 Windows、硬件 GPU、全量测试或应用干净重编结论。未修改照片测试或其验收标准。
