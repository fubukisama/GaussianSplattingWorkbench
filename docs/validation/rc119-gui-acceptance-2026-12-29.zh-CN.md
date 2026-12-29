# RC119 · 文件历史与多模型导出验收

**Linux 主程序离屏调用 11 次，8 次通过、3 次失败，未跳过、未超时。** 文件历史 8/8。多模型导出 0/3，三种语言均在模型就绪检查退出 2，尚未触发导出动作。X11 桌面和 Windows 正式 CTest 均未执行，保留 [RC117 既有计数](rc117-file-history-cpu-qa-2026-12-28.zh-CN.md)、[RC118 单项复测](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/482ad5a594bd1abf90ded72695f3658fecfaae5e/docs/validation/rc118-registered-python-recheck-2026-12-28.zh-CN.md)及 [RC94 离屏失败](rc98-rc94-ui-smoke-2026-12-28.zh-CN.md)。

[逐项参数、退出码、日志行计数及 SHA-256](rc119-gui-acceptance-2026-12-29.json) · [精确名称清单](rc119-gui-acceptance-2026-12-29-tests.txt) · [本次离屏采集脚本](rc119-gui-acceptance-2026-12-29.py)

## 执行环境

[冻结 RC117](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/3c22499babd10c51853d40f00e11687f2e135590) 原生树 `a9182867429d0c96402eb1be4a063a16bec19dd2`。执行前后逐项核对全部 1,047 个原生文件。使用[已链接的 RC107 程序](rc107-cumulative-2026-12-28.zh-CN.md)的独立副本，Linux x86-64，Qt 6.8.2，原件及副本执行前后 SHA-256 均为 `ce6cfc56c5837018e53050c4f9841b836c800544c028cc3de9ecd5184a6d45c7`。未重编、未改应用、断言或注册。

环境未提供 X11 或 Wayland 会话。核对 RC98 留存的 Debian Xvfb、Mesa 工具包和解包文件。仅试一次带认证、关闭 TCP 的 Xvfb，屏幕 1600×1024×24，96 DPI。local 和 unix 监听都失败，报 `Cannot establish any listening sockets`，封装命令退出 1。未取得显示或渲染器，未改系统设置。

CTest 3.31.6 在注册副本上仅用 `--show-only=json-v1` 列出 190 项，再用清单核对 11 项名称、顺序、命令和属性。[历史 8 项](../../native/CMakeLists.txt#L1144-L1181)和[导出 3 项](../../native/CMakeLists.txt#L1533-L1539)均指定 `QT_QPA_PLATFORM=windows`。本次直接逐条调用 Linux 程序，沿用各项原始参数、顺序、超时和 `QT_OPENGL=desktop`。独立临时工作区、模拟用户目录和 Qt 插件目录，使用 `offscreen` 与软件图形设置。所有进程都报告 OpenGL 上下文创建失败，离屏插件还报告部分窗口操作不受支持。

## 原注册名与实际主程序结果

| 序号 | 名称 | 退出码 | 秒 |
|---:|---|---:|---:|
| 35 | `native_file_dialog_history` | 0 | 1.521 |
| 36 | `native_file_dialog_history_persistence` | 0 | 1.779 |
| 37 | `native_file_dialog_history_ranking` | 0 | 1.320 |
| 38 | `native_file_dialog_history_filter` | 0 | 2.332 |
| 39 | `native_file_dialog_history_guard` | 0 | 2.851 |
| 40 | `native_file_dialog_history_ui_zh_CN` | 0 | 7.424 |
| 41 | `native_file_dialog_history_ui_en_US` | 0 | 7.526 |
| 42 | `native_file_dialog_history_ui_ja_JP` | 0 | 7.259 |
| 94 | `native_multi_model_export_zh_CN` | 2 | 13.144 |
| 95 | `native_multi_model_export_en_US` | 2 | 13.014 |
| 96 | `native_multi_model_export_ja_JP` | 2 | 13.278 |

- **文件历史**　实际 Qt 文件窗口通过打开、点击导航、[新进程读取](../../native/src/FileDialogHistorySmokeTest.cpp#L179-L299)、频次及最近使用排序、PLY 与 GLB 过滤和取消。已显示的临时文件在点击前消失，原目录和文件名得到保留。[两个不同的 Unicode 文件名与 128 项容量检查](../../native/src/FileDialogHistoryGuardSmokeTest.cpp#L174-L251)通过。
- **三语界面**　每种启动语言都在同一测试内切换中英日和 100% / 150% 两档，检查历史分组、桌面导航、选择、清除确认与原件保留。[程序中的检查](../../native/src/FileDialogHistorySmokeTest.cpp#L554-L793)使用真实 Qt 控件和程序发送的事件。窗口管理器、系统原生选择器、物理鼠标与屏幕显示仍待核对。
- **导出失败边界**　日志均有 `BATCH_EXPORT FAIL: complete owned source loaded`。测试[等待最多 12 秒](../../native/src/MultiModelExportSmokeTest.cpp#L42-L46)检查[活动对象、可导出状态与场景路径](../../native/src/MultiModelExportSmokeTest.cpp#L122-L131)，未到[动作触发](../../native/src/MultiModelExportSmokeTest.cpp#L198)。日志没有分别输出三个条件，无法仅凭同时出现的上下文错误确定根因。未验证批量产物、快捷键或剪贴板。无充分证据修改产品。

## 复核方式

Linux 采集器接受六个位置参数，依次为原构建的 CTest JSON 清单、可信程序文件、Qt 库目录、Qt 插件根目录、已建的空目录和独立核准的程序 SHA-256。用 `python3 -I -B -S` 运行。采集器退出 0 仅说明收集完成，结果看各次 `result.json` 的 `exit` 和 `timeout`。公开 JSON 附原始合并日志的字节数、摘要和所有不同日志行的计数，替换了临时路径与随机目录名。

**待有真实 Windows 桌面和已授权的隔离构建后**，在 PowerShell 指定构建目录、实际配置和清单的绝对路径。以下命令要求 CTest 3.29 以上。先逐名核对，防止忽略不匹配的名称，再串行执行。另验 GPU、实际快捷方式和真实训练。本次未部署或发布。

```powershell
$flags = @('--test-dir', $Build, '-C', $Config, '--tests-from-file', $List, '-j', '1')
$expected = Get-Content -LiteralPath $List
$registry = ctest @flags --show-only=json-v1 | ConvertFrom-Json
if ($LASTEXITCODE -ne 0 -or $expected.Count -ne 11 -or $registry.tests.Count -ne 11) { throw 'Check selection' }
if (Compare-Object $expected $registry.tests.name -CaseSensitive) { throw 'Check names' }
ctest @flags --no-tests=error --output-on-failure -V
$LASTEXITCODE
```
