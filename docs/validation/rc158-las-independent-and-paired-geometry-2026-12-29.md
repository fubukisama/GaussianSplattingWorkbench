# RC158 · LAS/LAZ 与成对几何复算 / 交換検証と再計算 / Exchange and paired replay

[源码 / ソース / Source](../../) · [成对复算示例 / 使い方 / CLI example](rc155-geometry-pair-2026-12-29.md) · [SHA-256、实测与复跑 / 実行記録 / Receipt](rc158-las-independent-and-paired-geometry-2026-12-29.json)

## 中文

**RC156 的独立 LAS 读回缺口已补齐。** 保留[原记录的 11/12](rc156-cumulative-clean-linux-2026-12-29.md)。本轮只重跑原来失败的 `las_point_exchange`，1/1 通过。没有更改测试、读取器或判定条件。两轮合看，原选的 12 组均有通过记录。独立解码器检查了 25 份合成输出，原始记录和点序相符。坐标数值差为零只说明这些样本的读写一致。

若两份旧报告来自不同版本，请备份两侧原始 PLY、共同参考、旧报告和已单独核验摘要的运行声明，再用[可选命令](../../scripts/recompute_geometry_pair.py)在新目录同版复算。仅当退出 0 且 `complete=true` 时使用新比较结果。缺少声明、原件不符或 ROI 分母改变时停止，不要从现有文件倒填旧证据。

## 日本語

**RC156 で未完了だった LAS の独立照合に合格しました。** 前回の 11/12 を残し、失敗した 1 件だけを同じ実行ファイルで再試験しました。合成出力 25 件で生レコードと点の順序が一致しました。実測精度の保証はありません。

旧評価器が異なる場合は、両方の元 PLY、共通の参照、旧レポート、保存時に別途確認した実行記録のハッシュを保管し、新規ディレクトリで同じ版にそろえて再計算してください。終了 0 かつ `complete=true` の場合に限り結果を使います。記録が欠けている場合や入力・ROI の分母が一致しない場合は、旧記録を補完せず確認を止めてください。

## English

**The independent LAS exchange check passed.** RC156 retains its 11/12 result. Only the failed test was rerun from that selection, using the same registered command and probe. Raw records and order matched for 25 synthetic outputs. This does not establish field accuracy.

For reports from different evaluators, preserve both direct PLYs, the common reference, the original reports and an independently pinned record file. Recompute into a new directory. Use the result only on exit 0 with `complete=true`. Stop on missing declarations, input mismatch or a changed ROI denominator. Never reconstruct old declarations from today's files.

## Linux CPU · 2026-12-29

| Check | Evidence |
|---|---|
| [Original CTest](../../native/tests/las/run.py) | `LAS_INDEPENDENT_READBACK_PASS codec 25`. The project’s LASzip probe reads and writes. [laspy and lazrs](../../native/tests/las/requirements.txt) generate and independently decode. Seven point formats and an EVLR case each have three outputs. One additional subset retains indices 0, 2 and 4. All 123 record comparisons matched, including repeated records. Eight expected refusals left the existing destination intact. |
| Dependencies | Verified the two [RC101 wheel pins](rc101-las-laz-exchange-2026-12-28.json) against official PyPI release metadata and all 50 hashed RECORD entries. Isolated QA environment only. The RC156 archive reports **LASzip 3.5.0 build 251017** at runtime. The 3.5.1 label refers to the API header. |
| Pair CLI | 7/7 with the explicit [RC151 source](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/ccf43353825a725d81d51be7ef65f432ebe86922), plus 17/17 comparator and run-record checks. Mixed evaluator declarations initially returned 4. Matched replay returned 0. An ROI denominator change from 60 to 64 stopped publication. Cancellations and wrong inputs preserved originals. |
| Additional native checks | 5/5 in a separate clean build of only the geometry product, camera trajectory, viewport camera, model interaction and Gaussian depth sorter tests. One optional external camera bundle was skipped inside the trajectory suite. |
| Scope | Same RC156 native tree, RC153 evaluator and all 18 locked training sources. No changes to optional defaults. No full-suite rerun, interactive GUI, Windows, GPU, training, real survey, desktop installation or release. |

[RC156](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/f6c8be0e2c69442e7f1b50c0088af468b1b7296c) + [RC155](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4707c4b4d3323bc633b8d5ef13acbe9a9270893c) · [LAS support](../LAS_POINT_CLOUDS.md) · [Geometry comparison](../GEOMETRY_COMPARISON.zh-CN.md)
