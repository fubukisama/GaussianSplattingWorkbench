# RC62 Windows 双机回执 · 两台均未实机验收

**本分支只供核对记录。** 请从[冻结产品源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/682e83863c9ed8a8ce1d01298c4417940a4faa44)核对构建输入，不要把回执分支自身的 HEAD 当成产品版本。沿用[Windows 交接步骤](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/df2c103ed31e554a079e721778142bebe47527b0/docs/rc56-progress/rc61-windows-handoff.zh-CN.md)与[RC62 修订及控制点警告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/df2c103ed31e554a079e721778142bebe47527b0/docs/rc56-progress/README.zh-CN.md#rc62-windows-交接修订)。本页不授权安装、覆盖或切换版本。

| 产品源码与构建记录均需符合 | 固定值 |
|---|---|
| Commit | `682e83863c9ed8a8ce1d01298c4417940a4faa44` |
| Tree | `02cae5486e002bd246ff34acd2ecff1217a0d982` |

[旧版检查器](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c6a9a8793e412da0b01abb166c23485063155e5/scripts/check_rc28_receipt.py)只认 RC28 产品和测试版，未区分日常入口与实际主程序。本工具直接复用[原有只读 JSON 模块](../scripts/check_windows_acceptance.py)，保留旧版本固定值。只读明确给出的本地普通 JSON 文件，每份上限 256 KiB，拒绝重复键。不会打开记录中的路径、探测设备、启动程序或上传数据。

## 核验步骤

1. 在本地私有目录分别保存[空表](windows-acceptance/rc62.template.json)的两个副本。每台单独记录，`slot` 填 A 或 B，`machineTag` 填独立随机的 32 位小写十六进制代号。**填好的文件含本机路径，只留本地，不提交或公开。** 缺证据保留 null 或 `not_verified`。
2. 源码目录分别读取 `git rev-parse HEAD` 和 `git rev-parse "HEAD^{tree}"` 填入 sourceCommit 与 sourceTree。buildCommit 与 buildTree 要从实际构建日志独立读取。核对干净源码、完整构建、签名，填写平台 `windows-x64`、系统、编译器、Qt、实际配置（Release、RelWithDebInfo、Debug 或 MinSizeRel）和构建日志摘要。预览版号不能代替上述记录。
3. 切换前保留有效旧版、旧入口与原 EXE 摘要，单独备份配置、工程、原始图片、模型、标定、原始观测、报告、锁定计划和检查点。核验副本可恢复及可回退，保存各机的备份清单摘要。未获授权时停在准备阶段。不要用新版覆盖旧数据。
4. 先按部署计划分别记录 plannedShortcutTarget 和 plannedMainExe。获授权后，从日常入口正常启动，分别记录快捷方式实际目标 shortcutTarget 和主窗口进程 runningMainExe 的完整本地路径。按[只读 PID 核对步骤](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/df2c103ed31e554a079e721778142bebe47527b0/docs/rc56-progress/handoff.md)取得进程路径与文件摘要。可用正斜杠书写 Windows 盘符路径。启动器 `Gaussian Scene Workbench Launcher.exe` 与主程序 `Gaussian Scene Workbench.exe` 分开。直达主程序时两路径必须一致。每个常用入口分别留一份核验记录。
5. 每机记录最终包内主程序和实际进程 EXE 的 SHA-256。另从可信构建记录取得各自的独立预期摘要传给命令，不能照抄待验表。两机可使用同一构建，或有各自独立核实的构建。所有 SHA-256 使用 64 位小写十六进制。每台的备份清单、正常启动和 GPU 证据分别留存，三类凭证摘要不得复用。
6. 实际启动才将 execution 设为 `executed`。checks 各项按实填 `passed`、`failed`、`not_run`、`skipped` 或 `not_verified`。独立记录 Windows、Qt 界面、物理 GPU 与驱动、实际训练及数据保全。cameraLensRetry 用新建合成资料确认镜头声明冲突被拒、旧目标保留、正确针孔标定可重试。未测训练就留未测，不要为了填表启动训练。

## 离线命令

保留脚本相对位置，使用已有 Python 3.10+，在工具分支根目录执行。先试空表，预期退出 3。下例最后一行的变量为各机本地回执绝对路径及独立取得的主程序摘要，勿公开。单机可以只传对应一组，另一台仍列缺失。

```powershell
python -IBS scripts/check_rc62_receipt.py --a (Resolve-Path docs/windows-acceptance/rc62.template.json).Path
python -IBS scripts/test_rc62_receipt.py -v
python -IBS scripts/check_rc62_receipt.py --a "$ReceiptA" --sha-a "$ExpectedA" --b "$ReceiptB" --sha-b "$ExpectedB"
```

退出 0 表示两份声明齐全且相符，1 表示有明确失败，2 表示记录无效或相互矛盾，3 表示缺证据、跳过或尚未核验。工具只核对填报值与路径文字，不验证路径别名、证据真实性、操作权限或实际安装。所有结果均保留 `installation=not_verified`、`windowsAcceptance=not_verified`、`hardwareVerified=false`、`authorizesUpdate=false`。

**2026-12-28 验证范围**　Linux、Python 3.12.16 标准库，[11 个合成 CLI 测试](../scripts/test_rc62_receipt.py)全部通过，失败、错误、跳过均为 0。包含直达与启动器、错误摘要与版本、旧目标、缺机、未执行、证据复用、缺备份、数据保全失败及软件渲染器。每次核对输入字节未变。另试空表退出 3。未执行 Windows、GUI、硬件 GPU、真实训练、产品构建、安装或发布。

English · Offline declarations only. Keep completed forms private. Exit 0 confirms consistency only. Both PCs remain unverified.

日本語 · 申告内容の整合性のみを確認します。記入済みのファイルは公開しないでください。終了コード 0 でも両機の実際のインストールは未確認です。
