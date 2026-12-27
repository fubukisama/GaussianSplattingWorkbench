# Gaussian Splatting Workbench · RC56 进度

2026 年 12 月 27 日 · [RC56 累计源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc56-20261227) · [上期索引与历史限制](../rc55-progress/README.zh-CN.md) · [日本語の手順](README.ja.md)

**[RC56](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/33973a649fc09af959c3d87b0f1b551335f23db1)** 在 RC55 上加入几何报告的可选 CSV 输出和两组点云验证材料。源码提交为 `33973a649fc09af959c3d87b0f1b551335f23db1`。本进度分支仅供查阅，运行命令请使用上方 RC56 源码。

[Windows 交接增补（未执行）](handoff.md) · [RC56 CPU 回归 58/58](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/dc25efc966599ab75c93d0bdc4e23d65e489332f/docs/validation/rc56-cpu-regression-2026-12-27.zh-CN.md)

## 几何报告对照

[CSV 独立候选](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc55-comparison-csv-20261227) [`26f0da766`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/26f0da76613a4ca1f000ddcc8df8a7e6785b2cc0) 已合入。[使用说明与保存示例](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/GEOMETRY_COMPARISON.zh-CN.md)包含 `--csv` 和 `--evaluator-records` 用法。默认表格、JSON、指标算法和退出码不变。缺少关键记录或条件冲突时整组隐藏测量值，CSV 只留表头。

- **RC56 合并复测**使用 Linux CPU 合成数据，[比较器（含 CSV）](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/scripts/test_compare_geometry_reports.py) 14/14、[运行记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/scripts/test_run_geometry_with_record.py) 3/3 通过。
- **[30 列静态核对](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/scripts/compare_geometry_reports.py)** 覆盖单位、参考类型、两侧采样方法、声明状态、摘要和数值。仅显式标签为自由文本，统一加 `Label ` 前缀。CSV 不带报告路径。请用可公开的短标签，保留原报告和运行记录以复核条件。

## 已合入的点云证据

以下为原分支 Linux QtCore 实测，RC56 沿用原证据，未重新编译或运行这两组测试。

| 证据分支与提交 | 既有结果 |
|---|---|
| [中日文路径及空格](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc55-unicode-path-20261227) [`20d873d04`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/20d873d04bcf063e432cde4418c6b363c8de653f) | [14/14 通过](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/validation/rc55-unicode-path-2026-12-27.zh-CN.md)。XYZ 和 CSV 各 7 组，输入摘要正确，工作 PLY 字节一致。 |
| [工作 PLY 二次读取](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc55-text-roundtrip-20261227) [`5da7d86da`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5da7d86daa2309d8a00a645851c64605486a036a) | [5/5 份、15/15 点通过](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/validation/rc55-text-roundtrip-2026-12-27.zh-CN.md)。核对坐标、原始和显示 RGB、强度零值与缺测、明确与未知单位。未测试工程重开。 |

## 未采用的改动

[报告写出性能诊断](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc55-report-performance-20261227) [`1cdad9e8f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1cdad9e8f554f255e50ea0e71cd37bac1b1cd722) 保持独立。[默认配置的完整评价后端](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1cdad9e8f554f255e50ea0e71cd37bac1b1cd722/docs/validation/rc55-report-performance-2026-12-27.zh-CN.md)采用分批写出后，四轮有一轮耗时中位数增加 **5.42%**，其余三轮下降 1.42%–2.54%。收益不稳定，RC56 保留原写法，不能据此声称整体提速。

本页整理已有公开记录，未重复计算。RC56 未发布、未安装，未验证 Windows、Excel、GPU 或真实测量精度。

## 附录 · RC56 独立复核

- [合成报告与 CSV 回读](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/022ca35a14120e832205fbeca024f71c3b23de7a/docs/examples/geometry_comparison_csv.py)。在该示例分支根目录运行 `python3 -B docs/examples/geometry_comparison_csv.py`，结果保留在新目录。Linux CPU 实测三份运行记录匹配时回读 3 行 × 30 列，覆盖分别为 4/4、0/4、2/4。缺记录（退出码 3）和阈值不同（4）均只有表头。声明一致不认证实际精度。
- [文本点云导入计时](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/efed75f11776b7f147c499358014a6101b6fbe5c/docs/validation/rc56-text-import-performance-2026-12-27.zh-CN.md)。同进程连续导入 512 行 CSV 时有一轮中位耗时增加 7.39%，各组采样堆增量多约 256–280 KiB，未采用缓冲区改动。
- [高斯与 PLY 导出补测](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/05cd5b58321d5e99d43b48aed033b1194c859078/docs/validation/rc56-gaussian-cpu-final-2026-12-27.zh-CN.md)。RC56 Linux CPU 合成测试新增 46/46 通过（相机尺度 18、模型定尺度 10、Full Mip 15、记录坐标 3），与此前 58 项及 14 + 3 项无重复。未测 Windows 或 GPU 渲染。

## RC57 源码候选

[固定源码 `a18363cc`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a18363cca79b622acf60aa68de133b31bcb828b0) 已纳入 [PLY 定尺度的来源坐标系记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a18363cca79b622acf60aa68de133b31bcb828b0/docs/validation/rc56-obj-info-crs-2026-12-27.zh-CN.md) 和 [工程迁移后实验档案的相机清单路径修复](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a18363cca79b622acf60aa68de133b31bcb828b0/docs/validation/rc56-camera-history-2026-12-27.zh-CN.md)。仅做 Linux CPU 合成验证，Windows、GUI 和 GPU 待验，未发布或安装。

[旋转后共线网格误报覆盖的修复与验证](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/27b6dcff77cd7936237165427eb03ac9b6ffd884/docs/validation/rc57-evaluation-collinearity-2026-12-27.zh-CN.md) 在独立分支，待集成，未计入 RC57。

## RC58 与 RC59 源码候选

- [RC58 固定源码 `97366559`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/9736655993399207e55f4294e7f5fadb9e6e2c9b) 纳入第三项修复，[移动托管相机数据集后再次导入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9736655993399207e55f4294e7f5fadb9e6e2c9b/docs/validation/rc56-camera-reimport-2026-12-27.zh-CN.md)。RC58 的 4 项导入测试通过，RC59 沿用该结果。
- [RC59 固定源码 `0f8c5b80`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/0f8c5b807daed77aba7e344522823227e20bab07) 在 RC58 上合入第四项修复，[旋转后仍拒绝共线源面](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0f8c5b807daed77aba7e344522823227e20bab07/docs/validation/rc57-evaluation-collinearity-2026-12-27.zh-CN.md)。Linux CPU 几何模块实跑 35/35 通过。与 RC58 对照，12 组合法输入的 JSON、NPZ 逐字节一致。另有 4 组未缩放的极端坐标，两版都在变换后拒绝。未做完整构建、Windows、GUI 或 GPU 验收，未安装或发布。
