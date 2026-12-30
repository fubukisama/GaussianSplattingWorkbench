# RC171 · 记录式相机附件 / カメラ付属ファイル / Recorded companions

[RC170](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0f8058efea10dcaca004e5020f28c2a8d8f1a9a7) · [工程约定](../PORTABLE_PROJECTS.md) · [记录坐标](../RECORDED_PLY_AND_BATCH.md) · [结果 / 結果 / Evidence](rc171-recorded-companion-save-integrity-2026-12-29.json)

**中文**　在合成工程的保存和另存测试中，RC170 已能拒绝预检后更换的相机或尺度附件。保留同次导出的 PLY、`.camera-scale.json`、`.cameras.json` 和引用原件。保存前停止其他写入。失败后保留最后可用的包和工作副本，恢复配套文件，再另存新副本并重开核对视图。相同文件名、长度、时间戳或模型摘要都不能单独证明相机来源。没有改动产品。

**日本語**　RC170 は事前確認の後に差し替えたカメラやスケール記録を、上書き保存と別名保存の両方で拒否しました。同じ出力の原本を一緒に保管し、保存前に他の書き込みを止めてください。失敗時は最後に開けた保存版と作業コピーを保持し、対応するファイルを戻して別名保存後にビューを確認します。ファイル名、サイズ、更新時刻、モデルのハッシュだけではカメラの由来を証明できません。製品コードは変更していません。

**English**　RC170 rejected replacement companions after preflight in both Save and Save As. Keep the complete original export together and stop other writers before saving. On failure retain the last good package and workspace, restore matching companions, save a new copy and reopen it to verify the view. A matching filename, size, timestamp or model digest alone cannot authenticate the camera. No product change.

## Linux CPU · 合成对照 / 合成試験 / Synthetic controls

| Case | Save | Save As | Observed |
| --- | ---: | ---: | --- |
| Unchanged | 2 | 2 | Saved and reopened |
| One swapped, one or both missing, or a stale pair for another model | 12 | 12 | Refused |
| Camera, scale or both replaced after preflight | 6 | 6 | Refused |
| Cancellation after preflight | 2 | 2 | Cancelled |

**44/44**. All 40 refusals or cancellations preserved the previous package and working checkpoint byte for byte, left the layer collection unchanged and allowed reopening. The 20 failed or cancelled Save As attempts left no new file. All 40 retries succeeded at the originally requested destination. Reopened models, scale records and cameras matched their originals, including the verified view ID. The 24 generated source files stayed unchanged.

用[原导出器](../../native/backend/camera_scale_export.py)生成 v2 与带场景平移的 v3 记录。B、C 的 3DGS 文件同名且逐字节相同，分别声明 `view-B`、`view-C`。两套附件各自验证通过。D 是不同的 2DGS，用于检查记录与模型不符。只在解包的临时工作副本中进行替换。写包测试在进度总量首次为正时换入同长度附件并保留修改时间，早于首个资源写入。成对替换时，新的一对本身也有效。

[PortableProject.cpp](../../native/src/PortableProject.cpp) uses `checkedJson` to pin the exact scale JSON read during planning. `takeRecorded` takes the declared camera digest. The ZIP writer checks the bytes sent to miniz, including bytes from a staged Save As copy, before the atomic commit. The earlier [point-edit checks](rc170-cumulative-save-integrity-2026-12-29.md) remain in place. No new digest pass or performance claim.

范围仅限计划时已绑定的内容。无法追认预检前已被整套替换且自洽的来源，也不保证排除所有并发写入或修复旧损坏。保存計画時の照合に限ります。過去の真正性や破損修復を保証しません。These checks do not establish historical authenticity, lock concurrent writers or repair previous damage.

## 复跑 / 再実行 / Reproduction

Use a separate [probe](./rc171-recorded-companion-save-integrity-2026-12-29.cpp) with the same compile and link inputs as the [RC166 probe](rc166-recorded-roundtrip-2026-12-29.md), replacing only its driver source. Run the [fixture generator](./rc171-recorded-companion-save-integrity-2026-12-29.py) from the repository root with a trusted NumPy and plyfile environment and private temporary storage.

```sh
python3 -B docs/validation/rc171-recorded-companion-save-integrity-2026-12-29.py "$PROBE"
```

Linux CPU, Qt Core and synthetic files only. No full application rebuild, visible GUI, Windows, GPU, real training, physical accuracy, installation or release validation.
