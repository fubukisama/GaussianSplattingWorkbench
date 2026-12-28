# XYZ / CSV point clouds · 文本点云 · テキスト点群

## 简体中文

**文件 → 导入模型**或拖放 `.xyz`、`.csv`。工作台导出的标准 CSV（`x,y,z,red,green,blue`）及现有六列 XYZ（空白分隔的 X Y Z R G B，颜色为 0–255 整数）可直接导回，无需再次指定列。无表头文件不带来源标识，其他软件恰好写出相同六列形状时也遵循这个约定。要更改它，请选择 **文件 → 导入文本点云（自选列）**；这个入口始终显示预览。

外部文件可以自动识别或手动选择逗号、分号、制表符、空白分隔；可调整表头与前置行数。预览最多 20 行，左侧是原文件行号。X、Y、Z 必选且各占一列，RGB 三列一起选择或全部省略，强度可独立选择。RGB 可选 8 位整数、16 位整数或 0–1 归一化。未选列不写进工程，不覆盖源文件。

每行一个点，使用 UTF-8（可有 BOM）、小数点或科学记数法；CSV 支持双引号、嵌入的分隔符和转义双引号。空行、以 `#` 或 `//` 开头的注释可跳过；不支持跨行引用单元格或带千位分隔符的数字。坐标必须是有限值。颜色和强度可用空字段、`NA`、`N/A`、`NULL`、`NaN` 或 `-` 表示缺测，数值 0 不是缺测。RGB 缺分量时用中性灰显示并保存有效标志。单行上限 256 KiB，最多 256 列。选列错误、坏行、取消或读取期间文件变化均不发布部分点云。

工作副本使用双精度坐标，另存原始颜色分量与强度、有效标志，工程保留列映射。选中含强度的点云，可切换 **按强度显示点云**：同一文件的有效强度显示为黑到白、缺测单独显示为紫色；不会改写原值。普通与分页显示共用这一规则。文本未声明的物理单位与坐标系仍是未知，不自动配准。标准 XYZ/CSV 导出格式未改动，仍只写坐标与 8 位 RGB；如需交换或归档原始强度，请保存工程或使用保留源属性的 PLY 导出。

**核对强度列。** `gsw_point_intensity_code` 和 `gsw_e57_intensity_code` 是显示码，自动选列会忽略它们。若另有 `intensity_valid` 或 `e57_intensity_valid`，强度列会留空供手选。文本导入不会自动套用独立标志列。请保留原件，在副本中按来源定义把无效读数标为 `NA`，保留有效的 0，再选原始强度列。旧工程沿用已保存的选列。

新导入时，只有实际表头中所选 X、Y、Z 列的轴名均匹配且都标注同一种小写单位（`m`、`cm` 或 `mm`），才将该单位写入工作 PLY，例如 `X[mm],Y[mm],Z[mm]` 或 `X(m) Y(m) Z(m)`。数值不换算。仅有注释、标注不全、混用单位或轴名不匹配时，单位仍未知。已有工程不变。

## English

Use **File → Import Model** or drop a text cloud. The existing Workbench CSV header and six-column whitespace XYZ convention (X Y Z R G B, integer colors 0–255) import directly. Headerless files cannot identify their producer. **File → Import Text Point Cloud (Map Columns)** always lets you override the interpretation. Choose the delimiter, header, skipped lines, three coordinate columns, optional complete RGB triplet and optional intensity. The preview shows original line numbers. Numeric color encodings are 8-bit, 16-bit or normalized floats. Blank or named missing measurements remain distinct from zero.

UTF-8/BOM, dot decimals, scientific notation, single-line quoted CSV fields and doubled quotes are supported. A failed/cancelled import publishes no partial layer. No CRS or unit is guessed. Portable projects retain the mapped double coordinates, source color components, raw intensity, validity and display mode; unassigned columns are not copied. Text exports still carry only XYZ and 8-bit RGB. Use the project or source-property PLY to retain intensity.

**Check the intensity column.** Automatic mapping ignores the display codes `gsw_point_intensity_code` and `gsw_e57_intensity_code`. With `intensity_valid` or `e57_intensity_valid`, it leaves intensity unselected for review. Text import does not apply a separate validity column. Keep the original and mark invalid readings as `NA` in a copy according to the source convention. Retain valid zeros, then select the raw intensity column. Existing projects keep their saved mapping.

For new imports, the working PLY retains a length unit only when the three mapped axis names match and all three header cells specify the same lowercase `m`, `cm` or `mm`, as in `X[mm],Y[mm],Z[mm]` or `X(m) Y(m) Z(m)`. Source values do not change. Comments alone, missing or mixed units, and mismatched axis names leave units unknown. Existing projects are unchanged.

## 日本語

「ファイル → モデルをインポート」またはドラッグ＆ドロップで XYZ/CSV を開けます。ワークベンチの標準 CSV と、空白区切りの 6 列 XYZ（X Y Z R G B、色は 0–255 の整数）は自動で読み戻します。ヘッダーのないファイルには出力元の識別情報がありません。異なる列順のファイルは「ファイル → テキスト点群をインポート（列を指定）」で必ず列の割り当てを確認できます。

区切り、ヘッダー、先頭の読み飛ばし行数と、X・Y・Z、任意の RGB・反射強度を指定します。色は 8 ビット、16 ビット、正規化値に対応します。元の強度・色成分、欠測フラグ、倍精度座標、表示設定はプロジェクトに保持し、無効な行や中止で一部だけを登録しません。反射強度の欠測は紫で示し、ゼロとは区別します。XYZ/CSV の既存の出力は座標と 8 ビット RGB のみです。反射強度の保存にはプロジェクトまたは元属性を保持する PLY を使用してください。

**強度列の確認。** 自動選択では表示コード `gsw_point_intensity_code` と `gsw_e57_intensity_code` を除外します。`intensity_valid` または `e57_intensity_valid` があれば、強度列は未選択になります。テキストの読み込みでは別列のフラグを自動適用しません。原本を保管し、コピー上で元の仕様に従って無効な値を `NA` に変更してください。有効な 0 はそのまま残し、元の強度列を選択してください。既存のプロジェクトの列指定は維持されます。

新規読み込み時、選択した X、Y、Z 列の軸名が一致し、3 列すべての見出しに同じ小文字の単位（`m`、`cm`、`mm`）がある場合のみ、作業用 PLY に単位を保持します。例は `X[mm],Y[mm],Z[mm]` や `X(m) Y(m) Z(m)` です。数値は変換しません。コメントのみ、単位の欠落や混在、軸名の不一致の場合は単位不明のままです。既存プロジェクトは変更しません。

The [CloudCompare ASCII adapter](../native/third_party/cloudcompare-ascii/README.gsw.md) records the exact reused upstream sources and license.
