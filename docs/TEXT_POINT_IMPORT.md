# XYZ / CSV point clouds · 文本点云 · テキスト点群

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

UTF-8/BOM, dot decimals, scientific notation, single-line quoted CSV fields and doubled quotes are supported. A failed/cancelled import publishes no partial layer. No CRS or unit is guessed. Portable projects retain the mapped double coordinates, source color components, raw intensity, validity and display mode; unassigned columns are not copied. Text exports still carry only XYZ and 8-bit RGB. Use the project or source-property PLY to retain intensity.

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
