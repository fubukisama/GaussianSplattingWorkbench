# E57 裁剪追溯 · E57 crop provenance · E57 切り抜きの記録

**简体中文**　只在新建裁剪时启用。先按[整站说明](README.md)保留原始 E57、未编辑的整站工作 PLY、整站回执和各自可信的 SHA-256。使用原文件名和从 1 起算的站号。需要排除删点时，明确提供与该 PLY 绑定的已保存 `GSWEDIT1` 文件及其独立摘要。选择 `--no-edits` 会从完整 PLY 开始，包括桌面工程可能已隐藏或删除的点。工具不读工程，也不了解未保存的删点状态。缺少可信材料时请停止，保留旧结果并从核实过的原件另建。

**English**　Create a new crop from the pinned E57, unedited station PLY and [full station receipt](README.md). Keep original filenames, trusted SHA-256 values and the 1-based station number. To apply saved deletions, supply the exact `GSWEDIT1` record and its independently retained digest. With `--no-edits`, the whole PLY is eligible, including points hidden or deleted in a desktop project. This tool reads no project or unsaved edit state. If the evidence is missing, preserve the old output and start a new crop from verified originals.

**日本語**　新規の切り抜き専用です。元の E57、未編集の作業用 PLY、[スキャン全体の対応表](README.md)、それぞれの信頼できる SHA-256、元のファイル名と 1 始まりのスキャン番号が必要です。保存した削除を反映するには、その PLY に対応する `GSWEDIT1` と保管済みのハッシュを指定してください。`--no-edits` ではデスクトップ上で非表示または削除された点も含めて PLY 全体が対象になります。プロジェクトや未保存の編集は読みません。根拠が不足する場合は旧結果を保存し、確認済みの原本から作り直してください。

## Linux CPU

Use the [standalone build](README.md#separate-linux-cpu-build) with the same SDK. Enable the opt-in only in this build directory. The native desktop build and its crop command do not change.

```bash
set -eu
umask 077
cmake -S scripts/e57_provenance -B "$BUILD" -DGSW_STRUCTURE_CROP=ON -DGSW_STRUCTURE_TESTS=ON
cmake --build "$BUILD" --parallel 3
ctest --test-dir "$BUILD" --output-on-failure
```

## 新建与复核 · Create and verify · 作成と照合

Set the variables in [the station guide](README.md) and retain `RECEIPT_SHA256` from that verified export. Set `BUNDLE` to a **new** directory in a trusted private parent. Set `BOUNDS` to six comma-separated source coordinates in metres, in the order xmin, ymin, zmin, xmax, ymax, zmax. `GRID` is nx, ny, nz without spaces, with 1,1,1 for one box. Optional `--outside` requires one cell. Closed outer faces are included. Internal faces go to the higher cell. Empty tiles are omitted.

```bash
tool="$BUILD/gsw-e57-structure"
set -- --e57 "$E57" --source-sha256 "$E57_SHA256" --station "$STATION" \
       --ply "$PLY" --ply-sha256 "$PLY_SHA256" --receipt "$RECEIPT" \
       --receipt-sha256 "$RECEIPT_SHA256" --bounds "$BOUNDS" --grid "$GRID" --bundle "$BUNDLE"
```

Choose **exactly one** edit policy. 二选一。いずれか一方のみ選択します。

```bash
set -- "$@" --edits "$EDIT_FILE" --edits-sha256 "$EDIT_SHA256"
```

or

```bash
set -- "$@" --no-edits
```

```bash
"$tool" crop-create "$@"
```

另存标准输出中的 `lineageSha256` 和原始参数。核验时请使用这份保管记录，不能从待查目录临时生成可信摘要。旧 `crop.json` 不足以证明同一位置留下了哪条回波。

Keep the returned `lineageSha256` **separately** with the original arguments. Supply this archived value as `LINEAGE_SHA256`. Recomputing it from a suspect bundle cannot establish history. An ordinary legacy `crop.json` is insufficient.

標準出力の `lineageSha256` と元の引数を別保管し、照合時にその値を指定します。検査対象から作ったハッシュや旧 `crop.json` だけでは過去のリターンを識別できません。

```bash
"$tool" crop-verify "$@" --lineage-sha256 "$LINEAGE_SHA256"
```

Verification rebuilds the full station and the entire crop privately. Use the same input bytes, arguments, compatible libraries and local filesystem. No file is adopted, repaired or overwritten. Extra files inside the bundle cause refusal. Retain the original edit file separately. Its binding covers the PLY bytes and record count, not the originating project or the operator's intent.

## Bundle v1

- `crop.json` and the PLYs retain their native contents. `lineage.json` binds the complete station header and receipt hash, explicit edit choice and digest, native manifest hash and every cell's PLY and mapping filename, count and hashes.
- Each `*.rows.jsonl` contains exactly one unchanged valid array from the full receipt per tile vertex. Array line **k** counted from zero maps to vertex **k** in that tile. Use the column names from `lineage.json` → `station.columns`. The recorded `sourceRecord0` and `plyVertex0` retain their original full-station ordinals. Absent fields remain null. Skipped input rows stay in the full receipt. No coordinate matching, grouping, interpolation or extension recovery is performed.
- Exit 0 means created or verified, 2 means refused or failed, 130 means cooperative cancellation. For `missing_lineage`, `lineage_digest`, `lineage_replay`, `bundle_inventory`, `bundle_mismatch` or input/edits failures, keep originals and check the trusted pins, station, complete file set and exact selection. Use a fresh path for `output_exists`.
- Only full station PLYs without projection, quality or camera-scale companion files are accepted. A new crop requires Linux no-replace directory rename support. Ctrl+C may arrive after the final pre-publication check. Use quiet inputs. Reserve scratch capacity for full source copies, station replay, native and provenance spools, and all output files. Do not publish local receipts, scan coordinates, GUIDs or bounds.
- This proves deterministic replay for the specified inputs. It cannot authenticate history, detect a swap of byte-identical records or restore the identity of a pre-existing ordinary crop.

[验收记录 · Acceptance · 検証](../../docs/validation/rc138-crop-structure-2026-12-29.zh-CN.md)
