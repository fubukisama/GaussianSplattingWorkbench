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

## RC60 源码候选

[RC60 固定源码 `2d4717f4`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/2d4717f4a603bb2779839858973562312f6ed316) 在 RC59 上合入第五项修复，[初始化命令的输出路径冲突与重试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2d4717f4a603bb2779839858973562312f6ed316/docs/validation/rc58-output-recovery-2026-12-27.zh-CN.md)。当版本目录和报告指向同一个新路径时，`create-version` 会在写入前拒绝。只改报告路径即可重试。旧版本仍保留。

- 本次在 Linux CPU 上运行 [初始化模块](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2d4717f4a603bb2779839858973562312f6ed316/native/worker/test_initialization.py) 的 9 项定向测试，9/9 通过，包括正常创建和管道取消（退出码 130，无新版本或报告）。
- 另用 3DGS、2DGS 合成请求各调用 6 次 CLI。父目录缺失、报告已存在、目标目录非空、输出同名及重复使用已创建的版本目录共 10 次均按预期拒绝。改正报告路径后 2/2 成功，报告与重读版本的身份一致。源文件、请求、已有报告和目录内容未变。
- RC59 几何 35/35 和此前结果沿用，本次未重跑。仅检查 Linux 普通路径、中文及日文名称和空格。未验证其他系统的大小写规则、路径别名或任意磁盘故障下两个输出的原子性。沿用原交接说明，完整构建、Windows、GUI、GPU 及真实训练待验，未安装或发布。

## RC61 源码候选

[固定源码 `01c99a646861bb0da2f11acefc7a77347c847558`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/01c99a646861bb0da2f11acefc7a77347c847558) · [Windows 交接清单（待验）](rc61-windows-handoff.zh-CN.md)

RC61 直接指向第六项修复的已测提交。以下为各阶段的 Linux CPU 合成验证，沿用各自的记录，未重复运行或合计。

| 六项累计修复与验证报告 | 已有证据 |
| --- | --- |
| [定尺度保留 PLY 的输入坐标参考系记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/01c99a646861bb0da2f11acefc7a77347c847558/docs/validation/rc56-obj-info-crs-2026-12-27.zh-CN.md) | 独立回归 5/5 项 |
| [工程迁移后更新实验档案的相机清单路径](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/01c99a646861bb0da2f11acefc7a77347c847558/docs/validation/rc56-camera-history-2026-12-27.zh-CN.md) | Qt 存储层 5/5 组 |
| [托管相机数据集移动后可重新导入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/01c99a646861bb0da2f11acefc7a77347c847558/docs/validation/rc56-camera-reimport-2026-12-27.zh-CN.md) | RC58 导入 4/4 项 |
| [旋转前检查源网格的共线三角形](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/01c99a646861bb0da2f11acefc7a77347c847558/docs/validation/rc57-evaluation-collinearity-2026-12-27.zh-CN.md) | RC59 几何 35/35 项 |
| [初始化报告与版本目录重名时允许更正后重试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/01c99a646861bb0da2f11acefc7a77347c847558/docs/validation/rc58-output-recovery-2026-12-27.zh-CN.md) | RC60 初始化 9/9 项 |
| [网格裁剪未留下完整面时停止写出](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/01c99a646861bb0da2f11acefc7a77347c847558/docs/validation/rc60-mesh-crop-2026-12-27.zh-CN.md) | 当前源码导出 11/11 项 |

### RC61 裁剪补测

在相同提交上用 [记录坐标导出 CLI](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/01c99a646861bb0da2f11acefc7a77347c847558/native/backend/camera_scale_export.py) 和[合成样本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/01c99a646861bb0da2f11acefc7a77347c847558/native/backend/tests/test_recorded_ply_export.py)补测 16 次，9 次成功，7 次按预期拒绝且未写出文件。每次均核对输入文件摘要。只选米制输出，以下次数单独统计。

- **普通点云**。ASCII、小端和大端二进制各用 `point_cloud` 与 `auto` 删除点 1。6/6 保留点 0 和 2，米制 XYZ、法线、标签和置信度均与预期一致。
- **输入本来就没有面**。给三点样本声明 `element face 0`，同样三种编码。显式 `mesh` 3/3 拒绝，`auto` 3/3 识别为点云。
- **网格在裁剪后失去全部面**。五顶点三多边形样本删除共享顶点 0。ASCII 和大端二进制分别用 `mesh`、`auto`，4/4 拒绝。小端二进制和仍保留完整面的属性、重试与重导出沿用第六项报告。

Windows、桌面 GUI、硬件 GPU 及真实训练未验收。未发布或安装。

## RC62 推荐源码候选

[固定源码 `682e83863c9ed8a8ce1d01298c4417940a4faa44`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/682e83863c9ed8a8ce1d01298c4417940a4faa44) · `cloud/gsw-rc62-20261227` · [本轮 Windows 交接修订](#rc62-windows-交接修订)

推荐用于下一轮构建验收。RC62 直接指向经过验证的相机导入修复，继承 RC61。累计七项如下。

1. [定尺度保留 PLY 来源坐标系](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/682e83863c9ed8a8ce1d01298c4417940a4faa44/docs/validation/rc56-obj-info-crs-2026-12-27.zh-CN.md)
2. [迁移工程时更新相机清单路径](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/682e83863c9ed8a8ce1d01298c4417940a4faa44/docs/validation/rc56-camera-history-2026-12-27.zh-CN.md)
3. [托管相机数据集再次导入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/682e83863c9ed8a8ce1d01298c4417940a4faa44/docs/validation/rc56-camera-reimport-2026-12-27.zh-CN.md)
4. [拒绝旋转前已共线的网格面](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/682e83863c9ed8a8ce1d01298c4417940a4faa44/docs/validation/rc57-evaluation-collinearity-2026-12-27.zh-CN.md)
5. [初始化输出冲突后可重试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/682e83863c9ed8a8ce1d01298c4417940a4faa44/docs/validation/rc58-output-recovery-2026-12-27.zh-CN.md)
6. [网格裁剪无完整面时停止](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/682e83863c9ed8a8ce1d01298c4417940a4faa44/docs/validation/rc60-mesh-crop-2026-12-27.zh-CN.md)
7. [导入米制相机 JSON 时核对镜头声明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/682e83863c9ed8a8ce1d01298c4417940a4faa44/docs/validation/rc61-camera-lens-2026-12-27.zh-CN.md)

**本轮 Linux CPU 合成回归**。运行 `python3 -B -m unittest -v native.worker.test_camera_import`，19/19 通过，包含托管相机数据集再次导入、旧目标保护和镜头声明。新增方法的 10 个子例已包含在内。其余专项沿用前文各版本记录。第七项检查位于固定相机导入事务，底层直接读取和旧数据集不会自动修正。

**锁定批次**。用 RC61 新建一份合成计划（3DGS、2DGS 各两个种子），用 RC62 的 `load_training_batch_plan` 重开。18/18 个来源指纹、4/4 个运行标识、计划摘要和合成相机训练身份一致。状态保持 `ready`，尝试次数为零。未加载实际检查点，未运行或恢复训练，不能据此保证所有历史批次兼容。

### 控制点漏检风险仍在

`scale_only` 中带冒号的控制点编号可能拼出相同的点对标签，漏计超差。合成例中 16 毫米超出 10 毫米容差却被旧版判为通过。用[独立修复](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/32fdbf69784db70d4f8eaf27e0469b4828684f18/docs/validation/rc61-control-pairs-2026-12-27.zh-CN.md)的源码重开上述 RC61 计划，实际返回 `batch_source_fingerprint_changed`。求解器来源发生变化，该修复暂不合入 RC62。重开对照前后 10 个合成文件的摘要均未变。

请保留有效旧版本、原始观测、配套软件、报告、批计划与检查点。按[只读复核说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c4fe6952834b952e4080f68e8512d46c85e98b6/docs/validation/rc61-control-review-2026-12-27.zh-CN.md)在其独立版本使用[复核脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c4fe6952834b952e4080f68e8512d46c85e98b6/scripts/review_scale_control_pairs.py)，逐份核对原始编号和点对。只有旧记录时可定位重名，严格复算另需当时的原始锁定相机数据集。不要绕过来源检查或覆盖旧版。本轮未查看真实项目数据。

### RC62 Windows 交接修订

沿用[原有交接清单](rc61-windows-handoff.zh-CN.md)中的备份、签名、回退及正常快捷方式核验步骤。本轮分支与 `git rev-parse HEAD` 的预期值以本节 RC62 固定源码为准。另用合成资料核验米制相机 JSON 的明确镜头冲突能否停止导入、保留旧目标，换用配套针孔标定后能否重试。未经授权不得安装或切换版本。需核对构建产物和正常入口实际启动的主程序路径、SHA-256。完整构建、Windows、GUI、硬件 GPU 和实际训练均未验收，未发布或安装。

### RC62 冻结源码补测

[六个 CPU 模块的实际回归与复跑记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/290c0e3e567f2bf016233bc5ede7957742829709/docs/validation/rc62-final-cpu-receipt-2026-12-27.zh-CN.md)对应 RC62 `682e8386`。共 135 个方法，最终通过 133 个，Windows 专属 2 个跳过。首轮有一个方法因隔离目录缺少来源文件而报错，补齐原文件后单项通过。此前相机导入 19/19 和锁定计划核验另计。Windows 实机、GUI、硬件 GPU 及完整构建仍待验收。

**独立只读工具**　旧模型如使用过米制相机 JSON，请按[原始清单复核卡](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/47d3b68ea265bf1319ec882e040dcf2a36d21b04/docs/validation/rc61-camera-lens-review-2026-12-27.zh-CN.md)核对保留的原始导出。该工具未合入 RC62，不能从旧版规范清单反推照片是否已去畸变。上文的控制点重名警告仍有效，独立求解器修复继续保留在单独分支。未检查真实用户数据，未安装或发布。

[RC62 原生工程保存与迁移补验 20/20](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3744ce488edb31764bc0ca6d8afda552c9191f05/docs/validation/rc62-final-native-receipt-2026-12-27.zh-CN.md)　Linux 无窗口历史选测 18 行，另有保存取消和过期修订冲突 2 行。两组失败均保留原件且原包可重开，Windows 实机仍待验收。

[RC62 新评价、运行记录与 CSV 回读](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/f00f5c3f69d0341e01c621baf289c34452305cc1/docs/validation/rc62-final-compare-receipt-2026-12-27.zh-CN.md)　Linux CPU 合成三组覆盖为 4/4、0/4、2/4。缺记录或阈值冲突仅输出表头，比较器 14/14、运行记录 3/3 另计。未做 Windows 或 Excel 实测。

[RC62 Windows 双机离线回执、空表及核验步骤](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/aa02d9fb8d144020da1acb7a260d2c328d4ca815/docs/RC62_WINDOWS_RECEIPT.zh-CN.md)　两台电脑均未实机验收。Linux 合成 CLI 11/11 通过，空表退出 3。仅核对所填声明，不能证明安装完成，也不授权更新。
