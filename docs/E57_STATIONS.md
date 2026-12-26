# E57 scan stations / E57 多站扫描 / E57 スキャンステーション

## 简体中文

导入前可用[只读声明预检](E57_STATION_PREFLIGHT.zh-CN.md)核对逐站原始声明。实际有效点数需解码后查看。

通过「文件 → 导入模型」选择 `.e57`，或将文件拖入视口。工程树中每个扫描站都是独立点云，保留原名并可单独显隐；将鼠标停在站名上可查看原文件、位置（米）、方向四元数（w, x, y, z）及有效点数。站名相同也不会合并。站内点在双精度下从直角／球坐标转换到文件坐标；原始站位姿另行保存，重开工程不会再次应用。没有声明位姿时使用单位变换，并明确标注。不同文件不会自动配准或重投影。

选中有强度的站，在渲染工具栏、场景菜单或该站的右键菜单切换「按强度显示扫描站」。全文件共用实测有效强度范围，低值为黑、高值为白，常量使用中灰；缺测单独显示为紫色，有效零值不是缺测。开启或关闭不会更改原始 RGB 或传感器强度。没有 RGB 而有强度的站默认使用强度。大点云的分页预览也能切换，仍不直接编辑分页抽样点；使用[原始点云分块裁剪](SOURCE_CLOUD_CROP.md)可按文件坐标从完整扫描站提取新图层。

导入会生成站级 PLY 工作副本；有效坐标、原始强度、强度有效标志、已有的颜色通道和扫描站记录随可移动的 `.gsw` 工程保存。无效三维坐标不生成原点假点。取消或任一站解码失败时，整批不追加。原始 E57 不改写；本版不提供 E57 写回、全景照片、扫描网格拓扑或任意厂商扩展的无损转存，归档请保留原文件。不会改变 3DGS、2DGS 或网格训练输入。

导出保留源属性的 PLY 时，站点记录中的 `pointCount` 和 `validIntensityCount` 随删点结果更新，有效零强度计入统计。`sourcePointCount`、原始位姿和全文件强度范围保持不变。显式烘焙场景变换或换算单位后，`pointFrame` 标为 `scene`。原站位姿仅供追溯，不应再次应用。

重开工作台导出的站级二进制 PLY 时，若 `gsw_e57_station` 注释、点数与字段匹配，站号、原始位姿和强度开关会随图层恢复。只有强度而无 RGB 时默认按强度显示。保留自选的显隐和显示方式请保存 `.gsw`。缺少记录或记录与表头不符时按普通 PLY 打开。

LAS/LAZ 导出不保存 E57 站号或位姿。彩色站的三个通道须共用从 0 到 1、255 或 65535 的范围。8 位颜色值乘以 257，16 位值保持不变。旧副本没有范围记录时，请保留 PLY，或重新导入原始 E57。没有强度通道时写入 0。若保留的点有颜色或强度缺测，或强度无法用 16 位无符号整数表示，导出会停止。XYZ、CSV 和 GLB 不保留站号、位姿、原始强度或有效标记，缺色点使用占位色。

## English

Use the [read-only declaration check](E57_STATION_PREFLIGHT.zh-CN.md) to review stations before import. Valid point counts require decoding.

Use **File → Import Model** or drop an E57 file into the workspace. Every station is a distinct, independently visible point cloud. Its tooltip shows its name/source, position in metres, orientation (w, x, y, z) and valid counts. Cartesian and spherical samples are mapped into the file frame once, in double precision; the separate original pose survives project save/reopen. A missing pose is identified and treated as identity, not a registration. Imports are atomic and never rewrite the source.

**Show Scan Intensity** switches only the selected station's display in resident or paged views. Valid samples from the same file share a measured grayscale range; a constant range is mid-gray and missing intensity is purple, distinct from valid zero. Original measurements and colors remain in the working PLY. Portable projects retain the stations, poses and display settings without requiring the source E57. Keep the original archive for panoramas, scan grids or vendor extensions. E57 writing, cross-file registration and individual paged-point editing are not included; [full-source box cropping](SOURCE_CLOUD_CROP.md) can extract derived station layers in the existing file frame.

In source-property PLY exports, `pointCount` and `validIntensityCount` reflect the retained rows after deletions. Valid zero intensity counts. The original `sourcePointCount`, pose and file-wide intensity range remain available. Baking a scene transform or unit conversion marks `pointFrame` as `scene`. Do not reapply the source pose.

Reopen a binary station PLY from Workbench to restore the station number, source pose and intensity control. The `gsw_e57_station` comment must agree with the point count and fields. Otherwise the file opens as a regular PLY. Stations with intensity and no RGB default to intensity view. Save a `.gsw` project to keep your visibility and display choices.

LAS/LAZ export omits the E57 station number and pose. All three color channels must share a range from zero to 1, 255 or 65535. The exporter multiplies 8-bit values by 257 and preserves 16-bit values. For older copies without a recorded range, keep the PLY or reimport the original E57. An absent intensity channel becomes zero. Export stops if a retained sample has missing color or intensity, or if intensity cannot be represented as an unsigned 16-bit integer. XYZ, CSV and GLB omit the station number, pose, raw intensities and validity flags. Missing colors use a placeholder.

## 日本語

インポート前に[読み取り専用の事前確認](E57_STATION_PREFLIGHT.zh-CN.md)で各スキャンの宣言を確認できます。有効点数の集計には復号が必要です。

「ファイル → モデルをインポート」またはドラッグ＆ドロップで E57 を開きます。各スキャンステーションは個別の点群として表示・非表示を切り替えられます。ステーション名にポインターを置くと、位置（m）、姿勢（w, x, y, z）、有効点数を確認できます。直交座標・球座標を倍精度でファイル座標系へ一度だけ変換し、元の位置・姿勢は別に保持します。姿勢が未指定の場合は恒等変換を使用し、その旨を表示します。

「スキャンを反射強度で表示」は選択中のステーションの表示だけを切り替えます。ファイル内で共通の実測強度範囲を使用し、一定値は中間灰色、欠測は紫で示します。有効なゼロ値と欠測は区別し、元の RGB と反射強度は変更しません。ページング表示にも対応し、移動したプロジェクトでも設定を復元します。中止・失敗時は一部のステーションだけを取り込みません。元の E57 は変更されません。パノラマ画像、スキャングリッド、ベンダー拡張の保管には元ファイルを残してください。E57 の書き出しと自動位置合わせは対象外です。ステーション全体からの[元の点群の切り抜き・分割](SOURCE_CLOUD_CROP.md)には対応します。

元の属性を保つ PLY では、削除後に残った点数と有効な反射強度の件数を `pointCount` と `validIntensityCount` に記録します。有効なゼロ値も含みます。`sourcePointCount`、元の姿勢、ファイル全体の強度範囲は維持します。シーン変換や単位換算を適用すると `pointFrame` は `scene` になります。元の姿勢を再適用しないでください。

ワークベンチから出力したステーション別バイナリ PLY は、`gsw_e57_station` コメントの内容が点数やフィールドと一致すると、番号、元の位置と姿勢、反射強度の表示切り替えを復元します。記録がない場合や一致しない場合は通常の PLY として開きます。RGB がなく反射強度がある場合は、初期状態で反射強度を表示します。レイヤーの表示状態や表示方法は `.gsw` に保存してください。

LAS/LAZ には E57 のステーション番号と位置・姿勢を保存しません。RGB 各色の範囲は共通で、下限が 0、上限が 1、255、65535 のいずれかである必要があります。8 ビットの値は 257 倍し、16 ビットの値はそのまま保存します。範囲が記録されていない旧版のデータは PLY で保存するか、元の E57 を再度読み込んでください。反射強度のチャンネルがない場合は 0 を出力します。出力対象の点に色や反射強度の欠測がある場合、または反射強度を符号なし 16 ビット整数で表せない場合は出力を中止します。XYZ、CSV、GLB はステーション番号、位置・姿勢、元の反射強度、有効フラグを保持しません。色のない点には代替色を使用します。

## Implementation and fixtures

The [CloudCompare adapter and attribution](../native/third_party/cloudcompare-e57/README.gsw.md) identify the reused source and codec. The [independent two-station fixture](../native/tests/e57/README.md) and full Windows viewport tests check actual measured values, not merely names in the Open dialog.
