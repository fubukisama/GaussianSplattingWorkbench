# RC159 · 点云最近点是否在 ROI 外？ / 最近点と ROI 境界 / Nearest points across an ROI boundary

[RC157 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/caabc4cb65d041c78c9b0e1fdfe7b65fff307fe1) · [边界示例](rc157-geometry-roi-2026-12-29.md) · [只读工具](../../scripts/audit_geometry_roi_support.py) · [回归测试](../../scripts/test_audit_geometry_roi_support.py)

**先查原报告状态，再解释最近点。** 闭合区域只筛选查询点，搜索仍使用完整目标点云。在下面的窄区域示例中，候选查询数为零，两个参考点都命中区域外的候选点。报告保留 `no_reconstruction_samples_in_roi`。即使复核成功，也不能把这组 2/2 作为区域内重建完整的证据。

## 只读用法 / 読み取り専用 / Read only

从仓库根目录，使用受信任的原评价器环境。下例中 `survey` 是原标签。把大写占位符换成**评价时独立留存**的单条声明文件 SHA-256（64 个小写十六进制字符）。路径都由用户明确给出。不要从待核对文件重新制作历史凭据。

```sh
python3 -B scripts/audit_geometry_roi_support.py --label survey --evaluator-records records.json --records-sha256 SAVED_RECORDS_SHA256 --report report.json --distances distances.npz --candidate reconstruction.ply --reference reference.ply
```

- **简体中文** · 使用 [run_geometry_with_record.py](../../scripts/run_geometry_with_record.py) 当时输出的单标签 JSON，原报告、归档和两份直接输入的点云 PLY。原始文件可整体迁移。若只有报告、没有独立记录，请保留旧件并另做有记录的新评价。输出只到标准输出。退出 0 表示复核完成，2 表示无法核对，130 表示取消。不要据此给工程排名或放行。网格、解析面及清单不适用。
- **日本語** · 元の評価時に保存した単一ラベルの記録と別に保管した SHA-256 を使い、ラベル、レポート、距離アーカイブ、候補と参照の点群 PLY を明示します。記録がなければ原本を保ち、別の評価として記録を取り直してください。閉領域で選ぶのは照会点だけです。領域外の点にも一致します。原レポートの状態と両方向の件数を先に確認してください。メッシュ、解析面、マニフェストは対象外です。標準出力のみで、終了 0 は照合完了、2 は不明、130 は中止です。既存の評価判定は変わりません。
- **English** · Supply the original single-label record from the linked runner, its independently retained SHA-256, its label and all four files explicitly. If evidence is missing, preserve the archive and record a separate new evaluation. The closed ROI selects queries only. Search uses the full opposite point cloud. Check the original status and both counts first. Direct point-cloud PLY only. Meshes, analytic surfaces and manifests are refused. Output goes to stdout. Exit 0 means the audit ran, 2 means evidence is unavailable or incompatible, 130 means cancelled. No eligibility or ranking follows from this audit.

## 读数 / 結果 / Reading the output

| JSON | 简体中文 | 日本語 | English |
|---|---|---|---|
| `report_status` | 原评价状态 | 元の評価状態 | Original evaluation status |
| `query_count` | 本方向原查询总数，保留未知 | 不明を含む元の照会点数 | Original directional count including unknowns |
| `inside_only` | 最近点仅在区域内，含边界 | 境界を含む領域内のみ | Inside only, boundary included |
| `outside_only` | 最近点仅在区域外 | 領域外のみ | Outside only |
| `tied_or_ambiguous` | 两侧等距或数值难分 | 両側で同距離または判別困難 | Both sides tied or too close to resolve |
| `unknown` | 缺测或无有限最近距离 | 欠測または有限距離なし | No finite support distance |
| `support` | 全部查询的分类计数 | 全件の内訳 | Counts across all queries |
| `within_threshold` | 同方向有限距离 ≤ 原阈值的分类计数 | 元のしきい値以下の有限距離の内訳 | Subset counts at or below the original threshold |
| `by_archive_row` | 与本方向归档行同序 | 方向別の保存順 | Per direction in archive order |

只有 `reference_to_candidate` 的命中标记用于原覆盖。反向的阈值内计数只供排查。Queries are tracked by archive row, including duplicates. No persistent target ID is inferred. 元の被覆率に使うのは参照から候補への方向だけです。保存された行順を保ち、重複点も数えます。

## 核对范围

1. 以独立记录的摘要核对单标签声明，用其报告摘要绑定归档和双侧输入摘要，同时检查评价器源码与当时记录的运行环境。声明来自用户，无法证明数据采集或参考独立性。仅使用命令行显式路径，忽略原报告里的文件位置。结束前再次核对所有输入和评价器源码。在静止副本上运行，工具不锁文件。
2. 沿用[回放入口](../../native/worker/geometry_evaluation.py)和[评价器](../../native/backend/geometry_evaluation.py)的读取、单位和显式变换、按角色取样、闭合边界、全目标搜索与统计。核对报告的来源、实际变换、筛选计数、状态、双向统计和参考命中数。在内存中按原顺序重建两组坐标、两组距离、参考命中标记的五数组 NPZ，与显式选择的归档逐字节比对。工具不解析外部 NPZ，不反序列化 pickle。版本、字节布局或数值不一致时停止。
3. 对完整目标的区域内外两组分别求最近距离，逐行检查两者最小值与重放距离严格一致。两侧都有有限距离且差值 ≤ `64 × ε64 × max(d_in, d_out) + √tiny64` 时归入难分。相对项为三维双精度距离计算留出舍入余量，绝对项覆盖平方进入次正规数的极小尺度。这个保守判读带只用于分类，原阈值和命中判定保持不变。同一侧多个等距点仍算该侧。没有有限目标时保留未知行。可向标准输入发送一行 `cancel` 取消，未完成时不输出部分分类。
4. 仅支持有明确评价单位、闭合 ROI、显式变换、采样参数仅含 count 和 seed 的直接点云主评价。拒绝 C2M，避免把三角面误当顶点。无配准诊断、附加尺寸或网格采样。单标签记录 ≤ 64 KiB，报告 ≤ 2 MiB，NPZ ≤ 6 MiB。每个 PLY ≤ 16 MiB、单个 vertex 元素、≤ 250,000 点、3–32 个标量列、头部 ≤ 16 KiB、ASCII 行 ≤ 4096 字节。每侧筛选前实际样本 ≤ 65,536，分位数 ≤ 256。仍受原搜索资源上限约束。超限不降采样。No new files or modified scores. Use stable copies and a trusted matching runtime. Byte differences or unsupported inputs stop the audit.

## Linux CPU 实测

```sh
python3 -B scripts/test_audit_geometry_roi_support.py -v
```

Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0、plyfile 1.0.3。首轮 14/14，扩充后最终 17/17，退出 0，不叠加计数。测试用正式记录入口新建小型合成报告，整体移至新目录后执行实际复核命令，比较每次调用前后的文件和摘要。沿用 RC157 声明的 mm、cm、旋转和平移、种子 17 和阈值 3/16 m。下表给出本轮重新生成并复核的结果。

| 场景 | 查询方向 | 总数 | 仅内 | 仅外 | 难分 | 未知 | 阈值内（仅内 / 仅外 / 难分 / 未知） |
|---|---|---:|---:|---:|---:|---:|---|
| A_B | 候选 → 参考 | 3 | 1 | 2 | 0 | 0 | 1 / 1 / 0 / 0 |
| A_B | 参考 → 候选 | 5 | 2 | 3 | 0 | 0 | 2 / 3 / 0 / 0 |
| only_B | 候选 → 参考 | 0 | 0 | 0 | 0 | 0 | 0 / 0 / 0 / 0 |
| only_B | 参考 → 候选 | 2 | 0 | 2 | 0 | 0 | 0 / 2 / 0 / 0 |
| 两侧等距与重复边界点 | 参考 → 候选 | 2 | 1 | 0 | 1 | 0 | 1 / 0 / 1 / 0 |
| 候选点云为空 | 参考 → 候选 | 5 | 0 | 0 | 0 | 5 | 0 / 0 / 0 / 0 |

两份点云的原始 SHA-256 和以下归档摘要均与 [RC157 留存数据](rc157-geometry-roi-2026-12-29.json) 一致。本次有独立记录的合成复现没有给历史报告补签。

| 文件 | SHA-256 |
|---|---|
| A_B NPZ | `7bf15a3c11b48c71ce7620282fdf17ade9626ae06d8622eb52919af4859013b4` |
| only_B NPZ | `c31e38ac0daa630e9cfff82a52397821e0085ec3f729305133da4849d38fd2e9` |
| 评价器 | `5e14a36c7b9ab0d4a3144bf3aa92e5c604184be6086c1c1f6ff1bf8dc3d957bd` |
| 复核工具 | `9a346da0052d8d48ac2ff5642279e0471e040e37f4e5fd988525824fedcbb952` |
| 回归脚本 | `cf96a8ab6e248f36ff0123299199680fee5f15127ffd790c212e968a186ca4f5` |

还核对了近等距、空 ROI、抽样与全目标搜索、混合大小端二进制、取消与重试。网格、无 ROI、超出 32 列限制的合法 PLY、缺件、过期摘要、来源或环境不符都按预期拒绝。即使给合成副本重新登记了摘要，变换、ROI、计数、查询坐标、距离或命中位不符也会停止。仅 Linux CPU 合成数据，未验真实测绘、硬件精度、Windows、GPU、GUI 或训练。
