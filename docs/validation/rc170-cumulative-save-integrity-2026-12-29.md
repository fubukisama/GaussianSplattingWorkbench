# RC170 · 单文件工程交接 / 単一ファイルの保存 / Portable save handoff

[RC169](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6edbf2df1ddb67069b8218d1d2f0cc92e8ce243e) + [RC168](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9ecd4969e993794d981b83eeed0ea8d065cc4b7e) · [源码 / ソース / Source](../../) · [实测与复跑 / 検証記録 / Evidence](rc170-cumulative-save-integrity-2026-12-29.json)

## 中文

1. **先备份，再另存副本并重开。** 保存前停止其他写入。带删点记录的图层在写入 `.gsw` 时会核对模型和删点记录的实际字节。即使长度和修改时间未变，内容不符也会在替换目标前停止。失败后保留上次有效工程、工作副本及原件，恢复对应原件后用新文件名重试。既有损坏无法自动修复。
2. 保留同次导出的 PLY、`.camera-scale.json`、`.cameras.json` 及其引用文件。带记录坐标标记的模型缺件时，恢复配套文件，勿借用附近相机或通过普通烘焙绕过检查。无标记旧模型沿用原规则。
3. 常驻预览仅在预定行全部缺测时回退到各区间首个有效位置。全无有效点仍拒绝。旧裁剪层不会自动校正，请在备份副本上核对父层后重裁到新层。几何评价的 ROI 只筛查询点，最近点可在区外。核对双向分母，版本不同须同版复算双方。

## 日本語

1. **バックアップ後、別名で保存し、開き直します。** 他の書き込みを止めてください。削除記録があるレイヤーは、格納時にモデルと削除記録の両方の内容を照合します。サイズと更新時刻が同じでも、不一致の場合は置換前に中止します。前に開けた保存版と作業コピーを残し、正しい原本を戻して新しい名前で再試行してください。破損済みの保存版は復元できません。
2. PLY、スケール記録、カメラと参照元は同じ出力の一組で保管します。付属ファイルが欠けた場合、近くのカメラや通常のベイクで代用しません。マーカーのない旧モデルの扱いは従来通りです。
3. 常駐プレビューの予定行がすべて欠測の場合だけ、区間ごとに先頭の有効位置を使います。全点無効なら拒否します。旧レイヤーのずれはバックアップ上で親を確認し、新しいレイヤーに切り出します。ROI は照会点だけを選ぶため、最近点が範囲外のこともあります。両方向の分母を確認し、評価器が異なる場合は両側を同一版で再計算します。

## English

1. **Back up first, save under a new name and reopen the copy.** Stop other writers. For layers with saved point deletions, a mismatch in the model or edit bytes streamed into the ZIP stops replacement even if size and modification time match. Keep the last good package, workspace and originals. Restore matching files and retry under a fresh name. Earlier damage cannot be repaired by this change.
2. Keep the PLY, camera-scale record, cameras and referenced originals from the same export together. Restore missing companions. Never substitute nearby cameras or use a plain bake for a marked model. Unmarked legacy behavior is unchanged.
3. Resident previews use the first finite position per populated interval only if all scheduled samples miss. All-invalid input still fails. Existing crops keep their placement. Check the parent in a backup and crop to a new layer if necessary. ROI selects queries only. Nearest points can lie outside. Check both denominators and recompute both sides with one evaluator version when versions differ.

[保存边界 / 保存範囲 / Save scope](rc168-portable-asset-packing-2026-12-29.md) · [记录式模型 / 記録座標 / Companions](rc166-recorded-roundtrip-2026-12-29.md) · [预览 / プレビュー / Preview](rc165-sparse-preview-workspace-paging.md) · [裁剪 / 切り出し / Crop](rc146-layer-transform-2026-12-29.zh-CN.md) · [ROI](rc164-cumulative-roi-2026-12-29.md)

## Linux CPU · 合成验证 / 合成試験 / Synthetic checks

[双图层探针 / 2 レイヤー / Mixed probe](rc170-cumulative-save-integrity-2026-12-29.cpp) · [生成与运行 / 実行 / Driver](rc170-cumulative-save-integrity-2026-12-29.py)

同一工程含带相机记录的 3DGS 和独立的三点测量图层，后者删除第 2 行。先移开工作副本中的相机及尺度文件，确认两版都拒绝保存并可重开原包。恢复附件后，在预检结束、写包开始时将工作副本最后一个强度值从 8 改为 9，保持大小及时间戳。两版均报错，只有合并版保住原包和工作清单。恢复原件后另存、重开，验证相机身份及删除行。

| Probe · 同长度、同修改时间 / 同サイズ・同更新時刻 / Equal size and time | Save returned error | Original package intact | Working checkpoint intact | Driver exit |
| --- | --- | --- | --- | --- |
| RC169 | Yes | No | No | 1 |
| RC170 | Yes | Yes | Yes | 0 |

- 付属ファイルを戻した後、別の測量レイヤーを保存中に変更しました。RC170 は前の保存版と作業記録を保持し、復元後の別名保存と再読込も成功しました。
- After restoring the companions, the probe changed the separate survey layer during packing. RC170 preserved both previous files. Reopening and retrying under a new name retained the camera identity and deletion mask.

| Direct checks | Result |
| --- | --- |
| Qt portable project / workspace, excluding setup and cleanup | 33/33 · 39/39 |
| Model or mask changed during Save or Save As, included above | 4/4 refused · old package reopened · fresh destinations absent · retry passed |
| RC166 | 9 refusals · 1 legacy control · 44 unchanged inputs · 4 matching PLY hashes |
| Application cache and crop CLI | 10/10 expected exits including cancellation, conflicts and retries |
| zh_CN / ja_JP / en_US | 2,987 UI messages · 3,125 entries |

Incremental Linux link · native tree `0bdde2af962be5ec8481ae67e4c9afb2ea51ed58` · ELF SHA-256 `0d5032c35ee1872d391a0b6952598612fc02e0a8eca9907e298fdbcc1b0af377`. RC153 evaluator and 18 training pins unchanged. Previous CTest and ROI results remain attached to their original builds.

仅核验已绑定的保存内容，未改变格式或去重策略。未发布或安装，未验 Windows、可见 GUI、GPU、真实训练和实测精度。既存の記録に結び付いたデータが対象です。未導入・未リリースで、実画面、Windows、GPU、実学習、現場精度は未検証です。Protection is limited to bound assets. No format change, deduplication, performance claim, release, installation, visible GUI, Windows, GPU, actual training or field validation.
