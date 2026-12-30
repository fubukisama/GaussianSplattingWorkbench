# Leica Cyclone ASCII PTX

Private import candidate · 非公开导入候选 · 非公開のインポート候補

## 简体中文

可在导入前用[只读扫描站预检](PTX_STATION_PREFLIGHT.zh-CN.md)查看首站尺寸或逐行核对各站、缺测和中断位置。

通过“导入模型”选择 `.ptx`，或把文件拖入工作区。请先确认导出程序使用 Leica Cyclone ASCII PTX，坐标单位为米。扩展名无法判定单位、颜色规则或行列顺序。来源不明时请取消。

一个文件内每个扫描块生成一个独立图层，同一文件的任一站无效或取消时整份撤回。多文件按现有顺序逐个追加，前面已完成的文件保留。覆盖只替换当前对象。点矩阵已应用一次，配准后扫描仪位姿单独保留。CRS 未知，工作台不会自动配准不同来源。

本地 XYZ 全零的格不生成点。非零本地点可变换到世界原点。强度 0 有效。七列时 RGB 全零表示无色，灰色是显示值。四列时没有源颜色，默认按强度显示。请保留原始 PTX。工程和保留源属性的 PLY 保留下面的测量字段，普通 XYZ/CSV 仅输出坐标和显示色。没有 PTX 写回、全景重建或跨厂商自动判别。

## English

Use the [read-only PTX preflight](PTX_STATION_PREFLIGHT.zh-CN.md) to inspect the first header or check all stations for missing cells and interrupted records.

Open a `.ptx` through **Import Model** or drop it on the workspace. Confirm that the exporter uses Leica Cyclone ASCII PTX in metres. A filename alone cannot establish units, color conventions or scan order. Cancel when in doubt.

Each scan becomes a layer. Cancelling or rejecting one scan discards that file's staged layers. Earlier successfully appended files remain. Replace affects only the active object. The reader applies the point matrix once and retains the registered scanner pose separately. The CRS remains unknown. Different files receive no automatic alignment.

A local XYZ triple of zeros marks a grid hole. A valid point may transform to the origin. Intensity zero is valid. All-zero RGB in seven-column input marks missing color and is displayed in gray. Four-column scans lack source colors and use intensity by default. Keep the original PTX. Projects and source-attribute PLY preserve the measurements below. Ordinary XYZ/CSV exports contain XYZ and display color only. No PTX write-back, panorama reconstruction or vendor detection is provided.

## 日本語

[読み取り専用の事前確認](PTX_STATION_PREFLIGHT.zh-CN.md)で先頭ヘッダー、または全スキャンの欠測と中断位置を確認できます。

「モデルをインポート」から `.ptx` を選ぶか、ワークスペースにドロップします。メートル単位の Leica Cyclone ASCII PTX であることを確認してください。拡張子だけでは単位、色の扱い、格子の走査順序を判別できません。不明な場合はキャンセルしてください。

各スキャンを個別のレイヤーとして読み込みます。エラーやキャンセル時はそのファイル全体の追加を中止し、先に追加した別のファイルは維持します。置換の対象はアクティブなオブジェクトだけです。点の変換行列を一度だけ適用し、位置合わせ後のスキャナーの位置と姿勢は別に保持します。座標参照系は不明のままで、別ファイル間の自動位置合わせは行いません。

ローカル XYZ がすべて 0 の格子点は欠測です。変換後の原点は有効です。強度 0 も有効です。7 列の RGB がすべて 0 の点は色なしとしてグレーで表示し、色のない 4 列では強度を既定の表示にします。元の PTX を保存してください。プロジェクトと元の属性を保持する PLY には下記の測定情報が残ります。通常の XYZ/CSV 出力には座標と表示色のみが含まれます。PTX 書き戻し、パノラマ復元、出力元の自動判定には対応していません。

## Interchange contract

- One to 4,096 blocks. The first two lines give columns then rows, each a positive integer. At most 2,147,483,647 cells per block. Four triples give position and X/Y/Z axes. Four rows then give a rigid point matrix. Axes and rotation rows must form right-handed orthonormal bases with dot-product residuals at most 1e-5. The last column must equal (0, 0, 0, 1). The row-vector convention gives `P[j] = sum(local[k] * M[k][j], k=0..2) + M[3][j]`.
- Each block contains exactly columns × rows records, consistently XYZ and intensity, optionally followed by three integer color channels. Decimal intensity is in [0,1], RGB in [0,255]. No fields are inferred from other blocks. One nonempty ASCII record per line, up to 4,096 bytes including a line ending. Spaces or tabs, LF or CRLF, final newline optional. No BOM, comments or blank separators. Source and transformed coordinates, scanner position and translation are limited to ±10⁹ m per axis. These bounds are importer limits.
- The project uses `gsw.text_points/1` with `ptxSource`. The PLY comment `gsw_ptx_source` contains the same immutable source object as Base64 JSON. It records the basename, SHA-256 of file bytes, a path digest, scan number, grid dimensions, original valid count, holes, scanner position/axes and matrix. A label contains the parent folder name, basename, one-based scan number and a short path digest. Source counts always describe the original block. Use the current PLY vertex count for edited output.
- Double XYZ holds the transformed coordinates in metres on import. `ptx_local_x/y/z` retain source doubles. `ptx_cell` is the zero-based linear ordinal in the original record stream including holes. The import leaves row-major versus column-major unspecified. The reader retains `intensity`, `intensity_valid` and the display code `gsw_point_intensity_code` based on the valid station range. Seven-column input retains raw `text_red/green/blue`, `text_color_valid` and display RGB. Missing color uses (160,160,160) only in display RGB. A seven-column station with no valid colors starts in intensity mode.
- Requires no new runtime dependency. No changes to 3DGS, 2DGS, camera poses, training, mesh generation, scene transforms or installation.

[Leica Cyclone KB 105](https://nexus.hexagon.com/community/cfs-filesystemfile/__key/communityserver-discussions-components-files/735/PTX-File-Format.pdf?_=638615963512586589#page=1) defines the selected profile.
[FARO SCENE 2024 manual, pp. 83–84](https://www.dicarlotech.com/hubfs/FARO/SCENE/FARO_SCENE-2024.0_User-Manual_EN_2024-10.pdf#page=97) documents different scan traversal choices.
[Photoneo PhoXi Control](https://wiki.photoneo.com/index.php?title=PTX_file_format) documents millimetres, optional scaling and pre-transformed coordinates. Neither alternative is claimed compatible.
