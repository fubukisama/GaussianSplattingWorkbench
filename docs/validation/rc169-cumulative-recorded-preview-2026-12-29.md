# RC169 · 工程交接 / プロジェクトの引き渡し / Project handoff

[RC166](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/77ab1806ebe836f4d1a099a42f8d087e65fc4988) + [RC167](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14a9c8a2282057b933fd94fdfde22d561385facb) · [源码 / ソース / Source](../../) · [实测与复跑 / 検証記録 / Checks and commands](rc169-cumulative-recorded-preview-2026-12-29.json)

## 中文

1. [记录式 PLY](rc166-recorded-roundtrip-2026-12-29.md) 请分目录保留同次导出的 PLY、`.camera-scale.json`、`.cameras.json` 和其他引用原件。缺件时保留最后一次有效保存，恢复配套原件后再另存并重开核对。请勿借用附近的相机。无标记旧模型沿用原规则。
2. [稀疏预览](rc165-sparse-preview-workspace-paging.md) 只有常驻预览预定行全部缺测时，才改取每个区间的首个有效位置。全无有效位置仍拒绝。诊断分页默认关闭。[旧裁剪层](rc146-layer-transform-2026-12-29.zh-CN.md) 不自动移位。先备份，再从已核对的父层重裁到新图层，对照原行号。
3. [几何评价](rc164-cumulative-roi-2026-12-29.md) ROI 只筛查询点，最近点可在区域外。分别检查双向分母，零查询保留缺测。评价器版本不同时，用原件及留存摘要在新目录同版复算双方。要求退出 0、`complete=true` 且分母未变。

## 日本語

1. 同じ出力の PLY、スケール記録、カメラ、参照元を一組で保管します。不足時は最後の正常な保存を残し、対応する原本を戻して別名保存し、開き直してください。近くのカメラで代用しません。マーカーのない旧モデルは従来通りです。
2. 常駐プレビューの予定行がすべて欠測の場合だけ、各区間の最初の有効位置を使います。有効位置がなければ拒否します。診断用ページングは既定で無効です。古い切り出しの位置は変わりません。バックアップ後に親を確認し、新しいレイヤーに切り出して元の行と照合します。
3. ROI は照会点だけを選び、最近点は範囲外にもあります。両方向の分母を確認し、照会ゼロは欠測のまま扱います。評価器が異なる場合は原本と保存済みハッシュで両側を同一版で別の場所に再計算し、終了 0、`complete=true`、分母の一致を確認します。

## English

1. Keep each recorded PLY with its own camera-scale record, cameras and referenced originals. Retain the last good save, restore matching companions, save a new copy and reopen it. Never borrow nearby cameras. Unmarked legacy files keep their previous behavior.
2. Only when all scheduled resident preview positions are invalid does each populated interval contribute its first finite position. All-invalid input still fails. Diagnostic paging stays off by default. Old crops keep their saved placement. Back up, check the parent, crop into a new layer and verify source rows.
3. ROI selects queries only. Nearest points may lie outside it. Check both denominators and retain missing results for zero queries. Across evaluator versions rerun both sides in a fresh directory with the same evaluator, originals and saved hashes. Require exit 0, `complete=true` and unchanged denominators.

## Linux CPU · 合成数据 / 合成データ / Synthetic checks

| Check | Result |
| --- | --- |
| QtTest, excluding setup and cleanup | Workspace 39/39 · export 12/12 · package 7/7 |
| [RC166 probe](rc166-recorded-roundtrip-2026-12-29.py) | 9 refusals · 1 legacy control · 44 unchanged inputs · 4 PLY hashes equal to RC166 |
| [Application CLI](rc165-sparse-workspace-cli.py) | 10/10 expected exits including pre-cancel, refusal and retry |
| [ROI workflow](rc164-cumulative-roi-2026-12-29.py) | 5 records · 4 comparisons byte-identical across audits · recomputed pair metrics and NPZ unchanged |
| i18n | 2,987 UI messages · 3,125 entries · zh_CN / ja_JP / en_US |

Linux x86-64 · Qt 6.8.2 · GCC 14.2.0 · Python 3.12.16. Incremental CMake/Ninja object reuse with fresh compilation of the changed units and fresh application link. One existing Qt date/time deprecation warning. The 35 earlier CTest entries belong to previous builds. RC153 evaluator and all 18 training source pins unchanged.

- Native tree `666c44683af4ecc0a3aee629e21582d888840e29`
- Application ELF SHA-256 `fdfe653dbffb0e40063a7375c2ee7cbf565a992e98ac694b4080486f31268a69`

仅源码候选，未安装、发布或验证可见界面、Windows、GPU、真实训练及实测精度。ソース候補のみ。実画面、Windows、GPU、実学習、現場精度は未検証で、未導入・未リリースです。Source candidate only. No visible GUI, Windows, GPU, real training, field accuracy, installation or release verification.
