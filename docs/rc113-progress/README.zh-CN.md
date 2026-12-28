# RC113 · 两台 Windows 电脑的源码交接单

[固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/06e169745f6a8e7296033d8f8214648e221e2a78) · [实测报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/docs/validation/rc113-cumulative-verification-2026-12-28.zh-CN.md) · [结果与摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/docs/validation/rc113-cumulative-verification-2026-12-28.json) · [保留的 RC109 交接单](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d153dfa6ca5a8e9e10cab14b1ea33d8e51339cd5/docs/rc109-progress/README.zh-CN.md)

**当前源码候选，未发布、未安装。** 分支 `cloud/gsw-rc113-20261228`。以下两项检查都只读。A、B 分别指定可信的本地绝对路径，各自留存结果。标签由操作人指定，不能证明是两台电脑。

## 1　核对源码与依赖文件

使用支持 `--no-lazy-fetch` 的可信 Git、可信 Python 3.12 和完整、静止的普通 Git 工作副本。将[源码检查脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/scripts/check_windows_handoff.py)和[导入检查脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/scripts/check_isolated_python.py)保存在工作副本之外。用下表逐一核对未经换行转换的文件。

| PowerShell 变量 | SHA-256 |
|---|---|
| `$SourceCheck` | `fb1239e1d64739bab61550c9ce2e18e6c6867f31d2261c1a55eb81b8a7586d5c` |
| `$ImportCheck` | `a1c1a44b34c67878ba92e0cb64b81285e5a6f029e5ef2e944a509639e0c25a26` |

A 机使用 A，B 机改为 B。请直接用下方期望值，不从待查目录生成。依赖路径可按[参数说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/docs/validation/rc108-windows-handoff-2026-12-28.zh-CN.md)省略，缺项会保留。旧示例的目标版本仍是 RC105。

```powershell
$Slot = 'A'
Get-FileHash -Algorithm SHA256 -LiteralPath $SourceCheck,$ImportCheck
```

确认两项摘要匹配后运行。

```powershell
& $Python -I -B -S $SourceCheck --slot $Slot --repo $Repo --git $Git `
  --commit 06e169745f6a8e7296033d8f8214648e221e2a78 --tree 2420ec3dd14e7de8a7fac83d101ec3d69fd925b8 `
  --cmake $CMakeRoot --qt $QtPrefix --codec $CodecPrefix `
  --msvc $CompilerBin --vs-tools $VsTools --python $QaPrefix
$LASTEXITCODE
```

退出 2、无回执或核对不符时，暂停交接并保留现状。退出 3 时按 `missing_groups` 核实缺项。退出 0 仍需人工复核。这里只查看文件线索，不能证明依赖可加载。

## 2　用实际验收解释器复核导入

`$QaPython` 指向经核准的实际验收解释器，`$QaPrefix` 为对应环境前缀。使用虚拟环境时请选它自己的解释器。布局若与文件检查约定不同，保留第一步结果并单独核实。只在解释器、启动钩子和包均可信时运行。

```powershell
& $QaPython -I -B -S $ImportCheck
$LASTEXITCODE
```

保留两个 JSON 和退出码，按电脑分别记录。只有退出 0 且 `core_imports_ok` 为真才确认 NumPy、Pillow、plyfile 在隔离条件下能加载。缺件请核对对应环境，不要恢复外层搜索路径。另查 `additional_qa` 和[版本要求](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/scripts/requirements-native-checks.txt)。[预检说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/docs/validation/rc112-isolated-python-preflight-2026-12-28.zh-CN.md)列出不同子进程的环境差异。两步均不自动安装或更新。

## 本次证据

- Linux 合成仓库交接检查 9/9。两个仓库都能找到 7 份 Python 文件标记。基础解释器在隔离后缺 plyfile，原照片导入模块 1/2。已有虚拟环境通过 2/2。预检测试每组 5/5。两组皆缺 trimesh、moderngl、glcontext。
- [RC107 Linux ELF](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/docs/validation/rc107-cumulative-2026-12-28.zh-CN.md) 的原生树与本次相同，均为 `a9182867429d0c96402eb1be4a063a16bec19dd2`。本次复核哈希，未重建。[RC110](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/docs/validation/rc110-expanded-cpu-regression-2026-12-28.zh-CN.md) 定向 CTest 25/25，Qt 内跳过 7 行，批次计划 13/13、几何评价 39/39。[RC111](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/docs/validation/rc111-pure-cpu-regression-2026-12-28.zh-CN.md) CTest 4/5，首轮 251 项 Python 用例中 245 通过、1 项环境失败、5 跳过，单独复测模块 2/2。两轮仍有 [160 项未整组选测](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/docs/validation/rc111-pure-cpu-regression-2026-12-28-selection.json)。
- 训练、锁定批次和旧数据合同未变。RC88/89、PTX 提速实验、控制点重准备、Full Mip 重绑仍独立。历史 [RC94 离屏多模型 0/1](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/06e169745f6a8e7296033d8f8214648e221e2a78/docs/validation/rc98-rc94-ui-smoke-2026-12-28.zh-CN.md) 未触发导出。

**后续实机验收须另行授权。** 先备份旧程序、配置、工程、原件与锁定计划并确认能回滚。逐机记录隔离构建、测试和 EXE 摘要，用可丢弃工程检查三语、视口、多模型、Ctrl+E、系统粘贴、取消和重开。部署获准后从日常快捷方式核对实际进程与程序摘要。Windows、完整 GUI、硬件 GPU 和真实训练均待验证。
