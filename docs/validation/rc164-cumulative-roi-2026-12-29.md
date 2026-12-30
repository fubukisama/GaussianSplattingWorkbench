# RC164 · 几何评价交接 / 幾何評価の手順 / Geometry workflow

[RC160](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/73e0c09676758a3ab08aed0dba08dbb512f18e21) + [RC163](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/231db68cbaf959d20516ae8220195fd9746c96b5) · [本轮记录 / 実行記録 / Receipt](rc164-cumulative-roi-2026-12-29.json) · [合成复跑 / 再実行 / Reproduce](rc164-cumulative-roi-2026-12-29.py)

## 中文

1. **先读原报告状态和两个方向的查询数。** [闭合 ROI](rc157-geometry-roi-2026-12-29.md) 在取样后筛选查询点，最近距离仍搜索完整目标。候选查询为零时，两个参考点都可能命中区域外的候选点。此时即使覆盖为 2/2，也应保留缺测状态。
2. **固定来源再比较。** 保存原始 PLY、报告、距离归档及[每次运行的单标签记录](../../scripts/run_geometry_with_record.py)，另存记录摘要。用[比较工具](../../scripts/compare_geometry_reports.py)检查条件。评价器版本不同时，使用[成对复算](rc155-geometry-pair-2026-12-29.md)在新目录用同一版本重算双方。仅接受退出 0 且 `complete=true` 的成对结果。资料不足或分母改变时停止，保留旧档，不倒填凭据。
3. **按需查最近点。** [C2C 点云](rc159-roi-support-2026-12-29.md)与 [C2M 三角面](rc161-mesh-roi-support-2026-12-29.md)分别使用只读命令。保留各自的单标签记录，比较所用双标签汇总另存。网格默认逐面核对最多 16,384 对。分散网格可显式加 [`--certify-boxes`](rc163-mesh-support-2026-12-29.md)，总计最多 524,288 对，精确投影仍限 16,384 次。完全重叠的合成样例慢了 10.2%。复核只解释命中位置，不改变评分，也不能证明现场精度。

## 日本語

1. 元レポートの状態と両方向の照会点数を確認します。境界を含む ROI は標本から照会点だけを選び、探索には相手の全体を使います。候補の照会点が 0 でも領域外の点に 2/2 が一致する場合があります。欠測判定を維持してください。
2. 元の PLY、レポート、距離アーカイブ、各実行の単一ラベル記録と別に保管したハッシュを使います。評価器が異なる場合は[両側を同じ版で再計算](rc155-geometry-pair-2026-12-29.md)し、新しい場所に保存します。終了 0 かつ `complete=true` の場合のみ採用します。資料不足や分母変更時は中止し、原本を保管します。
3. [点群](rc159-roi-support-2026-12-29.md)と[有限三角形](rc161-mesh-roi-support-2026-12-29.md)の任意照合には各実行の記録を使います。メッシュの既定は 16,384 組です。`--certify-boxes` は合計 524,288 組、厳密な射影は 16,384 回までです。完全に重なる合成面では 10.2% 遅くなりました。元の評価を変更せず、実測精度も保証しません。

## English

1. Check the archived status and both query counts. A closed ROI filters queries after sampling. The full opposite geometry still supplies nearest points. Two exterior hits can give 2/2 with zero candidate queries. Keep the unmeasured status.
2. Retain both PLY inputs, reports, distance archives, single-label run records and independently saved hashes. Check the comparison conditions. Across evaluator versions [recompute both sides](rc155-geometry-pair-2026-12-29.md) with one pinned version in a fresh directory. Require exit 0 and `complete=true`. Stop on missing evidence or changed denominators. Preserve the originals.
3. Use the respective single-label records for optional read-only [C2C](rc159-roi-support-2026-12-29.md) or [finite-triangle](rc161-mesh-roi-support-2026-12-29.md) audits. Keep the paired declaration separate. Exhaustive mesh checks allow 16,384 pairs. [`--certify-boxes`](rc163-mesh-support-2026-12-29.md) allows 524,288 pairs with up to 16,384 exact projections. Fully overlapping synthetic faces were 10.2% slower. Audits explain support locations without changing scores or establishing field accuracy.

## Linux CPU · 2026-12-29

**本次 / 今回 / This run** · 84/84 Python tests, 0 skips. C2C 17, mesh 20, box checks 13, paired recomputation 7, comparator 14, records 3, display precision 10. CPython 3.12.16, NumPy 2.3.5, SciPy 1.17.0, plyfile 1.0.3. The 10.2% result above comes from RC163. No timing benchmark repeated here.

```sh
python3 -B docs/validation/rc164-cumulative-roi-2026-12-29.py
```

五份合成记录经可选复核前后，四组比较输出逐字节一致。4 組とも照合の前後で出力が一致しました。All four comparator outputs remained byte-identical. The P/Q rerun in a fresh directory preserved both measurements and NPZ files.

| 组合 / 組 / Pair | 比较前后 / 前後 / Before and after | Exit |
|---|---|---:|
| P, Q · C2C | `comparable` | 0 |
| M, N · C2M | `comparable` | 0 |
| P, empty · 0 candidate queries | `unknown` | 3 |
| P, M · different references | `not_comparable` | 4 |

**沿用 / 以前の検証 / Earlier evidence** · [RC156](rc156-cumulative-clean-linux-2026-12-29.md) clean Linux link, 11/12 selected CTest entries. [RC158](rc158-las-independent-and-paired-geometry-2026-12-29.md) passed the LAS rerun and 5 additional entries. [RC160](rc160-cpu-regression-2026-12-29.md) added 18/18. Across the three cohorts 35 distinct entries have passing runs out of 190 registered. 155 were outside those cohorts. Nested real-model, camera sample and Full Mip artifact skips remain. RC156 ELF SHA-256 `768927e2b61df5a305e17b01bf6a4ccf72e47191a05e565c48a980fe7108ca46`. RC164 keeps the RC146 C++ source and RC153 evaluator unchanged. No new desktop link or CTest run in RC164.

仅源码候选，未安装或发布，未验实机界面、Windows、GPU、训练或实景。ソースのみで、導入・公開なし。実機画面、Windows、GPU、学習、実測は未確認です。Source candidate only. No installation, release, interactive GUI, Windows, GPU, training or site validation.
