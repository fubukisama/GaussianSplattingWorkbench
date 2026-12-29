# E57 与 PTX 追溯工具 · Scan provenance · スキャン記録

[RC145 相对路径 / Relative paths / 相対パス](./validation/rc145-e57-relative-output-2026-12-29.json) · [RC143 CPU 验收 / Evidence / 検証](./validation/rc143-structured-tools-2026-12-29.json) · [互认测试 / Compatibility test / 互換性テスト](./validation/rc143-structured-tools-2026-12-29.py)

| 格式 / Format / 形式 | 原始记录 / Original records / 元の記録 | 独立构建与裁剪开关 / Separate build / 個別ビルド |
|---|---|---|
| [E57 整站](../scripts/e57_provenance/README.md) · [Crop](../scripts/e57_provenance/CROP.md) | 保留源中提供的行、列与回波字段。<br>Rows, columns and returns when present. No extension recovery.<br>元の行・列・リターン情報がある場合のみ記録。 | `gsw-e57-structure` · `--e57`<br>Qt Core + libE57Format + Xerces-C<br>`-DGSW_STRUCTURE_CROP=ON` |
| [Cyclone PTX 整站](../scripts/ptx_provenance/README.md) · [Crop](../scripts/ptx_provenance/CROP.md) | 米制，按文件格位记录，整站含无回波。<br>Metres, file-order slots including holes. Row/column traversal and return indices unknown.<br>メートル単位。欠測を含むファイル順。行列の走査順序とリターン番号は不明。 | `gsw-ptx-structure` · `--ptx`<br>Qt Core<br>`-DGSW_PTX_CROP=ON` |

### 简体中文

两个命令都需在 Linux 单独构建，默认只处理整站。新裁剪需启用对应开关。`--bundle` 可用绝对路径或相对当前工作目录的路径。在已有的可信父目录下指定新目录，含空格时加引号。复核时从同一工作目录运行，或改用指向同一结果的绝对路径。RC143 的旧版 E57 工具仍需用绝对路径新建裁剪。保留 E57 原文件名、PTX 原导入路径和工作 PLY 原文件名。在私有本地目录使用原件和未编辑整站 PLY，凭独立保管的两个 SHA-256 和从 1 开始的站号核验。

先 `export` 到新 JSONL，另存 `receiptSha256`，再 `verify`。新建裁剪时明确指定绑定该 PLY 的已保存删点记录及其摘要，或选择完全不应用删点。保管 `lineageSha256` 和全部参数，原样复核。旧裁剪无法据此补证。工具不读工程或未保存编辑，不改变默认导入与裁剪。

### English

Build each Linux tool separately. Default builds cover complete stations only. Enable the corresponding option for new crops. For `--bundle`, name a new directory under an existing trusted parent. Absolute and working-directory-relative paths both work. Quote paths containing spaces. Run verification from the same working directory or use the absolute path to the same bundle. RC143 E57 users still need an absolute path to create a crop. Keep the original E57 basename, PTX import path and PLY basename. Use a private local directory, two independently retained SHA-256 pins, the 1-based station number and the unedited full station PLY.

Export a new station JSONL, retain `receiptSha256` separately and verify it. Explicitly choose a saved deletion record bound to that PLY and its digest, or no edits. Retain `lineageSha256` separately and replay the exact selection. A historical crop alone cannot establish its provenance. No project or live edits are read. Desktop import and crop stay unchanged.

### 日本語

Linux 上で別々にビルドします。既定はスキャン全体のみです。新規の切り抜きには上記の対応するオプションを有効にします。`--bundle` には、既存の信頼できる親ディレクトリの下に新しい名前を指定します。絶対パスと作業ディレクトリからの相対パスが使えます。空白を含むパスは引用符で囲みます。照合時は同じ作業ディレクトリから実行するか、同じ出力先を絶対パスで指定してください。RC143 の E57 で新規作成する場合は引き続き絶対パスが必要です。E57 と作業用 PLY の元のファイル名、PTX の元のパスを維持します。非公開のローカルディレクトリで、未編集のスキャン全体の PLY、別途保管した両ファイルの SHA-256、1 始まりのスキャン番号を指定します。

新しい JSONL を出力し、`receiptSha256` を別途保管して照合します。対応する保存済み削除記録とそのハッシュ、または削除なしのどちらかを明示します。`lineageSha256` と全引数を保管して再照合します。過去の切り抜きだけから来歴は証明できません。プロジェクトや未保存の編集は読み込まず、通常のインポートや切り抜きも変更しません。

### Bash · Linux

`TOOL` = executable path · `FORMAT_FLAG` = `--e57` or `--ptx` · `BOUNDS` = `xmin,ymin,zmin,xmax,ymax,zmax` · `GRID` = `nx,ny,nz`

```bash
set -eu
umask 077
station=("$FORMAT_FLAG" "$SOURCE" --source-sha256 "$SOURCE_SHA" --station "$STATION"
         --ply "$PLY" --ply-sha256 "$PLY_SHA" --receipt "$RECEIPT")
"$TOOL" export "${station[@]}"
"$TOOL" verify "${station[@]}"
```

`RECEIPT_SHA` ← `receiptSha256` · `BUNDLE` = 新目录 / new directory / 新規ディレクトリ · `BUNDLE="測定 数据/結果 01"`

二选一 / Choose exactly one / いずれか一方を選択

```bash
policy=(--edits "$EDITS" --edits-sha256 "$EDITS_SHA")
```

或 / or / または

`--no-edits` 将包含工程中可能已删或隐藏的点。All original points remain eligible, including hidden or deleted vertices. 非表示または削除した点も対象です。

```bash
policy=(--no-edits)
```

```bash
crop=("${station[@]}" --receipt-sha256 "$RECEIPT_SHA" --bounds "$BOUNDS" --grid "$GRID"
      "${policy[@]}" --bundle "$BUNDLE")
"$TOOL" crop-create "${crop[@]}"
```

`LINEAGE_SHA` ← `lineageSha256`

```bash
"$TOOL" crop-verify "${crop[@]}" --lineage-sha256 "$LINEAGE_SHA"
```

### RC143 · Linux CPU

| 检查 / Check / 確認 | E57 | PTX |
|---|---:|---:|
| CTest | 3/3 | 3/3 |
| 旧版整站字节 / Station bytes / 旧版との一致 | RC136 ✓ | RC140 ✓ |
| 公开样例保留点 / Kept sample points / 抽出点数 | 4,657 | 1,180 |
| Windows · GUI · GPU · 物理精度 / Physical accuracy / 実測精度 | 未验 / Untested / 未検証 | 未验 / Untested / 未検証 |

[Pump © Copyright 2008, Carnahan-Proctor and Cross, Inc.](https://e57-3d-imgfmt.sourceforge.net/data.html) · §§ 5, 7, 17 · E57 为生成的三回波测试样例 / generated three-return E57 fixture / E57 は生成された 3 リターンのテストデータ。
