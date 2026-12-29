# RC156 · Linux CPU · 2026-12-29

[源码 / ソース / Source](../../) · [测试记录、命令与 SHA-256 / 実行記録 / Build receipt](rc156-cumulative-clean-linux-2026-12-29.json) · [Optional CLI](../OPT_IN_TOOLS.md)

## 中文

**主程序全新编译并链接成功。定向 CTest 通过 11/12 组，独立 LAS 验证仍未完成。** 本次只交付源码。保留旧工程和原始测量文件，用副本验证新结果。

- 裁剪到新图层会保留父图层的场景位置。旧图层维持已保存的变换。普通 Gaussian PLY 导出场景坐标时，带非零方向球谐的模型请用等比缩放。标准 SPZ v3/v4 样本可读。遇到地理配准或坐标轴扩展被拒时，不要删标签。
- 在「场景 → 导出坐标与尺寸报告」保存 JSON，用下方只读命令查看各轴浮点间距。接近此间距时回查原始坐标。间距不能证明测量或拾取精度。
- 三角面采样会保留三个顶点完全相同的坐标分量，覆盖阈值不变。请保留旧报告，用同版评价器、相同输入、变换、种子与阈值在新目录复算双方。
- 未验证 Windows、交互界面、GPU、真实模型、训练或安装。可选工具需单独使用，诊断通过不代表可以启动训练。

## 日本語

**新規ビルドで本体をリンクしました。対象の CTest は 12 件中 11 件が合格し、独立した LAS 検証が残っています。** ソースのみの引き渡しです。元データと既存プロジェクトを保管し、コピーで確認してください。

- 新しく切り抜いたレイヤーは親の配置を引き継ぎます。既存レイヤーの保存済み変換は変わりません。方向依存の球面調和係数がゼロでない通常の Gaussian PLY をシーン座標で出力する際は均等スケールを使います。標準 SPZ v3/v4 のサンプルは読み込めました。地理参照や座標軸の拡張が拒否された場合、タグを消さずに原本を保管してください。
- シーンメニューの座標・寸法レポートを JSON で保存し、下の読み取り専用コマンドで軸ごとの浮動小数点間隔を確認します。差が小さい場合は元の座標を照合してください。測量精度や選択精度は保証できません。
- 三角形の全頂点に共通する座標成分を標本に保持し、しきい値は変えません。旧レポートを残し、同じ評価器、入力、変換、シードとしきい値で両方を新しい出力先に再計算してください。
- Windows、画面操作、GPU、実モデル、学習、インストールは未検証です。任意ツールの診断だけでは学習の可否を判定できません。

## English

**The full application linked from a clean build. Eleven of twelve selected CTest entries passed. The independent LAS check remains open.** Source handoff only. Keep originals and use project copies.

- New [cropped layers](rc152-survey-layer-crop-placement-2026-12-29.zh-CN.md) retain parent placement. Old layers keep their saved transforms. Use uniform scale for [scene export of ordinary Gaussian PLY](rc154-gaussian-transform-export-2026-12-29.zh-CN.md) with nonzero directional SH. Standard [SPZ](../SPZ_COORDINATES.md) v3/v4 fixtures loaded. Keep georeference and axis tags intact if import refuses an extension.
- Export a coordinate and dimension report as JSON from Scene. Check [per-axis float spacing](../SCENE_COORDINATES.md#float32-display-spacing) with the read-only command below. Consult original coordinates for fine differences. This estimates representation limits only.
- [Mesh evaluation](rc153-geometry-offset-2026-12-29.md) preserves components shared exactly by all three vertices. The coverage threshold is unchanged. Keep prior reports and recompute both sides in new directories with the same evaluator, inputs, transforms, seed and thresholds.
- No Windows, interactive GUI, GPU, real models, training, installation or release verification. Optional diagnostics do not grant training eligibility.

```sh
python -I -B scripts/check_display_precision.py "survey-coordinates.json"
```

## 验收记录 / 検証記録 / Evidence

| Linux x86-64, synthetic | Result |
|---|---|
| Native build | GCC 14.2, Qt 6.8.2, CMake 3.31.6, Ninja 1.12.1. First configure missed the Qt translation directory. With explicit SDK translation files in a fresh directory the full target linked in a 180 s build with nine test targets. Three further targets took 15 s. Default build type, 247 warning lines, no installation. |
| CTest | 12 selected from 190, 178 unrun. First pass 10/12. Restoring the repository QA scripts and selecting an isolated Python with existing plyfile resolved all three model-export failures. Final 11/12, exit 8. Qt model export reported 73 passes including setup and cleanup, 3 real-data skips. |
| Remaining failure | `las_point_exchange` stopped before the external check at `import laspy`. Both laspy and lazrs were absent. [LAS/LAZ](rc148-las-survey-coordinate-2026-12-29.zh-CN.md) format 8 passed eight synthetic pairs and five rejection checks using shared LASzip. Keep the independent check open. |
| Application CLI | The freshly linked application ran `--crop-point-cloud` for 20 PLY cases. Eight succeeded and all twelve expected refusals returned 2. |
| Separate controls | E57 3/3 and PTX 3/3 with explicit opt-in crop builds. Python 96/96 across geometry (40), display spacing (10), comparison and receipts (17), initialization and mask diagnostics (29). |
| Fresh object checks | Survey placement 12/12. Gaussian transforms 16/16 with 60 exported records. SPZ 22 expected outcomes including 14 refusals and 4 cancellations. The spacing check reproduced six distinct source positions mapping to two local float positions in one case. |

Native C++ remains at RC146. The evaluator comes from RC153. Both optional scanner tool trees and all 18 training identities are unchanged. The [first merge](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e71c4673cc02e539b4b5f7b97cadd81e7849698d) joins RC154 and RC153. This handoff then merges RC150. The receipt records both ordered parent pairs and the local build hashes.
