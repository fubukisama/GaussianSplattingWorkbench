# E57 scan stations / E57 多站扫描 / E57 スキャンステーション

## 简体中文

通过「文件 → 导入模型」选择 `.e57`，或将文件拖入视口。工程树中每个扫描站都是独立点云，保留原名并可单独显隐；将鼠标停在站名上可查看原文件、位置（米）、方向四元数（w, x, y, z）及有效点数。站名相同也不会合并。站内点在双精度下从直角／球坐标转换到文件坐标；原始站位姿另行保存，重开工程不会再次应用。没有声明位姿时使用单位变换，并明确标注。不同文件不会自动配准或重投影。

选中有强度的站，在渲染工具栏、场景菜单或该站的右键菜单切换「按强度显示扫描站」。全文件共用实测有效强度范围，低值为黑、高值为白，常量使用中灰；缺测单独显示为紫色，有效零值不是缺测。开启或关闭不会更改原始 RGB 或传感器强度。没有 RGB 而有强度的站默认使用强度。大点云的分页预览也能切换，仍不直接编辑分页抽样点；使用[原始点云分块裁剪](SOURCE_CLOUD_CROP.md)可按文件坐标从完整扫描站提取新图层。

导入会生成站级 PLY 工作副本；有效坐标、原始强度、强度有效标志、已有的颜色通道和扫描站记录随可移动的 `.gsw` 工程保存。无效三维坐标不生成原点假点。取消或任一站解码失败时，整批不追加。原始 E57 不改写；本版不提供 E57 写回、全景照片、扫描网格拓扑或任意厂商扩展的无损转存，归档请保留原文件。不会改变 3DGS、2DGS 或网格训练输入。

导出保留源属性的 PLY 时，站点记录中的 `pointCount` 和 `validIntensityCount` 随删点结果更新，有效零强度计入统计。`sourcePointCount`、原始位姿和全文件强度范围保持不变。显式烘焙场景变换或换算单位后，`pointFrame` 标为 `scene`。原站位姿仅供追溯，不应再次应用。

## English

Use **File → Import Model** or drop an E57 file into the workspace. Every station is a distinct, independently visible point cloud. Its tooltip shows its name/source, position in metres, orientation (w, x, y, z) and valid counts. Cartesian and spherical samples are mapped into the file frame once, in double precision; the separate original pose survives project save/reopen. A missing pose is identified and treated as identity, not a registration. Imports are atomic and never rewrite the source.

**Show Scan Intensity** switches only the selected station's display in resident or paged views. Valid samples from the same file share a measured grayscale range; a constant range is mid-gray and missing intensity is purple, distinct from valid zero. Original measurements and colors remain in the working PLY. Portable projects retain the stations, poses and display settings without requiring the source E57. Keep the original archive for panoramas, scan grids or vendor extensions. E57 writing, cross-file registration and individual paged-point editing are not included; [full-source box cropping](SOURCE_CLOUD_CROP.md) can extract derived station layers in the existing file frame.

In source-property PLY exports, `pointCount` and `validIntensityCount` reflect the retained rows after deletions. Valid zero intensity counts. The original `sourcePointCount`, pose and file-wide intensity range remain available. Baking a scene transform or unit conversion marks `pointFrame` as `scene`. Do not reapply the source pose.

## 日本語

「ファイル → モデルをインポート」またはドラッグ＆ドロップで E57 を開きます。各スキャンステーションは個別の点群として表示・非表示を切り替えられます。ステーション名にポインターを置くと、位置（m）、姿勢（w, x, y, z）、有効点数を確認できます。直交座標・球座標を倍精度でファイル座標系へ一度だけ変換し、元の位置・姿勢は別に保持します。姿勢が未指定の場合は恒等変換を使用し、その旨を表示します。

「スキャンを反射強度で表示」は選択中のステーションの表示だけを切り替えます。ファイル内で共通の実測強度範囲を使用し、一定値は中間灰色、欠測は紫で示します。有効なゼロ値と欠測は区別し、元の RGB と反射強度は変更しません。ページング表示にも対応し、移動したプロジェクトでも設定を復元します。中止・失敗時は一部のステーションだけを取り込みません。元の E57 は変更されません。パノラマ画像、スキャングリッド、ベンダー拡張の保管には元ファイルを残してください。E57 の書き出しと自動位置合わせは対象外です。ステーション全体からの[元の点群の切り抜き・分割](SOURCE_CLOUD_CROP.md)には対応します。

元の属性を保つ PLY では、削除後に残った点数と有効な反射強度の件数を `pointCount` と `validIntensityCount` に記録します。有効なゼロ値も含みます。`sourcePointCount`、元の姿勢、ファイル全体の強度範囲は維持します。シーン変換や単位換算を適用すると `pointFrame` は `scene` になります。元の姿勢を再適用しないでください。

## Implementation and fixtures

The [CloudCompare adapter and attribution](../native/third_party/cloudcompare-e57/README.gsw.md) identify the reused source and codec. The [independent two-station fixture](../native/tests/e57/README.md) and full Windows viewport tests check actual measured values, not merely names in the Open dialog.
