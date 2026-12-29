# Full-resolution crop and tiling / 原始点云分块裁剪 / 元の点群の切り抜き・分割

## 简体中文

选择一个普通点云，在**场景 → 原始点云分块裁剪…**中输入源文件坐标系的 XYZ 最小/最大值。视口中的高亮线框只用于预览，分页、缩放、颜色和可见点过滤不会决定输出哪些点。可使用已导入的 E57 扫描站、XYZ/CSV 工作点云、普通标量 PLY 或受支持的 LAS/LAZ。不会应用场景变换、重新投影或覆盖原件。

各轴分块数均为 1 时提取一个框，也可保留框外；设置其他分块数可按规则网格输出。外边界包括最小和最大面；内部共享面分给较高索引块。相同坐标的不同原始记录不会合并。空块不输出，总网格至多 4096 块。已删除的原始行始终排除。可选择添加为新图层（只显示首块；其余可从工程树打开），或导出到**尚不存在的新目录**。项目保存为单文件后，移动工程和移走外部源文件不会丢失裁剪结果。

**裁剪后核对同一个点。** 新增工程图层时，每一块都以自身的包围盒中心为旋转和缩放中心。软件会调整各块的平移量，使保留点在场景中的位置与父层一致。平移数值可以不同。坐标报告中的中心与尺寸仍按源文件坐标计算。若要将放置写入支持的导出文件，请显式选择应用变换并核对场景单位。另存裁剪目录和下方批处理命令始终保留源坐标。旧工程不会自动修正。若发现旧分块错位，请保留原工程，在副本中从已核实的父层重新裁剪。

普通标量 PLY 保留原始顺序、坐标和所有标量字段；LAS/LAZ 从项目的原始测量快照读取，保留点格式、整数 XYZ、比例/偏移、颜色、强度、分类、回波、GPS 时间及受支持的投影记录。LAS 按原格式及压缩方式写出，重新统计块头；原文件不变。网格、高斯、未知扩展或绑定至旧几何的相机尺度/质量侧车不冒充可无损切分的普通点云。

## English

**Scene → Crop and Tile Source Point Cloud…** clips the active survey in its source-file frame. The box and displayed count are a preview, not the input. Use one cell per axis for a single closed box or its complement. Multiple cells make disjoint tiles; internal boundary points belong to the higher-index cell, while the outer maximum is included. Equal positions keep their separate original records. The limit is 4096 cells; empty cells create no layers. Existing point deletions remain excluded.

Add derived layers to the project (only the first tile is initially visible) or write into a **new folder**. Both operations stage before publishing; cancellation, an empty selection, or failure leaves the source and existing results unchanged. Moved portable projects include cropped PLY data and, for LAS/LAZ layers, their own measurement snapshots. Numerical bounds do not bake object placement or infer a CRS. Imported E57 and text points use their full managed working PLY; E57 writing is not included.

**Check the same point after cropping.** Each new project layer rotates and scales about its own bounding box center. The app adjusts each tile's translation to keep retained points aligned with the parent in the scene. Translation values can differ. The coordinate report still gives source center and size. To write placement into a supported export, explicitly apply the transform and check the scene unit. A new crop folder and the CLI below always keep source coordinates. Existing projects retain their stored transforms. If old tiles are offset, keep the original project and crop again from a verified parent layer in a copy.

Scalar ASCII, little-endian and big-endian PLY retain record order and fields, including named custom scalars and missing measurements. Source-coordinate precision is not limited by the viewport's floats. LAS 1.2–1.4 standard non-waveform formats 0–3 and 6–8 retain their supported measurement and CRS records. Only ordinary scalar clouds are eligible; meshes, splats, unsupported attributes/records and geometry-bound quality/camera-scale sidecars are refused rather than discarded.

## 日本語

**シーン → 元の点群を切り抜き・分割…** で元ファイル座標の XYZ 範囲を指定します。ビューポートの間引き表示ではなく、元データをブロック単位で読み込みます。各軸 1 分割なら枠内または枠外を抽出でき、複数なら最大 4096 個の格子セルに分割できます。外周を含み、内部の共有境界は大きい番号のセルだけに含めます。座標が同一でも別の点は残り、削除済みの点は復活しません。

結果を新規レイヤーに追加するか、**まだ存在しない新規フォルダー**へ保存します。空セルは出力されず、最初は先頭タイルだけが表示されます。中止やエラーで元データや既存の出力は変更されません。可搬プロジェクトには各タイルの点群と LAS/LAZ 計測スナップショットが含まれます。PLY の元のスカラー属性と順序、LAS/LAZ の整数座標、縮尺・オフセット、色・強度・分類・リターン、対応する座標参照系を保持します。

**切り抜き後は同じ点の位置を確認してください。** 新しいレイヤーは各タイルの境界ボックスの中心を基準に回転・拡大縮小されます。残した点が親レイヤーとシーン上で重なるように、タイルごとに移動量を調整します。移動量の値は異なる場合があります。座標レポートの中心と寸法は元の座標系で示します。配置を対応形式に書き出す際は変換の適用を明示的に選び、シーンの単位を確認してください。新規フォルダーへの切り抜きと下記の CLI では元の座標を維持します。既存のプロジェクトは自動修正しません。位置ずれがある場合は元のプロジェクトを残し、コピー上で確認済みの親レイヤーから再度切り抜いてください。

## Headless batch interface

```text
"Gaussian Scene Workbench.exe" --crop-point-cloud survey.laz new_folder --bounds xmin,ymin,zmin,xmax,ymax,zmax --grid 4,4,1
```

Bounds use a decimal point. `--grid` defaults to `1,1,1`; `--outside` is single-output only. Paths may contain Unicode. Success writes `crop.json` plus `crop.ply/.las/.laz` or `tile_X_Y_Z.*` (zero-based). The CLI operates on files, not a project's saved edit mask; use the scene action to include project edits. Each tile is streamed from bounded disk spools rather than retaining an index per input row or re-scanning the entire survey for each tile. The temporary storage, LAS working copies, and final results require free disk space. The operation does not increase the importer's per-layer point limit. [Source provenance](../native/third_party/cloudcompare-crop/README.gsw.md) · [LAS/LAZ](LAS_POINT_CLOUDS.md) · [Portable projects](PORTABLE_PROJECTS.md).
