# RC28 Windows 双机回执核对 · 尚未实测

这是[原 RC26 双机计划](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cdf3aefe0e500e174692b5c2eccfb52739633c70/docs/WINDOWS_ACCEPTANCE.zh-CN.md)之后的**增量**。请结合[RC28 逐项验收清单](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/440e158831d5a4f1097d4553dc02e3c7f5c572a2/docs/rc28-progress/README.zh-CN.md)使用。保留旧版记录和检查器。这里只核对操作者填写的声明，不启动工作台、不探测设备、不读取回执中指定的其他文件，不联网、不上传、不授权更新。它不能独立证明机器、GPU、日志或真实执行情况。

## 先试空模板

在解压根目录使用已有 Python 3.10 或更高版本，在 PowerShell 执行。空模板均应返回 `unknown` 和退出码 3。

```powershell
python -IBS scripts/check_rc28_receipt.py (Resolve-Path docs/windows-acceptance/rc28.product.template.json).Path
python -IBS scripts/check_rc28_receipt.py (Resolve-Path docs/windows-acceptance/rc28.test-only.template.json).Path --test-only
python -IBS scripts/test_rc28_receipt.py -v
```

| 角色 | 提交 | 源码树 |
| --- | --- | --- |
| 产品，默认 | `aba4ad1540495ed7a01639a99a4bb69d1b725729` | `f8c3c37128699f84707cd5cddea4a23d908e151e` |
| 测试程序，必须加 `--test-only` | `6a15ab7aca11ae83ab4b9a59acf1ed1b2387ca79` | `54daf25aa42428a2061b1b6161236bbd0a7bb6f3` |

## 填写与核对

1. 将对应模板复制到本地独立验收目录，例如 `receipt.json`。每个角色使用独立文件、程序和证据。只记录合成工程的实际运行。逐一核对构建记录中的 Git 提交、树和源码无修改后才填 `cleanWorktree: true`。两台机器使用同一角色的同一已核实程序。另行从可信构建记录取得该程序的 SHA-256，不能从待验回执抄作基准。
2. 每台填写不同随机匿名代号 `machineTag`（32 位小写十六进制，勿用设备序列号）、`platform` 为 `windows-x64`、`gpuKind` 为 `physical`、`software` 或 `unknown`，以及实际 `renderer`、`driver`。可独立保存每台的 GPU 观测和运行证据，分别填 `gpuEvidenceSha256` 和 `proofSha256`，程序摘要填 `executableSha256`。三类摘要均为 64 位小写十六进制。不要放入用户名、主机名、绝对路径或私人数据。保留本地原始证据供人工比对。
3. `execution` 填 `executed`、`planned`、`skipped`、`not_run` 或 `unknown`。各检查用 `passed`、`failed`、`not_run`、`skipped` 或 `unknown`。产品按清单实测未打包拒绝、未保存层和活动及修改状态保留、同名同长异内容拒绝、正常恢复重开、LAS 取消无残留及重试、导航命中与空白、默认无诊断、m/cm 差异记录、真实 Ctrl+E 导出。记录偏差不表示偏差已修复。每台 `photos` 按该程序完整照片日志的 12 阶段固定顺序填写，不删除中间项。测试程序只核对照片对照，不能替代产品或其他 Windows 检查。
4. 将下面的占位符换成该角色独立核实的摘要。测试版还要加 `--test-only`。仅接受显式本地普通文件的绝对路径。请不要在公开仓库提交填好的回执。

```powershell
python -IBS scripts/check_rc28_receipt.py (Resolve-Path receipt.json).Path --binary-sha256 EXPECTED_SHA256
```

退出码 0 表示所列声明齐备，产品为 `records_complete`，对照为 `test_only_records_complete`。1 表示有明确失败。2 表示格式、身份、摘要或声明矛盾。3 表示未知，包括缺机、缺项、跳过、未执行、缺可信程序摘要或未记录物理 GPU。输出按机位列缺项和失败，不回显设备字段。机器代号和摘要只做格式、重复及关联检查，不能防止虚假填写。所有结果始终保留 `windowsAcceptance=unverified`、`hardwareVerified=false` 和 `authorizesUpdate=false`。

已知 Linux 原版照片为 8/12，独立测试版 12/12，约 100 m 处导航轴向差 48.817698 mm 仍未修复。不得将这些数字填成 Windows 实测。本工具只用 Linux 合成回执验证。
