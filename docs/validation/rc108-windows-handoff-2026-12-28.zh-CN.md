# RC108 · 两台 Windows 电脑的更新前核对

**两台电脑均未实机验收。** 在 A、B 上分别运行[独立只读脚本](../../scripts/check_windows_handoff.py)。将脚本放在受信任的独立目录，避免在待核对的工作树里新增文件。以下示例核对 [RC105 固定产品源](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/5a6325b849806cd7471eeea685450371ac20208e)。RC108 是预检工具分支。换到其他目标版本时，须另取已经核准的完整提交及树，不能把待查 HEAD 直接填作期望值。

[原 RC62 回执检查器](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/aa02d9fb8d144020da1acb7a260d2c328d4ca815/docs/RC62_WINDOWS_RECEIPT.zh-CN.md)核对手填的旧版记录。这里直接检查本地 Git 状态与依赖线索。[正式构建脚本](../../scripts/build_native.ps1)会导入环境、生成文件并可能重建缓存，预检不调用它。

## 在 PowerShell 运行

仅使用可信的本地普通 Git 仓库、Python 和支持 `--no-lazy-fetch` 的 Git。示例变量由操作人指定，均为本地绝对路径。先确认没有进程正在更改仓库。命令只向终端打印一行 JSON。需要留存时分别保存在本地新文件中，保留旧回执。

```powershell
# $Python 为可信 Python 3.12，$Tool 为脚本，$Git 为可信 git.exe，$Repo 为待查根目录
& $Python -I -B -S $Tool --slot A --repo $Repo --git $Git `
  --commit 5a6325b849806cd7471eeea685450371ac20208e --tree 0cb51efd1be6cab92f74c2164e25005bd5e0c6d2 `
  --cmake $CMakeRoot --qt $QtPrefix --codec $CodecPrefix `
  --msvc $CompilerBin --vs-tools $VsTools --python $QaPrefix
$LASTEXITCODE
```

另一台改为 `--slot B`，逐台重新指定目录。依赖参数均可省略，缺项会保留。脚本不自动寻找用户目录、采集设备名、打印路径、登录或联系远端。A、B 是手工标签，不能证明是两台不同的电脑。

| 参数 | 传入内容 |
|---|---|
| `--cmake` | 含 bin 的 CMake 安装前缀或 bin 本身 |
| `--qt` | Qt 实际前缀。本地构建采用 QtRoot 下的 Library，查 Qt6 各组件、LinguistTools、qwindows、windeployqt、Ninja |
| `--codec` | 实际包含 include、lib 或 share 的目录，检查 ZLIB、zstd、E57Format 常见标记。可与 Qt 前缀相同 |
| `--msvc`、`--vs-tools` | x64 编译器目录及含 VsDevCmd.bat 的目录。只查文件，不执行 |
| `--python` | QA 解释器前缀，按[验收依赖](../../scripts/requirements-native-checks.txt)查常见文件。不会导入这些包或检查训练环境 |

本地布局依据 [CMake 要求](../../native/CMakeLists.txt)和构建脚本。另见 [Windows 构建配置](../../.github/workflows/native-windows.yml)，其中有 Qt 6.8.3、MSVC 2022 x64、Python 3.12、Visual Studio 生成器及 vcpkg 的 x64-windows-static-md。不同布局可能需要手工确认，例如该生成器无需采用本地脚本的 Ninja 位置。

## 结果与下一步

- **2**　`source_hold` 或无有效回执。源码不符、已暂存或未暂存更改、未跟踪文件、本地跟踪分歧、历史或检查不完整时，停止更新并保留原件。不要自动清理、签出或重绑旧计划。
- **3**　`dependency_hold`。按 `missing_groups` 手工核对。路径缺失、不可读或布局不同均不能确认可用。
- **0**　`manual_review_only`。只表示源码检查和文件清单完成。所有依赖的正面标记都只是 `file_only`。真实命令证据限于 Git 版本、提交、树、状态及当前 Python 运行信息。文件内容、版本、ABI、可链接性和安装状态待核对。任何退出码下 `automatic_update=false`。

`tracking` 只比较已有本地记录，`detached` 或 `no_upstream` 未证明远端同步。未读取凭据或运行远端命令。Git 禁用可选写锁、延迟拉取及系统和全局配置，结果可能与惯用行尾或忽略规则不同。仅适用于受信任、完整、标准布局的本地仓库。工作树链接、浅历史、隐藏索引项等保守暂停。Git 忽略项不在普通状态范围内。检查只反映执行期间的状态，不能替代备份。输出中的 `manual_checks` 是人工清单，脚本不会修改 PATH、安装、构建、训练或启动应用。

先备份程序、配置、工程及原件并确认能回滚。在可信开发者终端人工查看 `cmake --version`、`ctest --version`、`ninja --version`、`cl`，另行授权后隔离配置、构建及测试。实际部署获准后，逐台从日常快捷方式启动，分别核对启动器和实际进程路径及 EXE SHA-256，验证三维视口、多模型、Ctrl+E、系统粘贴和取消重开。硬件 GPU 与真实训练另验。

## 验证报告

Linux x86-64，Python 3.12.16，Git 2.56.1。运行 `python3 -I -B -S scripts/test_check_windows_handoff.py -v`，[合成测试](../../scripts/test_check_windows_handoff.py) **9/9**，失败、错误、跳过均为 0。覆盖中日文空格路径、缺件、假依赖、未跟踪及已暂存更改、同树不同提交、错误树、短 SHA、本地跟踪一致及领先、落后和分歧、分离 HEAD、错误根目录、锁文件和隐藏索引。每次调用前后对照全部合成文件的 SHA-256 和修改时间，包括 Git 索引。假依赖齐全仍只供人工复核。工具 SHA-256 为 `fb1239e1d64739bab61550c9ce2e18e6c6867f31d2261c1a55eb81b8a7586d5c`。

历史 Linux 证据分别为 [RC93](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1785c2781fe57a99bac70b6f74c210b18295b8e1/docs/validation/rc93-native-build-verification-2026-12-28.zh-CN.md) 的 13 项定向 CTest、[RC96](rc96-rc94-build-and-cli-2026-12-28.zh-CN.md) 的 20/20 选测和 [RC98](rc98-rc94-ui-smoke-2026-12-28.zh-CN.md) 的离屏启动 3/3、独立对话框 6/6、主程序多模型 0/1。沿用 [RC105 交接页](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9ccbed23b505561b92f0cc5f8852801f3ec69cd9/docs/rc105-progress/README.zh-CN.md)，本轮未复跑这些测试，未接触实际设备或资料。
