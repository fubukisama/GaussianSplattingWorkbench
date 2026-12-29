# E57 点记录追溯 · E57 record mapping · E57 記録の対応表

[新建裁剪追溯 · New crop provenance · 新規切り抜きの記録](CROP.md) — Linux `GSW_STRUCTURE_CROP=ON`, default OFF.

**简体中文**　单独编译的 Linux 命令，用原始 E57 和未经改动的整站工作 PLY 导出或复核一份本地 JSONL。用导入时独立留存的原件及 PLY 的 SHA-256，明确指定从 1 起算的站号。文件名和站点 GUID 不能代替来源证明。若没有可信摘要，保留旧资料，从核实过的原件重新导入，单独建立新记录。只有裁剪件时不能补回回波编号。

**English**　Build this Linux command separately. Give it an original E57, an unchanged full station PLY, their independently recorded SHA-256 values and a 1-based station number. Export a new local JSONL or verify an existing one. A filename or GUID cannot prove historical origin. If the trusted digests are missing, keep the old files and make a new record from a fresh, verified import. A crop alone cannot recover return IDs.

**日本語**　別途ビルドする Linux コマンドです。元の E57、未編集のスキャン全体の作業用 PLY、取り込み時に別途記録した両方の SHA-256、1 始まりのスキャン番号を指定します。新しい JSONL の出力と既存ファイルの照合ができます。ファイル名や GUID だけでは過去の出所を証明できません。信頼できるハッシュがない場合は旧資料を保存し、確認済みの原本から再度読み込んで新しい記録を作成してください。切り抜いたファイルだけからリターン番号を復元することはできません。

## 导出和复核 · Export and verify · 出力と照合

`E57` and `PLY` are explicit regular files. Keep the original E57 basename, which is part of the PLY header. Set `E57_SHA256` and `PLY_SHA256` from trusted records, `STATION` to the selected 1-based index, `RECEIPT` to a new local `.jsonl` path in a private existing directory, and `BUILD` to the directory built below. Both commands take the same inputs.

```bash
set -eu
umask 077
set -- --e57 "$E57" --source-sha256 "$E57_SHA256" --station "$STATION" \
       --ply "$PLY" --ply-sha256 "$PLY_SHA256" --receipt "$RECEIPT"
"$BUILD/gsw-e57-structure" export "$@"
"$BUILD/gsw-e57-structure" verify "$@"
```

| Exit | 简体中文 | English | 日本語 |
|---|---|---|---|
| 0 | 已新建或复核一致。另存标准输出中的完整回执摘要 | Created or matched. Keep the stdout receipt digest separately | 新規作成または照合一致。標準出力のハッシュは別途保管 |
| 2 | 查看错误码。核对原件、站号、完整 PLY 或更换新文件名 | Check the error code, hashes, station, full PLY and unused destination | エラーコード、原本、ハッシュ、スキャン番号、PLY 全体、出力先を確認 |
| 130 | 已取消。原件保留 | Cancelled. Inputs retained | キャンセル済み。原本は保持 |

`source_digest` / `ply_digest` / `inputs_changed` indicate an input mismatch. `station_ply_mismatch` means the PLY differs from the full station reproduced by the native reader, even if the supplied PLY digest matches. `receipt_mismatch` means the regenerated JSONL differs. `output_exists` or `publish_failed` requires an unused local path on a filesystem supporting hard links. Never edit a receipt to force a match.

## JSONL v1

* The first UTF-8 line contains `schema=gsw.e57_structure/1`, both file hashes, file and station GUIDs, `station1`, `columns` and the optional fields actually `present`. The tool does not follow any stored path.
* Each subsequent array follows the header order. `sourceRecord0` increments for every stored record in that station. `plyVertex0` counts valid vertices from zero and is null for skipped rows. `rowIndex`, `columnIndex`, `returnIndex`, `returnCount` and the selected Cartesian or spherical invalid state are exact stored integers, or null if absent. Use a parser with 64-bit integers. Zero is a real value. No inferred cells, grouping, numbering, sorting or deduplication.
* `status` is `kept`, `invalid` (a nonzero coordinate state), or `nonfinite` (the computed position is nonfinite). An invalid colour or intensity alone does not remove a vertex. Structural values on skipped records only describe the source. Their scientific meaning is not validated.
* The last object gives `records`, `vertices`, `invalid`, `nonfinite` and `rowsSha256` over the intervening array lines including each LF. The command returns the whole JSONL SHA-256 as `receiptSha256`. Verification regenerates the complete receipt against both files and compares hashes. Preserve the release, tool and matching library versions for strict byte replay.

## 适用范围 · Scope · 適用範囲

独立工具不读取工程路径或删点记录，不改变桌面导入、工作 PLY 或工程格式。只对原始完整站点建立对应关系。输出不含坐标、影像、点组或厂商扩展。JSONL 含标识和结构信息，应与扫描资料一样保密。

The native reader privately reimports **all stations** to reproduce the whole-file intensity range. It checks the entire station PLY digest and each retained XYZ in order. Reserve temporary space for one E57 snapshot, all station PLYs and one JSONL. Export stages next to the destination and publishes with a single no-replace hard link. Verify stages in the system temporary directory. Ctrl+C is cooperative up to the final publication check. A completed link can win a late race. Use quiescent inputs on a trusted local filesystem. Two byte-identical rows cannot reveal a past swap. This maps a supplied pair and cannot authenticate the original acquisition or old project history.

既定の読み込み、作業用 PLY、プロジェクト形式は変わりません。プロジェクト内の参照先や削除履歴をたどりません。座標、画像、点グループ、独自拡張は出力しません。全スキャンを再読込するため、一時領域に原本のコピー、全スキャンの PLY と対応表を置ける空き容量が必要です。識別子を含む JSONL は原本と同様に管理してください。

## Separate Linux CPU build

From the repository root, use a new build directory and local matching dependencies. The tested configuration used Qt Core 6.8.2, CMake 3.31.6, GCC 14.2, static libE57Format 3.5.0, Xerces-C 3.2.4 and Python 3.12.16 for tests. `SDK` is the development prefix containing `include` and `lib`, `CODEC` is the libE57Format source root and `CODEC_BUILD` contains its static archive and generated headers. No download or installation step is needed with these dependencies already available.

```bash
q=scripts/e57_provenance
lib="$SDK/lib/x86_64-linux-gnu"
export PATH="$SDK/bin:$PATH" LD_LIBRARY_PATH="$lib"
cmake -S "$q" -B "$BUILD" -DGSW_STRUCTURE_TESTS=ON \
  "-DQT_HEADERS=$SDK/include/x86_64-linux-gnu/qt6" \
  -DQT_CORE=/usr/lib/x86_64-linux-gnu/libQt6Core.so.6 \
  "-DCODEC_HEADERS=$CODEC/include" "-DCODEC_BUILD=$CODEC_BUILD" \
  "-DXERCES_LIB=$lib/libxerces-c.so"
cmake --build "$BUILD" --parallel 3
ctest --test-dir "$BUILD" --output-on-failure
```

The default standalone build omits tests. The desktop build does not include this command. See the [station contract](../../docs/E57_STATIONS.md), [acceptance report](../../docs/validation/rc136-structured-provenance-2026-12-29.zh-CN.md) and [aggregate results](../../docs/validation/rc136-structured-provenance-2026-12-29.json).
