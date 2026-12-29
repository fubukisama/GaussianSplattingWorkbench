# RC161 · 三角面最近点与 ROI / 三角形上の最近点 / Nearest points on finite triangles

[RC159 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b3390f43407eec3fbd699d79e4299bc60e87e577) · [复核命令](../../scripts/audit_mesh_roi_support.py) · [回放与摘要核对](../../scripts/audit_geometry_roi_support.py) · [合成回归](../../scripts/test_audit_mesh_roi_support.py)

**面上的最近位置可以在区域外。** [RC157 斜面](rc157-geometry-roi-2026-12-29.md)有 5 个区域内探测点，其中 4 个命中阈值，3 个命中落在区域外。先看原 `report_status` 和方向，再看命中位置。本工具不会裁剪网格、改变原有评价或给出新的分数。

## 复核命令 / 使い方 / Usage

```sh
python3 -B scripts/audit_mesh_roi_support.py --label survey --evaluator-records records.json --records-sha256 SAVED_RECORDS_SHA256 --report report.json --distances distances.npz --candidate reconstruction.ply --reference reference.ply
```

- **中文** · 从仓库根目录使用受信任的原评价环境。选择评价时由[记录命令](../../scripts/run_geometry_with_record.py)生成的单标签声明。将 `survey` 换成原标签，将占位符换成独立留存的声明文件 SHA-256。明确给出报告、距离归档和原始两侧 PLY，顺序与原评价相同。只复核指向网格的方向。若两侧都是点云请用 [RC159 命令](rc159-roi-support-2026-12-29.md)。若无原始凭据，保留旧结果并另做有记录的新评价。
- **日本語** · リポジトリのルートで、信頼できる元の評価環境を使います。評価時に保存した単一ラベルの記録と別に保管した SHA-256、元のラベル、レポート、距離アーカイブ、候補と参照の PLY を順序どおり指定します。閉領域は照会点だけを選び、最近点はメッシュ全体から求めます。メッシュを探索する方向だけが対象です。両方とも点群なら RC159 を使います。原記録がない場合は旧結果を残して別に再評価してください。
- **English** · Run from the repository root in the trusted original evaluation environment. Supply a single-label record from the linked runner, its separately retained SHA-256, the original label and all four files explicitly in their original roles. Only directions searching a mesh are audited. A closed ROI selects queries. The opposite mesh stays whole. For two point clouds use RC159. If original evidence is missing, keep the archive and run a separate recorded evaluation.

| 输出 / 出力 / Output | 中文 | 日本語 | English |
|---|---|---|---|
| `inside_only` / `outside_only` | 最近位置明确在内 / 外 | 領域内 / 領域外 | Resolved inside / outside |
| `tied_or_ambiguous` | 多面等距或难分，或位置靠近边界 | 複数面で同距離・僅差、または境界付近 | Tied or close faces, or on/near the boundary |
| `unknown` | 无法核对距离或最近面 | 距離または最近面を確認できない | Unresolved distance or winning face |
| `point_target_not_audited` | 点目标仅保留原计数与命中 | 点群側は元の件数と判定のみ | Original counts and hits only for a point target |
| `query_count` / `within_threshold` | 全部查询数 / 原阈值内分类数 | 全照会数 / 元のしきい値内の内訳 | Full count / counts within the original threshold |

每一方向的 `by_archive_row`、`reason_by_archive_row`、`feature_by_archive_row` 与该方向查询顺序对应。面内、边和顶点分别记为 `face`、`edge`、`vertex`。无法唯一确定时特征可为空。两方向保留 `threshold_hit_by_archive_row`，只有参考到候选的命中用于原覆盖。未知和难分都保留在原分母中。

仅标准输出。退出 0 代表完成复核，2 代表拒绝或证据不足，130 代表取消。可向标准输入发送一行 `cancel`。标准输出不包含原始路径或顶点坐标。標準出力のみ。終了 0 は照合完了、2 は対象外または根拠不足、130 は中止です。既存の評価は変わりません。Stdout only. Exit 0 means the audit completed, 2 means refused or incomplete evidence, 130 means cancelled. No change to eligibility or scores.

## 核对与适用范围

1. 沿用 RC159 的单条记录、报告与输入摘要校验，核对[评价器](../../native/backend/geometry_evaluation.py)源码、环境、显式单位与变换、角色种子、闭合区域、双向统计和原参考命中。仅打开显式选择的文件。按报告中的距离方法重放默认或 BVH 搜索，在内存中重建原五数组 NPZ，必须与指定归档逐字节相同才分析位置。无需解包外部 NPZ。结束前复核摘要。请使用静止副本，文件未上锁。记录仅证明与留存声明一致，不能认证实际采集来源。
2. 每个查询遍历目标的全部有限三角面。将评价器变换后的 binary64 坐标按其实际值转为有理数。精确解两条边的 Gram 方程，重心坐标非负则采用垂足，否则逐一计算三条有限线段的最近点并包括端点。按精确距离平方取最小值。同时用原浮点内核检查全部面，包括 BVH 可能跳过的面。不同最近面、非有限结果或超出判读带的距离差保留未知。
3. 位置判读带取 `b = max(1e-140, 128 × ulp(S))`，S 为查询和目标面顶点的最大绝对坐标。独立解或原内核有另一面距最小值不超过 2b 时标为 `multiple_faces`，共边并列也不任选一面。到各盒面的最小有符号余量绝对值 ≤ b 时标为 `on_or_near_boundary`。若某轴明确越界，另一轴恰在边界上仍属区域外。判读带只用于保守分类，无法推断原文件量化前的几何或仪器误差。
4. 每份文件只支持直接 PLY。沿用 [RC159 限额](rc159-roi-support-2026-12-29.md)，网格需在标量 vertex 后有一个 face 元素和唯一的三角形索引列表。列表长度类型为 uchar 或 uint8，索引为 32 位整数，名称为 vertex_indices 或 vertex_index。每网格 ≤ 4,096 面，筛选前每侧实际样本 ≤ 65,536。双向合计 **Σ（保留查询数 × 对面网格面数）≤ 16,384**。超限拒绝，不抽稀。原入口拒绝退化面。工具再拒绝绝对坐标超过 10⁶⁰、最长边小于 10⁻⁵⁰ 或最短高与最长边之比 ≤ 2⁻³⁰ 的极端情况。

対象は小規模な直接指定の三角形 PLY です。各メッシュ 4,096 面まで、双方向で合計 16,384 組までです。上限を超える場合は間引かずに中止します。Small direct triangle PLY only, up to 4,096 faces per mesh and 16,384 retained query–triangle pairs in total across both directions. Over-budget inputs are refused without subsampling. The checks concern represented coordinates only.

## Linux CPU 验证

```sh
python3 -B scripts/test_audit_mesh_roi_support.py -v
python3 -B scripts/test_audit_geometry_roi_support.py -v
```

Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0、plyfile 1.0.3。首轮新测试 **20/20**，原点云测试 **17/17**，两组均退出 0。新测试包含 1 项独立解析位置核对、1 项正式 worker 退化拒绝和 18 项通过实际记录及复核命令的场景。点云命令仍拒绝网格。

- RC157 斜面以 mm 记录，经过 +90° Z 旋转和米制平移，探测点以 cm 记录，使用原显式变换。查询 (1, 0, 1.25) 的垂足为 (1.125, 0, 1.125)，距离平方为 1/32。查询 (1, 1, 1) 在无限平面上，最近有限边位置为 (26/33, 31/66, 26/33)，距离平方为 49/132。五行最近位置按顺序为外、外、外、内、内，原命中为真、真、真、真、假。交换角色后仍成立。反向点目标保留 0/8 或 1/15 的原阈值命中，未分类。
- 两种角色均核对默认和 BVH。另有 12 面 BVH 跨面等距、反序近等距、闭合边界与近边界、二进制 PLY 顶点和边、恰好等于阈值、双网格各 16 个命中及空 ROI。16,448 对的样例按预算拒绝。极薄三角面仅在本工具拒绝。
- 取消后可重试。缺少 ROI、纯点云、错误记录、评价器或原件摘要均拒绝。合成副本即使更新摘要，变换、区域、归档坐标、距离或命中位不符仍停止。命令前后核对文件清单和内容摘要。未运行实景、硬件精度、Windows、GUI、GPU 或训练验收。

| SHA-256 | 核验值 |
|---|---|
| 网格作候选，默认 NPZ 与 [RC157](rc157-geometry-roi-2026-12-29.json) 一致 | `9824c861acbe60e23337728c72e1b13b2f4560b24fac2c40a87378e3075f5cae` |
| 网格作参考，默认 NPZ 与 RC157 一致 | `b40f3cf1f985bb3f937bf2dce6cc9c60f73f5a724ce51a00607e1bd602e9bfb7` |
| 原评价器 | `5e14a36c7b9ab0d4a3144bf3aa92e5c604184be6086c1c1f6ff1bf8dc3d957bd` |
| 共用回放脚本，RC159 历史摘要仍对应原提交 | `52c5844ac6d063510c6968a67d0282b9c8afe70efce164923e04ec0c032d3e37` |
| 网格复核命令 | `dde53d900f00168c453e93e21c8ac9f42ea34117474dd7d2c66a3629ebc913f2` |
| 网格回归脚本 | `ac8740459b128600f8336702ff32cd1ef7bd57f545779ebf9bf092bde2697b8e` |
