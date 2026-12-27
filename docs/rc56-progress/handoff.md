# RC56 Windows 交接增补 · 全部待验收

[进度索引](README.zh-CN.md) · [RC48 通用清单](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4094972cc2bca4e114068e635dc03cd867cf5ba8/docs/validation/rc48-windows-handoff-2026-12-27.zh-CN.md)（沿用工具链、构建、签名与回退检查，构建输入改用下列 RC56 提交）

**更新完成需同时核实源码、完整构建产物、日常快捷方式实际启动的程序。** RC56 的 Windows 完整构建、安装、快捷方式启动、GUI、Excel、硬件 GPU 与真实训练均未执行，未发布。本页不授权安装、覆盖或切换版本。

[Linux CPU 合成回归](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/dc25efc966599ab75c93d0bdc4e23d65e489332f/docs/validation/rc56-cpu-regression-2026-12-27.zh-CN.md) 58/58（几何 34、相机身份 12、相机输入选测 6、PLY 导出选测 6）。此前比较器 14/14、运行记录 3/3 另计。以下各项须在获授权后独立记录。

## 先核对来源和实际入口

- [ ] 在 [`cloud/gsw-rc56-20261227`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc56-20261227) 的干净源码中用 `git rev-parse HEAD` 核对 [`33973a649fc09af959c3d87b0f1b551335f23db1`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/33973a649fc09af959c3d87b0f1b551335f23db1)。进度分支和回归报告只供查阅。[清单](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/native/build_manifest.json)仍为 `0.3.9-native-preview`，[旧下载](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/README.zh-CN.md)标注 `f4b5886`，均不能证明已更新。
- [ ] 只用新目录和合成工程。变更前独立备份配置、工程及配套文件、原图与模型、标定、报告和检查点，核查可恢复性。保留旧程序、入口目标及摘要，确认可回退。未获授权不得安装或覆盖任何已有文件。
- [ ] 保存该提交的完整构建及测试记录、最终交付包内主 EXE 的 SHA-256。经授权部署后关闭旧实例，用平常的桌面、开始菜单或固定入口启动。从任务管理器取得**主窗口进程** PID，逐入口在 PowerShell 执行只读核对。

```powershell
$app = Get-Process -Id (Read-Host '主窗口进程 PID') -ErrorAction Stop
$app | Select-Object Id, ProcessName, Path
if ($app.Path) { Get-FileHash -Algorithm SHA256 -LiteralPath $app.Path }
```

确认实际路径属于本次交付目录，且 `Gaussian Scene Workbench.exe` 摘要与包内主程序一致。启动器摘要单独记录。路径不可读、仍指旧版或摘要不符时暂停交接，按已批准方案回退并复核原入口。路径只留在本地。

## 新增实机检查

| 待验项 | 操作与通过依据 |
|---|---|
| [中日文及空格路径](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/validation/rc55-unicode-path-2026-12-27.zh-CN.md) | 从上述程序导入标准 XYZ 与重排列 CSV，文件名、输入目录和工作目录分别含中日文及空格。对照纯英文路径，核对列映射、点数、颜色、工作 PLY 可读性及输入 SHA-256 不变。 |
| [工作 PLY 复读](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/validation/rc55-text-roundtrip-2026-12-27.zh-CN.md) | 在新工程读取工作 PLY 副本，核对坐标、RGB、明确单位与未知单位。用原始属性复核强度 0、缺测、12.5 的有效标志为 1、0、1。六列 XYZ 不应补强度。另记工程保存重开结果。 |
| [源码 CLI 与 Excel](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/GEOMETRY_COMPARISON.zh-CN.md) | 用两份合成报告运行下方命令。按指南将成功输出另存为新文件，Excel 用 UTF-8、逗号分隔导入，标签和摘要按文本读取。核对 30 列、2 行数据、双向 RMSE、`unit`、`coverage_missing` 和 `coverage_denominator`。缺项退出 3、阈值不同退出 4，均只留表头。 |
| [固定相机摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/native/src/CameraDatasetInfo.cpp) | 分别导入EXIF 方向值为 6 的合成照片和 16 位 PNG/TIFF 合成样本。中、英、日界面均应保留原警告码并解释方向或位深风险，核对原图及内参未改，不启动训练。 |

```powershell
python -B scripts/compare_geometry_reports.py --csv --report "方法 甲, 北" A/report.json --report "手法 乙" B/report.json
```

逐项记录预期、实际、退出码、通过／失败／跳过／未测及证据代号。缺少实机证据时保留未测状态。
