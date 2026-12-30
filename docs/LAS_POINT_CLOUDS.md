# LAS / LAZ survey point clouds · 激光雷达点云 · LiDAR 点群

## 简体中文

导入前可用[只读网格预检](LAS_COORDINATE_PRECISION.zh-CN.md)查看每轴比例、偏移和声明范围。

外部 LAS/LAZ 在独立后台进程中解码；导出源测量记录也与界面隔离。截断或不完整的 LAZ 分块表在解码前被拒绝，后台进程失败不会提交工作副本或输出。

本版单图层最多 2,147,483,647 个点，超过上限会拒绝整个文件，不截断后显示为成功。

从「文件 → 导入模型」或将 `.las` / `.laz` 拖入视口。菜单支持追加或替换，拖放保留已有图层。支持 LAS 1.2–1.4 各版本允许的标准非波形点格式 **0–3、6–8**。选中图层后可切换「按强度显示点云」：颜色缩放仅用于显示，不覆盖 16 位原始强度和 RGB。文件未声明坐标系时保持未知，不自动配准或重投影。

「导出模型 → 当前模型 → LAS / LAZ」写出保留的全部源点，不使用屏幕抽样。对于导入的 LAS/LAZ，保留原始整数 XYZ、每轴比例和偏移、分类及标志、回波序号和总数、扫描角、点源 ID、用户数据，以及源格式已有的 GPS 时间、16 位 RGB、近红外和受支持的坐标系记录。LAS 与 LAZ 使用相同测量字段，LAZ 真正进行无损压缩。未改动的点记录可无损往返；文件头中的点数、回波统计、范围及压缩结构会按输出重建，不承诺整文件字节相同。有裁剪掩码时应用掩码，写出的仍是完整源点记录。为避免坐标系误标，本版 LAS 导出使用原始坐标，不烘焙场景变换。

工程保存独立的原始测量副本和用于显示的 PLY，会比只存链接占用更多磁盘。保存、移动并重开单文件工程后，仍可在原 LAS/LAZ 不可用时导出高保真数据。原始副本和工作点云会在 LAS/LAZ 导出前校验。取消或发现坏记录时，导入不发布部分点云，导出不替换现有目标文件。

普通标量 PLY 点云可导出 LAS 1.4：坐标按每轴中心偏移和整数范围选择比例并四舍五入，新坐标的量化误差至多约半个记录步长（另加双精度舍入）。保留支持的整数测量值；8 位 RGB 乘以 257，16 位不缩减。未提供强度或分类的新点使用 0；未提供回波时为单回波。明确标记的缺测不是 0：缺测、无法精确表示的测量值、网格、高斯、未映射的 PLY 属性会拒绝导出，请保留原工程或使用源属性 PLY。新点云的已有 WKT 可写入；不能据裸坐标或无法解析的标识虚构投影。

**边界：**支持常见 GeoTIFF/WKT 投影 VLR 及投影 EVLR。暂不导入全波形、COPC 层级、自定义 Extra Bytes 或未知厂商记录；这些情况会提示而不是静默丢弃。不是 LAS 1.5 支持、批量集合导出或重新投影。大点云可使用独立的[原始点云分块裁剪](SOURCE_CLOUD_CROP.md)操作。已导入的 3DGS/2DGS 不会被误当作 LiDAR 点云。

## English

The [offline header check](LAS_COORDINATE_PRECISION.zh-CN.md) lists scale, offset and declared bounds for each axis before import.

External surveys are decoded in a separate, windowless process. Snapshot re-encoding is also isolated. Incomplete LAZ chunk tables are rejected before decoding; a worker failure does not publish a layer or destination.

The per-layer limit is 2,147,483,647 points. Larger inputs are refused, never truncated.

Open or drop a LAS/LAZ file. For LAS 1.2–1.4 this stage handles the standard non-waveform point formats 0–3 and 6–8 where valid for the version. View RGB or original intensity. **Export Model → Current Model → LAS / LAZ** reads all retained source points regardless of viewport detail. Original integer XYZ, scales, offsets, standard return/classification fields and flags, optional GPS time, RGB/NIR and supported CRS records survive an unedited round trip. Header totals, bounds and compression structures may be regenerated. The current deletion mask is honored; scene transforms are not baked. No CRS or physical units are inferred.

A portable project contains both the original measurements and a display cloud; it needs more space but does not depend on the external source. A failed or cancelled operation does not publish half a layer or replace the destination. Ordinary scalar PLY is quantized per axis when exported as LAS 1.4; 8-bit color expands losslessly to 16-bit and missing measurements are never silently turned into zero. Missing fields in a newly created LAS use neutral defaults (zero intensity/classification, single return). Unsupported/ambiguous scalars, waveform records, COPC, custom Extra Bytes and unknown metadata are refused. Geographic metadata is exchanged, not reprojected.

## 日本語

インポート前に[ヘッダーの読み取り専用チェック](LAS_COORDINATE_PRECISION.zh-CN.md)で各軸の倍率、オフセット、宣言範囲を確認できます。

外部の計測データの復号と元レコードの再圧縮は、ウィンドウを持たない別プロセスで行います。不完全な LAZ チャンクテーブルは復号前に拒否し、異常終了時にレイヤーや出力ファイルを確定しません。

1 レイヤーの上限は 2,147,483,647 点です。上限を超えるファイルは切り詰めずに拒否します。

「ファイル → モデルをインポート」またはドラッグ＆ドロップで LAS/LAZ を開きます。LAS 1.2–1.4 の各バージョンで有効な標準非波形点レコード形式 0–3、6–8 に対応します。RGB と反射強度を切り替えて表示できます。「モデルをエクスポート → 現在のモデル → LAS / LAZ」では、表示用のサンプルではなく保持されている元の全点を出力します。未編集の点の整数 XYZ、軸ごとのスケール・オフセット、分類・フラグ、リターン、元データの GPS 時刻、16 ビット RGB・近赤外、対応する座標参照系レコードを保持します。点数・範囲・圧縮構造は再計算されます。削除マスクを反映し、シーン変換の適用や再投影は行いません。

可搬プロジェクトには元の計測データと表示用点群を格納します。元ファイルを移動しても再出力できますが、リンクのみより多くの空き容量が必要です。中止や破損データの検出時に不完全なレイヤーを登録せず、既存ファイルを上書きしません。通常の PLY 点群からは各軸を量子化して LAS 1.4 として出力します。明示された欠測値、格納できない属性、全波形、COPC、カスタム Extra Bytes、未知の拡張レコードは黙って削除せず処理を中止します。座標参照系が未定義の場合は推定しません。

[Native codec source and license](../native/third_party/laszip/README.gsw.md) · [LAS specification](https://github.com/ASPRSorg/LAS) · [Text point clouds](TEXT_POINT_IMPORT.md) · [E57 stations](E57_STATIONS.md).
