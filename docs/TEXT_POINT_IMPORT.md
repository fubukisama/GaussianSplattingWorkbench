# XYZ / CSV point clouds · 文本点云 · テキスト点群

## Saved layer reference · 已保存图层标识 · 保存済みレイヤーの識別子

```sh
python scripts/export_text_point_attributes.py "FILE.gsw" --saved-layer KEY --output "NEW.csv"
```

**中文**　在已保存的单文件工程中打开当前文本图层。按 Ctrl+E，选“当前模型”和 XYZ 或 CSV，复制图层标识并关闭对话框。在含 `scripts` 的对应源码根目录（随附源码为 `source`）用 Python 3.11 或更新版本运行上方命令，替换工程路径、`KEY` 和新 CSV 路径。窗口内的“导出”仍只写坐标和显示色。未出现标识时，请核对未保存的工程更改、删点、原始属性映射和单位。需要保留新状态时，先核对资料，再自行另存为新的单文件工程。桌面不会替你保存或运行命令。

**English**　Open the saved single-file project with the desired text layer active. Press Ctrl+E, choose the current model and XYZ or CSV, copy the layer reference and close the dialog. From the matching source root containing `scripts` (`source` in the bundled sources), run the command above with Python 3.11+ and replace the project path, `KEY` and new CSV path. Export in the dialog still writes only coordinates and display colors. If no reference appears, check unsaved project changes, deletions, raw mapping and units. To keep a new state, verify the data and explicitly save a separate single-file copy. The dialog neither saves nor launches the command.

**日本語**　目的のテキストレイヤーがアクティブな保存済み単一ファイルプロジェクトで Ctrl+E を押します。現在のモデルと XYZ または CSV を選び、レイヤー識別子をコピーして画面を閉じます。対応するソースのルート（同梱時は `source`）で、プロジェクトのパス、`KEY`、新しい CSV のパスを置き換え、Python 3.11 以降で上のコマンドを実行します。画面のエクスポートでは従来どおり座標と表示色だけを出力します。識別子が表示されない場合は、未保存の変更、削除記録、元の属性の割り当て、単位を確認します。新しい状態を残す場合は、内容を確認して単一ファイルを別名保存してください。自動保存やコマンドの自動実行はありません。

- 标识只绑定工程保存版本与图层 ID。另存或重新保存后请重新复制。它不证明文件来源或最新状态。版本不符会拒绝，勿改用旧参数来忽略错误。历史快照仍须按下文明确指定资料。
- The reference pairs a saved revision with one layer ID. Copy it again after saving. It proves neither authenticity nor freshness. Resolve a version mismatch before continuing. Use the separate explicit workflow below for snapshots.
- 識別子は保存した版とレイヤー ID の組です。保存後は再度コピーしてください。真正性や最新版であることは保証しません。版が合わない場合は対象を確認し直します。履歴には下記の明示的なスナップショット手順を使います。

## Optional attribute CSV · 可选属性 CSV · 属性 CSV の出力

[Python CLI](../scripts/export_text_point_attributes.py) · [验证记录 / Checks / 検証](validation/rc78-attribute-text-export-2026-12-28.zh-CN.md)

```sh
python scripts/export_text_point_attributes.py "project.gsw" --list
python scripts/export_text_point_attributes.py "project.gsw" --layer-id "LAYER_ID" --output "attributes.csv"
```

**中文**　请先保存单文件工程，保留工程与原件。在源码根目录用 Python 3.11 以上版本运行第一条命令，核对候选图层，把第二条中的 `LAYER_ID` 换成准确的 `layer_id`。仅支持由 XYZ/CSV 导入并记录了原始颜色或强度的图层，工作 PLY 须明确声明 m、cm 或 mm。有颜色时还要能核对工程记录中的 RGB 上限。导出使用源坐标，忽略场景变换。普通桌面导出保持原样。

- 在已有目录选新 CSV 名。可加 `--cancel-file stop.flag`，创建该文件即可请求在提交前取消。重试时另选不存在的标志路径或省略此选项。
- 用“导入文本点云（自选列）”读回。按表头选择 X、Y、Z，若有颜色则选 `text_red`、`text_green`、`text_blue`，上限 1、255、65535 分别对应归一化、8 位、16 位。将 `text_color_valid` 选为颜色标志，`intensity` 为强度，`intensity_valid` 为强度标志。仅选择实际存在的列。**务必选好对应标志**，否则有限占位值可能被当作实测值。1 有效，0 无效，`NA` 表示缺测。
- `ply_index_0` 为选中图层工作 PLY 的零基索引，跳过已保存的删点。裁剪图层从自己的第 0 点起算。留存 CSV 和命令返回的图层 ID、PLY 哈希供核对，重导入不绑定旧索引。已遗失的源标志无法补回。

**颜色有效位与透明度**　`text_color_valid` 只表示 RGB 是否有效。文本导入器未保存 Alpha 透明度。需要 Alpha 时请保留原始表。未分配有效标志的旧工程按已保存记录导出，不能推断有限占位值是否代表缺测。

**English**　Save a portable project and retain the originals. Run the first command from the source root with Python 3.11 or later. Replace `LAYER_ID` with the exact `layer_id` of a listed candidate. Only saved XYZ/CSV layers with raw RGB or intensity, an explicit m, cm or mm unit in the working PLY and a recorded maximum for any RGB are eligible. Coordinates stay in the source frame. Desktop exports are unchanged. Choose a new CSV name in an existing directory. With `--cancel-file stop.flag`, create that file to request cancellation before publication.

In **Import Text Point Cloud (Map Columns)**, select XYZ and any available `text_red`, `text_green`, `text_blue` and `intensity`. RGB maxima 1, 255 and 65535 mean normalized, 8-bit and 16-bit. **Map both applicable flags** `text_color_valid` and `intensity_valid` to keep finite placeholders invalid. 1 means valid, 0 invalid and `NA` missing. Saved deletions are skipped. Keep the CSV and returned layer ID and PLY hash. `ply_index_0` indexes the selected PLY, starting at zero within each tile. Reimport creates new indices. Lost flags cannot be recovered.

**Color validity and opacity**　`text_color_valid` reports RGB validity. The text importer stores no alpha channel. Keep the original table if you need opacity. For an older import without a mapped validity flag, the saved interpretation is retained. A finite placeholder cannot be identified as missing from its value alone.

**日本語**　単一ファイルのプロジェクトを保存し、原本も保管します。ソースのルートで Python 3.11 以降を使い、最初のコマンドで候補を確認します。次に `LAYER_ID` を対象の `layer_id` に置き換えます。対象は XYZ/CSV から読み込んだ元の色または反射強度があり、作業用 PLY に m、cm、mm のいずれかが明記されたレイヤーです。色があれば RGB 上限の記録も必要です。元座標で出力し、通常のデスクトップ出力は変わりません。既存フォルダーに新しい CSV 名を指定します。`--cancel-file stop.flag` の指定時はそのファイルを作ると確定前の中止を要求できます。

「テキスト点群をインポート（列を指定）」で XYZ と存在する `text_red`、`text_green`、`text_blue`、`intensity` を選びます。RGB 上限 1、255、65535 はそれぞれ正規化、8 ビット、16 ビットです。代替値を誤って有効にしないよう、**対応する色フラグと強度フラグ**に `text_color_valid` と `intensity_valid` を指定します。1 は有効、0 は無効、`NA` は欠測です。保存済みの削除点は除外します。`ply_index_0` は対象の作業用 PLY 内で 0 から始まり、分割後は各タイル内の番号です。再読込で番号が振り直されるため、CSV とレイヤー ID、PLY ハッシュを保管してください。失われたフラグは復元できません。

**色の有効性と透明度**　`text_color_valid` は RGB の有効性を示します。テキスト読み込み時にアルファ値は保存されません。透明度が必要な場合は元の表を保管してください。有効フラグを割り当てていない既存のプロジェクトでは保存済みの判定を使います。有限の代替値だけから欠測かどうかは推定できません。

### Saved snapshot + selected PLY · 快照和指定 PLY · スナップショットと指定 PLY

[验证记录 / Checks / 検証](validation/rc79-linked-attribute-export-2026-12-28.zh-CN.md)

```sh
python scripts/export_text_point_attributes.py "survey.snapshot.json" --list
python scripts/export_text_point_attributes.py "survey.snapshot.json" --layer-id "LAYER_ID" --working-ply "points.ply" --output "snapshot.csv"
python scripts/export_text_point_attributes.py "edited.snapshot.json" --layer-id "LAYER_ID" --working-ply "points.ply" --point-edits "selected.bin" --output "retained.csv"
```

**中文**　这里导出的是**指定快照时的图层**。请使用可信备份里的原生 `*.snapshot.json`，通常位于工程数据目录的 `.gsw/history/`。先用第一条命令核对 `snapshot_id`、`snapshot_created_utc` 和 `layer_id`。将示例路径和 ID 换为实际值，以下两种导出命令选一条。

- `point_edit_key` 为 `null` 时用第二条。若显示摘要，用第三条，明确提供配套的 `.gsw/point-edits/<摘要>.bin`。缺少这份记录请停止。工作 PLY 可以移动或改名，必须与快照中该层的字节数和 SHA-256 相符。工具不会按记录里的旧路径查找文件。请保留回执和原件。
- 只有旧 JSON 清单或缺少快照摘要时，无法证明工作 PLY 的历史身份。请先备份清单、数据目录和关联资料，核实原件及删点状态。若只需要**当前已核实状态**，待任务结束后打开已核对的工程，选择 **文件 → 工程另存为…**，在原工作数据目录外选全新 `.gsw` 名，重新打开副本核对图层后使用上方单文件命令。另存不能补证过去的文件。无法确认来源时先找回可信备份。

**English**　This exports the **selected historical layer**. Use an original `*.snapshot.json` from a trusted backup, typically in `.gsw/history/` under the project data directory. Run the first command for that snapshot and verify the ID, UTC time and layer ID. Substitute your paths and ID. Use the second command for a null `point_edit_key`. Otherwise use the third and explicitly supply the matching `.gsw/point-edits/<key>.bin`. The PLY may move or change name but must match its recorded size and SHA-256. The tool never searches stored paths. Retain the receipt and originals.

A bare linked JSON manifest or snapshot without a PLY digest cannot establish past identity. Back up the manifest, data directory and linked sources. If the originals and deletion state are known and you want the **current state**, wait for jobs to finish. Open the verified project, use **File → Save Project As…** with a new `.gsw` name outside the working directory, reopen the copy and check the layers. Then use the single-file commands above. Saving a copy cannot prove historical identity. Recover a trusted backup if unsure.

**日本語**　出力対象は**指定したスナップショット時点のレイヤー**です。信頼できるバックアップ内の `*.snapshot.json`（通常はプロジェクトのデータフォルダー内の `.gsw/history/`）を指定し、最初のコマンドで ID、UTC 時刻、レイヤー ID を確認します。パスと ID を置き換え、`point_edit_key` が `null` なら 2 番目、それ以外は 3 番目のコマンドで対応する `.gsw/point-edits/<key>.bin` を明示します。移動や改名後も PLY のバイト数と SHA-256 が一致する必要があります。記録内のパスは探索しません。結果の JSON と原本を保管してください。

旧 JSON ファイルだけの場合や PLY ハッシュがない場合、過去のファイルの同一性は確認できません。プロジェクトファイル、データフォルダー、参照先をバックアップしてください。原本と削除状態を確認でき、**現在の状態**が必要な場合は、処理終了後に確認済みのプロジェクトを開き、「ファイル → 名前を付けてプロジェクトを保存…」で作業フォルダーの外に新しい `.gsw` を保存します。コピーを開き直してレイヤーを確認し、上記の単一ファイル用コマンドを使います。別名保存で過去の状態を証明することはできません。不明な場合は信頼できるバックアップを探してください。

## 简体中文

**文件 → 导入模型**或拖放 `.xyz`、`.csv`。工作台导出的标准 CSV（`x,y,z,red,green,blue`）及现有六列 XYZ（空白分隔的 X Y Z R G B，颜色为 0–255 整数）可直接导回，无需再次指定列。无表头文件不带来源标识，其他软件恰好写出相同六列形状时也遵循这个约定。要更改它，请选择 **文件 → 导入文本点云（自选列）**；这个入口始终显示预览。

外部文件可以自动识别或手动选择逗号、分号、制表符、空白分隔；可调整表头与前置行数。预览最多 20 行，左侧是原文件行号。X、Y、Z 必选且各占一列，RGB 三列一起选择或全部省略，强度可独立选择。RGB 可选 8 位整数、16 位整数或 0–1 归一化。未选列不写进工程，不覆盖源文件。

每行一个点，使用 UTF-8（可有 BOM）、小数点或科学记数法；CSV 支持双引号、嵌入的分隔符和转义双引号。空行、以 `#` 或 `//` 开头的注释可跳过；不支持跨行引用单元格或带千位分隔符的数字。坐标必须是有限值。颜色和强度可用空字段、`NA`、`N/A`、`NULL`、`NaN` 或 `-` 表示缺测，数值 0 不是缺测。RGB 缺分量时用中性灰显示并保存有效标志。单行上限 256 KiB，最多 256 列。选列错误、坏行、取消或读取期间文件变化均不发布部分点云。

工作副本使用双精度坐标，另存原始颜色分量与强度、有效标志，工程保留列映射。选中含强度的点云，可切换 **按强度显示点云**：同一文件的有效强度显示为黑到白、缺测单独显示为紫色；不会改写原值。普通与分页显示共用这一规则。文本未声明的物理单位与坐标系仍是未知，不自动配准。标准 XYZ/CSV 导出格式未改动，仍只写坐标与 8 位 RGB；如需交换或归档原始强度，请保存工程或使用保留源属性的 PLY 导出。

**强度标志默认不选。** 自动选列会忽略显示码 `gsw_point_intensity_code`、`gsw_e57_intensity_code`。看见 `intensity_valid` 或 `e57_intensity_valid` 时，强度留空供手选。只有来源明确规定 `1` 有效、`0` 无效时，才在“导入文本点云（自选列）”中分别选取“强度”和“强度标志”两列。若约定不同或不明确，请先核查来源，勿直接套用。原件与旧工程不会被修改。

标志 `1` 要求有限的强度值，有效的 0 照常统计。标志 `0` 保留点和有限的原始占位值，写入无效位和显示码 0，不参与强度统计。此时也可使用 `NA` 等既有缺测标记。标志只接受去除首尾空白后的 `0` 或 `1`。空标志、`1.0`、未知值、列冲突或标为有效却缺测均会中止导入。未选标志列时沿用原有规则，有限数值均按有效强度处理。

**颜色标志默认不选。** 仅在来源明确规定 `1` 有效、`0` 无效时，选齐 R、G、B 并单独选择“颜色标志”列。同一列不能再用作坐标、颜色分量、强度或强度标志。无表头的第七列若为颜色标志，请先清除该列的强度建议。标志去除首尾空白后只接受 `0` 或 `1`。`1` 要求三个分量完整且符合所选范围，黑色 `0,0,0` 有效。`0` 保留点及原始分量，允许已有缺测标记，显示为中性灰且不计入有效颜色数。两种标志下数值分量都须符合所选 RGB 编码。请用保留源属性的 PLY 或工程保存有效位，普通文本导出只带显示色。

新导入时，只有实际表头中所选 X、Y、Z 列的轴名均匹配且都标注同一种小写单位（`m`、`cm` 或 `mm`），才将该单位写入工作 PLY，例如 `X[mm],Y[mm],Z[mm]` 或 `X(m) Y(m) Z(m)`。数值不换算。仅有注释、标注不全、混用单位或轴名不匹配时，单位仍未知。已有工程不变。

## English

Use **File → Import Model** or drop a text cloud. The existing Workbench CSV header and six-column whitespace XYZ convention (X Y Z R G B, integer colors 0–255) import directly. Headerless files cannot identify their producer. **File → Import Text Point Cloud (Map Columns)** always lets you override the interpretation. Choose the delimiter, header, skipped lines, three coordinate columns, optional complete RGB triplet and optional intensity. The preview shows original line numbers. Numeric color encodings are 8-bit, 16-bit or normalized floats. Blank or named missing measurements remain distinct from zero.

UTF-8/BOM, dot decimals, scientific notation, single-line quoted CSV fields and doubled quotes are supported. A failed/cancelled import publishes no partial layer. No CRS or unit is guessed. Portable projects retain the mapped double coordinates, source color components, raw intensity, validity and display mode; unassigned columns are not copied. Standard desktop text exports still carry only XYZ and 8-bit RGB. Use the project or source-property PLY to retain intensity.

**The intensity flag is off by default.** Automatic mapping ignores the display codes `gsw_point_intensity_code` and `gsw_e57_intensity_code`. With `intensity_valid` or `e57_intensity_valid`, intensity remains unselected for review. Only when the source defines `1` as valid and `0` as invalid, use **Import Text Point Cloud (Map Columns)** and select distinct **Intensity** and **Intensity flag** columns. Check the source first if the convention differs or is unclear. Original files and saved projects stay unchanged.

A flag of `1` requires a finite reading. A valid zero counts. A flag of `0` keeps the point and any finite raw placeholder, writes validity and display code zero, and excludes the reading from statistics. Existing missing markers such as `NA` are also allowed with `0`. Only `0` and `1` are accepted after trimming whitespace. Blank flags, `1.0`, unknown tokens, reused columns or missing readings marked valid stop the import. Without a flag column, all finite readings count as before.

**The color flag is off by default.** Only when the source defines `1` as valid and `0` as invalid, choose R, G and B and a distinct **Color flag** column. Do not reuse the column for any other field. If the seventh column of a headerless file is a color flag, clear its intensity suggestion first. Only `0` and `1` are accepted after trimming whitespace. A flag of `1` requires three complete, in-range components. Black `0,0,0` is valid. A flag of `0` retains the point and raw components, allows existing missing markers, displays neutral gray and excludes the point from valid color counts. Numeric components must match the selected RGB encoding in both cases. Use a project or source-property PLY to preserve validity. Ordinary text export saves display colors only.

For new imports, the working PLY retains a length unit only when the three mapped axis names match and all three header cells specify the same lowercase `m`, `cm` or `mm`, as in `X[mm],Y[mm],Z[mm]` or `X(m) Y(m) Z(m)`. Source values do not change. Comments alone, missing or mixed units, and mismatched axis names leave units unknown. Existing projects are unchanged.

## 日本語

「ファイル → モデルをインポート」またはドラッグ＆ドロップで XYZ/CSV を開けます。ワークベンチの標準 CSV と、空白区切りの 6 列 XYZ（X Y Z R G B、色は 0–255 の整数）は自動で読み戻します。ヘッダーのないファイルには出力元の識別情報がありません。異なる列順のファイルは「ファイル → テキスト点群をインポート（列を指定）」で必ず列の割り当てを確認できます。

区切り、ヘッダー、先頭の読み飛ばし行数と、X・Y・Z、任意の RGB・反射強度を指定します。色は 8 ビット、16 ビット、正規化値に対応します。元の強度・色成分、欠測フラグ、倍精度座標、表示設定はプロジェクトに保持し、無効な行や中止で一部だけを登録しません。反射強度の欠測は紫で示し、ゼロとは区別します。XYZ/CSV の既存の出力は座標と 8 ビット RGB のみです。反射強度の保存にはプロジェクトまたは元属性を保持する PLY を使用してください。

**強度フラグの初期設定は未選択です。** 自動選択では表示コード `gsw_point_intensity_code` と `gsw_e57_intensity_code` を除外します。`intensity_valid` または `e57_intensity_valid` があれば、強度列は未選択になります。元データで `1` が有効、`0` が無効と定義されている場合のみ、「テキスト点群をインポート（列を指定）」で「反射強度」と「強度フラグ」に別々の列を指定します。規則が異なる場合や不明な場合は先に元データの仕様を確認してください。原本と既存のプロジェクトは変更しません。

`1` には有限の強度値が必要です。有効な 0 は集計に含めます。`0` では点と有限の代替値を保持し、有効フラグと表示コードを 0 にして集計から除外します。`NA` などの欠測記号も `0` の場合は使用できます。前後の空白を取り除いた後の `0` または `1` のみ受け付けます。空欄、`1.0`、未知の記号、列の重複、有効と指定された値の欠測があると読み込みを中止します。フラグを選択しない場合、従来どおり有限の強度値はすべて有効です。

**色フラグの初期設定は未選択です。** 元データで `1` が有効、`0` が無効と定義されている場合のみ、R、G、B の 3 列に加えて、他の項目と重複しない「色フラグ」列を選択してください。見出しのないファイルの 7 列目を色フラグに使う場合は、先にその列の強度指定を解除します。前後の空白を除いた `0` と `1` のみ受け付けます。`1` は 3 成分がすべて必要で、黒 `0,0,0` も有効です。`0` では点と元の成分を保持し、既存の欠測記号も許容します。表示はグレーになり、有効な色の数には含みません。どちらの場合も数値は選択した RGB 形式の範囲内に限ります。通常のテキスト出力は表示色のみを保存します。有効フラグの保持にはプロジェクトまたは元の属性を保つ PLY を使用してください。

新規読み込み時、選択した X、Y、Z 列の軸名が一致し、3 列すべての見出しに同じ小文字の単位（`m`、`cm`、`mm`）がある場合のみ、作業用 PLY に単位を保持します。例は `X[mm],Y[mm],Z[mm]` や `X(m) Y(m) Z(m)` です。数値は変換しません。コメントのみ、単位の欠落や混在、軸名の不一致の場合は単位不明のままです。既存プロジェクトは変更しません。

The [CloudCompare ASCII adapter](../native/third_party/cloudcompare-ascii/README.gsw.md) records the exact reused upstream sources and license.
