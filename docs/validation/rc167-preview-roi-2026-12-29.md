# RC167 · 源码交接 / ソース引き渡し / Source handoff

[RC165 · PLY](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/666406b77b1d9d51894c08f56ecebf2af8089f09) + [RC164 · ROI](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8e7363dd994bf313fbebfd2f6a21bb3cbf06a3d5) · [复跑命令、结果与 SHA-256 / 実行記録 / Receipt](rc167-preview-roi-2026-12-29.json) · [源码 / ソース / Source](../../)

## 中文

- 遇到“没有有限顶点”时，先用保留的原始 PLY 重开。仅当常驻预览预定行的坐标全部无效时，点云、2DGS 和 3DGS 才会尝试每个区间的首个有效点。完全没有有效位置仍拒绝。分页诊断默认关闭。[原计时](rc162-resident-preview-2026-12-29.md)有快有慢，不承诺提速。
- 保留原工程。[旧裁剪层](rc146-layer-transform-2026-12-29.zh-CN.md)不会自动移位。若怀疑错位，在工程副本中从已确认的父层重裁到新图层，核对同一源点。按删点记录导出保留未删行，空间裁剪要求坐标有限。
- [几何复核](rc164-cumulative-roi-2026-12-29.md)先查双向查询数和状态。ROI 只筛查询点，最近点可能在区域外。候选查询为零时，即便另一方向命中 2/2 也保留缺测。版本不同时，用原件和留存摘要在新目录[同版复算双方](rc155-geometry-pair-2026-12-29.md)。只接受退出 0 且 `complete=true` 的结果，分母改变则停止，保留旧报告。

## 日本語

- 「有限な頂点がない」と表示された場合、元の PLY を開き直します。常駐プレビューの抽出位置がすべて無効な場合のみ、点群、2DGS、3DGS は各区間の先頭の有効点を使います。全点無効なら拒否します。診断用ページングは既定で無効です。処理時間の短縮は保証しません。
- 既存レイヤーの配置は変わりません。ずれが疑われる場合はプロジェクトのコピーで親の配置を確認し、新しいレイヤーに切り抜いて同じ元の点を照合します。削除記録による出力は未削除行を保持し、空間切り出しには有限座標が必要です。
- 両方向の照会数と状態を確認します。ROI 外の最近点が 2/2 でも、候補の照会数がゼロなら欠測です。評価器が異なる場合は原本と保存したハッシュを使い、新しい場所で両側を同一版で再計算します。終了 0 かつ `complete=true` のみ採用し、分母が変わったら中止します。元の記録は残します。

## English

- Reopen the retained PLY if a sparse preview previously reported no finite vertices. Only when every scheduled position is invalid does the resident point, 2DGS or 3DGS preview take the first finite position in each populated interval. An entirely invalid source still fails. Diagnostic paging stays off by default. Earlier timings were mixed.
- Existing placements stay as saved. For a suspect crop, verify the parent in a project copy, crop into a new layer and compare the same source point. The deletion filter retains undeleted records. Spatial crop requires finite coordinates.
- Check both query counts and status. A query ROI can have exterior nearest points. Even 2/2 hits leave a zero-query candidate unmeasured. Across evaluator versions use original files and retained hashes to rerun both sides with one version in a fresh directory. Require exit 0 and `complete=true`. Stop on denominator changes and keep old results.

## Linux CPU · 2026-12-29

| 范围 / 範囲 / Scope | 证据 / 証拠 / Evidence |
|---|---|
| 本轮 / 今回 / RC167 | Qt 27/27 including sparse PLY, saved edits, paging and three-station E57. Application CLI 10/10 including expected refusals. Pair 7/7, ROI 9/9. Five synthetic records, four unchanged comparisons. P/Q replay retained metrics and NPZ bytes. |
| 构建历史 / ビルド履歴 / Build history | [RC156](rc156-cumulative-clean-linux-2026-12-29.md) clean Linux link, selected CTest 11/12. [RC158](rc158-las-independent-and-paired-geometry-2026-12-29.md) LAS rerun passed. [RC165](rc165-sparse-preview-workspace-paging.md) recompiled the loader and relinked with 144 unchanged objects. RC167 verified and reused the RC165 binaries. |
| 可选 / 任意 / Optional | [E57, PTX and diagnostics](../OPT_IN_TOOLS.md) · [SPZ](rc151-spz-georeference-2026-12-29.json) · [float spacing](rc150-display-precision-2026-12-29.zh-CN.md) · [C2C](rc159-roi-support-2026-12-29.md) · [C2M](rc161-mesh-roi-support-2026-12-29.md) · [`--certify-boxes`](rc163-mesh-support-2026-12-29.md). Defaults unchanged. |

仅源码，未发布或安装。未实测 Windows、交互界面、GPU、训练或现场精度。ソースのみ。未リリース・未導入。Windows、実画面、GPU、学習、実測精度は未検証です。Source only. No release, installation, Windows, interactive GUI, GPU, training or field validation.
