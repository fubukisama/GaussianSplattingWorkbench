# PTX 裁剪追溯 · PTX crop provenance · PTX の切り抜き記録

[整站说明 · Full station · スキャン全体](README.md) · [Linux CPU 实测](../../docs/validation/rc141-ptx-crop-2026-12-29.zh-CN.md)

**简体中文**　只用于新建裁剪。准备米制 Cyclone ASCII PTX、未编辑的整站工作 PLY、RC140 整站 JSONL 回执、各自独立保管的 SHA-256 和原始站号。PTX 须在原导入路径，PLY 须保留原文件名。要应用已保存的删点，明确提供与该 PLY 绑定的 `GSWEDIT1` 记录及摘要。选择 `--no-edits` 将从完整 PLY 开始，可能包含工程中的已删点或隐藏点。此工具不读取工程、界面选区或未保存的操作。旧裁剪缺少必要凭据时请保留原目录，从核实过的整站资料另建。

**English**　Only for new crops. Retain the original metre-based Cyclone ASCII PTX at its import path, the unedited full work PLY under the same filename, the RC140 station JSONL receipt, independent SHA-256 pins for each and the 1-based station number. To apply saved deletions, explicitly supply the bound `GSWEDIT1` record and its pin. With `--no-edits` the entire PLY is eligible, including vertices hidden or deleted in a project. No project, live selection or unsaved edits are read. Keep historic crops untouched. When evidence is missing, start a new crop from verified originals.

**日本語**　新規の切り抜き専用です。インポート時と同じパスのメートル単位の Cyclone ASCII PTX、同じファイル名の未編集の作業用 PLY、RC140 のスキャン全体の記録、各ファイルの保管済み SHA-256、1 始まりのスキャン番号が必要です。保存済みの削除を反映するには、その PLY に対応する `GSWEDIT1` とハッシュを指定してください。`--no-edits` は作業用 PLY の全点を対象とするため、プロジェクトで削除または非表示にした点も含まれます。プロジェクト、選択状態、未保存の編集は読みません。証拠が足りない場合は旧結果を残し、確認済みの原本から作り直してください。

## Linux · Bash · Qt 6 Core · C++20

```bash
set -eu
umask 077
cmake -S scripts/ptx_provenance -B build-ptx-crop -DCMAKE_BUILD_TYPE=Release \
  -DGSW_PTX_CROP=ON -DGSW_PTX_TESTS=ON
cmake --build build-ptx-crop --parallel 3
ctest --test-dir build-ptx-crop --output-on-failure
```

## 新建与核验 · Create and verify · 作成と照合

先按[整站说明](README.md)准备前六个参数。另存 `receiptSha256` 为 `RECEIPT_SHA`。指定新目录 `BUNDLE`，准备米制边界 `BOUNDS` 和分块数 `GRID`。

Use the six station arguments in the [guide](README.md). Retain `receiptSha256` as `RECEIPT_SHA`. Choose a new directory `BUNDLE`, bounds in metres and a grid.

[スキャン全体の手順](README.md)と同じ 6 引数を準備し、`receiptSha256` を `RECEIPT_SHA` に保管します。新しいディレクトリ `BUNDLE`、メートル単位の範囲と分割数を指定します。

`BOUNDS=xmin,ymin,zmin,xmax,ymax,zmax` · `GRID=nx,ny,nz` · `nx × ny × nz ≤ 4096`

```bash
tool=build-ptx-crop/gsw-ptx-structure
station=(--ptx "$PTX" --source-sha256 "$SOURCE_SHA" --station "$STATION"
         --ply "$PLY" --ply-sha256 "$PLY_SHA"
         --receipt "$RECEIPT" --receipt-sha256 "$RECEIPT_SHA")
selection=(--bounds "$BOUNDS" --grid "$GRID" --bundle "$BUNDLE")
```

**只选一项 · Choose exactly one · どちらか一方を選択**

已保存的删点 · Saved deletions · 保存済みの削除

```bash
policy=(--edits "$EDITS" --edits-sha256 "$EDITS_SHA")
```

不应用任何删点 · Ignore all edits explicitly · 削除を適用しない

```bash
policy=(--no-edits)
```

```bash
"$tool" crop-create "${station[@]}" "${selection[@]}" "${policy[@]}"
```

另行保管成功输出的 `lineageSha256` 作为 `LINEAGE_SHA`，按原参数复核。Keep the returned `lineageSha256` separately as `LINEAGE_SHA` and replay the same arguments. 出力された `lineageSha256` を `LINEAGE_SHA` として別途保管し、同じ引数で照合します。

```bash
"$tool" crop-verify "${station[@]}" "${selection[@]}" "${policy[@]}" \
  --lineage-sha256 "$LINEAGE_SHA"
```

- 闭区间包含外边界，内部切分平面归上侧。仅保留范围外的点时改用 `--outside`，不分块。分块内每个 PLY 顶点对应同名 `.rows.jsonl` 的一行。原始格位是站内文件序号，行列方向与回波编号未知。仅在私有本地目录运行，需预留整站重读和分块临时空间。核验期间勿更改输入或结果。失败后保留旧目录，核对参数和原件，使用空闲新名重试。
- Bounds are closed. Internal planes go to the higher cell. For the exterior use `--outside` without subdivision. Each tile vertex corresponds to one line of its `.rows.jsonl` in order. Source cells are file ordinals. Traversal and returns remain unknown. Use a private local directory with scratch space for full import and partition replay. Keep inputs and results still during verification. On failure retain previous outputs, check originals and retry with a free name.
- 外周を含み、内部の境界は上側の区画に入ります。範囲外のみを残すときは分割せず `--outside` を使用します。各 PLY の頂点は同名の `.rows.jsonl` の各行に順番に対応します。元の格子番号はスキャン内のファイル順です。走査方向とリターン番号は不明です。非公開のローカルディレクトリに全体の再読込と分割用の空き容量を確保し、照合中は入力と出力を変更しないでください。失敗時は旧結果を残し、原本と引数を確認して空いている名前で再試行してください。

`0` 成功 / success / 成功 · `2` 拒绝或失败 / refusal or failure / 拒否または失敗 · `130` 取消 / cancelled / キャンセル
