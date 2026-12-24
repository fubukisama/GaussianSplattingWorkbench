# Workspace drag-and-drop import

LAS/LAZ：可直接拖入标准非波形激光雷达点云；原始整数坐标与测量属性保留在工程中。 / Drop LAS/LAZ surveys directly; the project preserves original integer coordinates and measurements. / LAS/LAZ 点群を直接ドロップでき、元の整数座標と計測属性をプロジェクトに保持します。[Format support / 支持范围 / 対応範囲](LAS_POINT_CLOUDS.md).

[XYZ/CSV: direct re-import and column mapping / 直接导回与自选列 / 読み戻しと列の指定](TEXT_POINT_IMPORT.md)

[Cyclone ASCII PTX · 确认米制后按站导入 / Confirm metres and import by scan / メートル単位を確認してスキャン別に読み込み](PTX_SCANS.md)

## 简体中文

可从 Windows 资源管理器将本地文件拖入 GSW 工作区。拖动时显示操作提示，松开后走相应的原生导入流程；默认使用复制语义，不移动或删除源文件。

| 拖入内容 | 行为 |
| --- | --- |
| 一个 `.gsw` / `.gsw.json` 或 `.gswjson` 工程 | 打开工程，而非追加到当前场景；切换前处理当前工程的未保存修改。坏工程先验证，不会因验证失败清空当前编辑。 |
| 一个或多个模型文件 | 逐个追加，保留现有对象、变换和裁剪；不自动居中或配准。每个 [E57](E57_STATIONS.md) 文件按扫描站成组导入。 |
| 照片、视频、媒体目录 | 打开媒体导入窗口，可调整来源列表与视频抽帧设置；确认后才导入。目录的递归扫描在确认导入后执行。不会自动重建或开始训练。 |

当前模型存在尚未保存或导出的裁剪时，追加模型后仍保持旧对象为活动对象，并保留当前视角；新对象在后台载入，避免切走后隐藏裁剪提醒。完成工程保存后，删点记录随[单文件工程](PORTABLE_PROJECTS.md)保留；仍可导出独立裁剪 PLY。没有待处理裁剪时，新模型照常成为活动对象。

照片支持 `.jpg`、`.jpeg`、`.png`、`.bmp`、`.tif`、`.tiff`、`.webp`；视频支持 `.mp4`、`.mov`、`.avi`、`.mkv`、`.webm`、`.m4v`。视频能否解码还取决于已配置的 FFmpeg 与文件实际编码，不因扩展名受支持就保证所有视频可用。同一媒体批次可以混合照片、视频及目录；抽帧仍使用现有导入流程，不直接把视频当作模型载入视口。

视频抽帧沿用 0.2–10 FPS，默认 2 FPS。请预留视频副本和 JPEG 所需空间，并在工作进程的 Python 环境中保留 Pillow。命名冲突时会为视频归档和对应帧添加编号，清单保留原文件名。新导入的清单记录归档 SHA-256、抽样率及有序帧摘要。重建准备会核对重新提取的原始帧。解码器更换可能改变 JPEG 字节，校验失败时请用原环境恢复，或将原片导入新场景。旧清单只能使用已有信息检查。

工程须单独拖入；模型与媒体须分批。网页链接、失效路径、不支持的文件类型，以及不同类别的混合批次会被拒绝并显示原因。当前任务或其他导入操作未结束时，不接受新的拖入操作；不会用拖放中断、续训或替换正在运行的任务。取消媒体设置不会启动导入。

这是借鉴 Metashape 拖放工作流的原创原生实现，不复用其专有源码或资源。交互保留所有支持的 3DGS、2DGS 与网格流程各自的导入及任务边界。

## English

Drag local files from Windows File Explorer into the GSW workspace. A hint identifies the proposed operation; dropping routes to the corresponding native import flow. Copy semantics are used: original files are not moved or deleted.

| Dropped content | Behavior |
| --- | --- |
| One `.gsw` / `.gsw.json` or `.gswjson` project | Open the project rather than append it. Resolve unsaved changes before switching. Validate a malformed project before changing the current edited project. |
| One or more supported model files | Append sequentially, retaining objects, transforms, crops and declared-unit handling. No auto-centering or registration. Each [E57](E57_STATIONS.md) file is admitted as one group of stations. |
| Photos, videos or media folders | Open media import settings to review sources and frame extraction. Import starts only after confirmation; recursive folder scanning also occurs after import confirmation. Reconstruction and training do not start automatically. |

If the current model has crops not yet saved or exported, appending keeps that object active and preserves the current view while loading the new objects in the background. A successful [single-file project save](PORTABLE_PROJECTS.md) retains the crop; a standalone cropped PLY can still be exported. Without pending crops, new models become active normally.

Photo extensions: `.jpg`, `.jpeg`, `.png`, `.bmp`, `.tif`, `.tiff`, `.webp`. Video extensions: `.mp4`, `.mov`, `.avi`, `.mkv`, `.webm`, `.m4v`. Decoding still depends on the configured FFmpeg and the actual codec; a supported extension does not guarantee every video can be decoded. Photos, videos and folders may be mixed within one media batch. Videos use the existing frame-extraction flow, not direct model loading into the viewport.

Video sampling uses 0.2–10 FPS and defaults to 2 FPS. Allow space for the video copies and JPEGs and keep Pillow in the worker Python environment. A name conflict adds a number to the video archive and frame names. The manifest retains the original filename. New video records bind the archive SHA-256, sampling rate and ordered JPEGs. Reconstruction checks freshly extracted originals. A different decoder may produce different JPEG bytes. If verification fails, use the original environment or import into a new scene. Legacy checks use only information recorded at import.

Drop a project on its own, and keep model and media batches separate. Reject web links, missing paths, unsupported file types and incompatible mixed batches with a reason. While a task or another import is busy, new drops are refused; dropping never interrupts, resumes or replaces that task. Canceling media settings starts no import.

This original native implementation takes workflow inspiration from Metashape without copying proprietary source or assets. Each supported 3DGS, 2DGS and mesh pipeline retains its existing import and task boundaries.

## 日本語

Windows のエクスプローラーからローカルファイルを GSW の作業領域へドラッグできます。操作内容を示すヒントを表示し、ドロップ後は対応するネイティブのインポート処理へ進みます。コピーとして扱い、元のファイルは移動・削除しません。

| ドロップする内容 | 動作 |
| --- | --- |
| 1 個の `.gsw` / `.gsw.json` または `.gswjson` プロジェクト | 現在のシーンへの追加ではなく、プロジェクトを開きます。切り替える前に未保存の変更を確認します。不正なプロジェクトは事前に検証し、検証失敗で現在の編集を消去しません。 |
| 対応するモデルファイル（複数可） | 既存のオブジェクト、変換、クロップ、宣言済みの単位を保持して順番に追加します。自動位置合わせは行いません。[E57](E57_STATIONS.md) はファイルごとにスキャンステーションを一括して取り込みます。 |
| 写真、動画、メディアフォルダー | メディアのインポート画面でソースとフレーム抽出設定を確認します。確定後にインポートし、フォルダーの再帰走査もインポート確定後に行います。再構築や学習は自動開始しません。 |

現在のモデルに未保存・未出力のクロップがある場合、追加後も元のオブジェクトをアクティブに保ち、現在の視点を維持したまま新しいオブジェクトをバックグラウンドで読み込みます。[単一ファイルプロジェクト](PORTABLE_PROJECTS.md)の保存が完了するとクロップ結果が保持されます。別個のクロップ済み PLY も引き続き出力できます。保留中のクロップがない場合、新しいモデルが通常どおりアクティブになります。

写真の拡張子は `.jpg`、`.jpeg`、`.png`、`.bmp`、`.tif`、`.tiff`、`.webp`、動画は `.mp4`、`.mov`、`.avi`、`.mkv`、`.webm`、`.m4v` に対応します。デコードには設定済みの FFmpeg と実際のコーデックが関係するため、拡張子が対応していてもすべての動画を読み込めるとは限りません。同じメディアの一括処理に写真、動画、フォルダーを混在できます。動画は既存のフレーム抽出処理へ渡し、モデルとしてビューポートへ直接読み込みません。

動画のフレーム抽出範囲は 0.2–10 FPS、初期値は 2 FPS です。動画のコピーと JPEG 用の空き容量を確保し、ワーカーの Python 環境に Pillow を用意してください。名前が重なる場合は動画とフレームの保存名に番号を付けます。新しい記録には元の名前、動画の SHA-256、抽出レートと順序付き JPEG のダイジェストを保持し、再構築の準備で再抽出した元フレームを照合します。デコーダーの変更で JPEG の内容が変わる場合があります。照合できない場合は元の環境を使うか、新規シーンに再度インポートしてください。旧形式は記録済みの情報のみを確認します。

プロジェクトは単独で、モデルとメディアは別々にドロップしてください。ウェブリンク、存在しないパス、非対応形式、種類の異なる不適切な混在は理由とともに拒否します。タスクや別のインポートの実行中は新たなドロップを受け付けず、そのタスクを中断・再開・置換しません。メディア設定をキャンセルしてもインポートは始まりません。

Metashape のドラッグ＆ドロップの流れを参考にした独自のネイティブ実装であり、専有ソースコードや素材は再利用しません。対応する 3DGS、2DGS、メッシュの各処理では既存のインポートとタスクの境界を保持します。

## Verification scope

Acceptance must exercise actual drop events, single-project safety, multi-model append, photo/video settings, busy rejection and immediate three-language refresh using independent fixtures. This document describes the intended public contract; it does not claim that those tests have passed. See the matching test results for the delivered build.
