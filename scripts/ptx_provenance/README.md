# gsw-ptx-structure

[可选新建裁剪与复核 · Optional new crop bundles · 新規切り抜きと照合](CROP.md) · Linux · `GSW_PTX_CROP=OFF`

[验收与边界](../../docs/validation/rc140-ptx-structure-2026-12-29.zh-CN.md) · [Cyclone PTX](../../docs/PTX_SCANS.md)

## 简体中文

仅在明确使用米制 Cyclone ASCII 的前提下，为一个未编辑的完整站生成或核对本地 JSONL 回执。原 PTX 必须仍在导入时的规范路径。准备在导入时独立保存的 PTX 和整站工作 PLY 两份 SHA-256，以及从 1 开始的站号。没有可信摘要时先保留原件，另行核对来源。不要把当前待查文件算出的摘要当作旧身份凭据。

每个原始格对应一行，含无回波位置。有效点保留原文件序号，强度 0 有效。七列全零 RGB 的几何仍有效，按既有约定记为缺色。行列遍历方向和回波编号未知。仅写新文件。失败时保留原件，检查摘要、站号及原路径后重试。旧工程、裁剪、坐标变换或重新排序的 PLY 不能用本工具恢复历史。

## English

Use the original metre-based Cyclone ASCII PTX at its original canonical path, its one-based station number and the complete, unedited native work PLY. Supply two SHA-256 pins retained independently at import. Hashing today's unknown files alone cannot establish their earlier identity. Keep the originals and check provenance first if the pins are missing.

One row per source slot includes holes. A valid point may have zero intensity or all-zero RGB. The seven-field profile treats all-zero RGB as absent color. File order is known, grid traversal and return numbers are unknown. Export only to a fresh name. On failure check the pins, station and original path before retrying. This tool cannot restore history from older projects, cropped, transformed or reordered PLYs.

## 日本語

メートル単位の Cyclone ASCII PTX を、インポート時の元のパスで使用します。1 から始まるスキャン番号、未編集のスキャン全体の作業用 PLY、取り込み時に別途保管した両ファイルの SHA-256 が必要です。現在のファイルから得たハッシュだけでは過去の同一性は確認できません。記録がない場合は原本を保管して出所を確認してください。

欠測を含め、元の格子の各位置を 1 行に記録します。強度 0 は有効です。7 列の RGB がすべて 0 の点は有効な形状として残り、色は欠測扱いです。行列の走査順序とリターン番号は不明です。新しい名前にのみ出力します。失敗時はハッシュ、番号、元のパスを確認して再試行してください。旧プロジェクト、切り抜き後、座標変換後、並べ替え後の PLY から履歴を復元することはできません。

## Linux · C++20 · CMake 3.24+ · Qt 6 Core

```sh
cmake -S scripts/ptx_provenance -B build-ptx -DCMAKE_BUILD_TYPE=Release
cmake --build build-ptx --target gsw-ptx-structure
build-ptx/gsw-ptx-structure --help
```

`PTX`, `SOURCE_SHA`, `STATION`, `PLY`, `PLY_SHA`, `RECEIPT` → 原 PTX、可信摘要、站号、整站 PLY、可信摘要、新 JSONL 路径 / original PTX, trusted pin, station, work PLY, trusted pin, new JSONL path / 元の PTX、保管したハッシュ、スキャン番号、作業用 PLY、保管したハッシュ、新しい JSONL のパス。

```sh
build-ptx/gsw-ptx-structure export \
  --ptx "$PTX" --source-sha256 "$SOURCE_SHA" --station "$STATION" \
  --ply "$PLY" --ply-sha256 "$PLY_SHA" --receipt "$RECEIPT"
build-ptx/gsw-ptx-structure verify \
  --ptx "$PTX" --source-sha256 "$SOURCE_SHA" --station "$STATION" \
  --ply "$PLY" --ply-sha256 "$PLY_SHA" --receipt "$RECEIPT"
```

- `0` 成功 / success / 成功 · `2` 拒绝或读写失败 / rejected or I/O failure / 拒否または入出力エラー · `130` 取消 / cancelled / キャンセル。
- 使用受信任的私有本地目录，勿并发修改原件。临时空间需容纳 PTX、所有站的工作 PLY 及回执。导出需要支持硬链接的文件系统。
- Use a trusted, private local directory and keep inputs quiescent. Budget scratch space for a PTX copy, all station PLYs and the receipt. Export requires hard links.
- 信頼できる非公開のローカルディレクトリで実行し、入力は同時に変更しないでください。PTX のコピー、全スキャンの PLY と記録用の一時領域が必要です。出力先はハードリンク対応が必要です。

### `gsw.ptx_structure/1` · JSONL

The first object binds the two file hashes, station, source field count, grid dimensions, first data line and column names. For every slot in file order, `sourceRecord0` starts at 0 **within the station**. Add it to `firstRecordLine1` for the physical line. It equals native `ptx_cell` for every kept vertex. `plyVertex0` is the dense zero-based record number or null for a local-zero `no_return`. The header leaves row/column indices null. Per-slot `returnIndex` and `returnCount` are always null. `intensityZero` and `rgbZero` apply to kept observations only. `rgbZero` is null for four-field stations. The last object counts slots and hashes the exact row bytes including LF. The complete receipt digest appears on stdout. Row hashes alone cannot distinguish stations with identical patterns. Use `verify` with both original pins.
