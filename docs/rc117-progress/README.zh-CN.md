# RC117 · 两台 Windows 电脑的源码交接与验收记录

**建议以本页固定的 RC117 为下一次实机验收基线。** RC113 之后只增加验证材料，软件行为和原生源码未变。尚未发布、安装或在 Windows 上验收。

[固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/3c22499babd10c51853d40f00e11687f2e135590) · [审核报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc117-file-history-cpu-qa-2026-12-28.zh-CN.md) · [42 项首轮结果与 148 项余项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc117-file-history-cpu-qa-2026-12-28.json) · [旧交接页](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cb61e92bb933dfd9e61dc3100c58e8f8d8b1efc3/docs/rc113-progress/README.zh-CN.md)

| 核对对象 | 固定值 |
|---|---|
| RC117 commit | `3c22499babd10c51853d40f00e11687f2e135590` |
| RC117 tree | `821c2e9410037d1e1d1ef83b6f6580bfd33a8fc5` |
| RC107 与本次相同的 [native 树](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/3c22499babd10c51853d40f00e11687f2e135590/native) | `a9182867429d0c96402eb1be4a063a16bec19dd2` |
| [RC107 Linux ELF](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc107-cumulative-2026-12-28.zh-CN.md) SHA-256 | `ce6cfc56c5837018e53050c4f9841b836c800544c028cc3de9ecd5184a6d45c7` |

Linux ELF 已再次核对。Windows 的 EXE 要在各自构建后单独记录摘要。

## 测过什么

五轮冻结清单合计 **42 个不同的 CTest 注册项，首轮 41 通过、1 环境失败、0 整组跳过**。共注册 190 项，仍有 148 项未整组选测。下表按原测试版本记账，复测和内部子用例不额外累计。

| 记录 | 首轮 | 关键证据 |
|---|---:|---|
| [RC110](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc110-expanded-cpu-regression-2026-12-28.zh-CN.md) | 25/25 | 导入、工程、交换等。QtTest 内部跳过 7 行，另有批次计划 13/13 和几何 39/39 |
| [RC111](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc111-pure-cpu-regression-2026-12-28.zh-CN.md) | 4/5 | 照片导入失败，CTest 退出 8。Python 合计 251 项，245 通过、1 失败、5 跳过 |
| [RC114](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc114-native-cpu-qa-2026-12-28.zh-CN.md) | 4/4 | 工程恢复、外链备份、成果变更识别、训练请求重开及身份隔离 |
| [RC115](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc115-render-math-cpu-qa-2026-12-28.zh-CN.md) | 5/5 | 针孔偏心主点投影 579.5 像素，协方差与梯度满足原容差。相机和导航另有 89 行检查 |
| [RC116](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc116-task-cpu-qa-2026-12-28.zh-CN.md) | 3/3 | 48 行检查覆盖本地子进程回执和超时、暂停与恢复标记、预览状态解析。仅用模拟任务 |
| [RC117](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc117-file-history-cpu-qa-2026-12-28.zh-CN.md) | 未运行 | 5 个文件历史入口均需主窗口和可见对话框。没有符合条件的新增纯 CPU 测试 |

**环境失败仍保留。** 原解释器依赖外层 `PYTHONPATH` 才能找到 plyfile，照片导入子进程会清空该变量。已有虚拟环境直接复测单模块 2/2，未重跑整个 CTest。[RC113 的对照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc113-cumulative-verification-2026-12-28.zh-CN.md)也记录了基础环境 1/2、虚拟环境 2/2，后者使用 plyfile 1.0.3。两组都缺 trimesh、moderngl、glcontext。仅凭文件存在不能判定依赖可用。

## 逐机只读核对

实际电脑操作须另行授权。A、B 分别用自己的可信绝对路径并单独保存记录。标签由操作人填写，不证明机器身份。下面两步不自动安装或修改工程。

### 1　核对源码与依赖文件

使用支持 `--no-lazy-fetch` 的可信 Git、可信 Python 3.12 和完整、静止的普通 Git 工作副本。将[源码检查脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/scripts/check_windows_handoff.py)和[导入检查脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/scripts/check_isolated_python.py)保存在工作副本之外。用下表逐一核对未经换行转换的文件。

| PowerShell 变量 | SHA-256 |
|---|---|
| `$SourceCheck` | `fb1239e1d64739bab61550c9ce2e18e6c6867f31d2261c1a55eb81b8a7586d5c` |
| `$ImportCheck` | `a1c1a44b34c67878ba92e0cb64b81285e5a6f029e5ef2e944a509639e0c25a26` |

A 机使用 A，B 机改为 B。请直接用下方期望值，不从待查目录生成。依赖路径可按[参数说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc108-windows-handoff-2026-12-28.zh-CN.md)省略，缺项会保留。旧示例的目标版本仍是 RC105。

```powershell
$Slot = 'A'
Get-FileHash -Algorithm SHA256 -LiteralPath $SourceCheck,$ImportCheck
```

确认两项摘要匹配后运行。

```powershell
& $Python -I -B -S $SourceCheck --slot $Slot --repo $Repo --git $Git `
  --commit 3c22499babd10c51853d40f00e11687f2e135590 --tree 821c2e9410037d1e1d1ef83b6f6580bfd33a8fc5 `
  --cmake $CMakeRoot --qt $QtPrefix --codec $CodecPrefix `
  --msvc $CompilerBin --vs-tools $VsTools --python $QaPrefix
$LASTEXITCODE
```

退出 2、无回执或核对不符时，暂停交接并保留现状。退出 3 时按 `missing_groups` 核实缺项。退出 0 仍需人工复核。这里只查看文件线索，不能证明依赖可加载。

### 2　用实际验收解释器复核导入

`$QaPython` 指向经核准的实际验收解释器，`$QaPrefix` 为对应环境前缀。使用虚拟环境时请选它自己的解释器。布局若与文件检查约定不同，保留第一步结果并单独核实。只在解释器、启动钩子和包均可信时运行。

```powershell
& $QaPython -I -B -S $ImportCheck
$LASTEXITCODE
```

保留两个 JSON 和退出码，按电脑分别记录。只有退出 0 且 `core_imports_ok` 为真才确认 NumPy、Pillow、plyfile 在隔离条件下能加载。缺件请核对对应环境，不要恢复外层搜索路径。另查 `additional_qa` 和[版本要求](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/scripts/requirements-native-checks.txt)。[预检说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc112-isolated-python-preflight-2026-12-28.zh-CN.md)列出不同子进程的环境差异。两步均不自动安装或更新。

## 后续实机验收

- 先确认旧程序、配置、工程、原件和锁定计划的备份可回滚。逐机记录源码、两份预检结果、编译器和 Qt 版本、隔离构建退出码及 EXE 摘要。
- 用可丢弃工程检查三语、视口、文件历史列、重启后保留、排序、格式过滤、取消和不同 Unicode 文件名。保留多模型导出、真实 Ctrl+E、系统粘贴与重开结果。历史 [RC94 离屏多模型测试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc98-rc94-ui-smoke-2026-12-28.zh-CN.md) 0/1，退出 2，未触发导出。离屏启动 3/3 与独立控件 6/6 不覆盖这些操作。
- 部署获准后再从原快捷方式核对实际程序和摘要。Windows、完整 GUI、硬件 GPU、真实训练与实景测量均未在本轮验收。RC88/89、PTX 性能实验、控制点重准备和 Full Mip 重绑仍独立，已有训练与锁定记录保持原状。
