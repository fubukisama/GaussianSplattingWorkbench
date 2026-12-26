# Single-file projects · 单文件工程 · 単一ファイルプロジェクト

## 简体中文

**文件 → 保存工程／工程另存为** 默认写出一个 `.gsw`。复制这一个文件即可在另一台安装了兼容版本工作台的电脑上打开，不需要复制旁边的文件夹。旧版的 `.gsw.json` 和同名 `.files` 必须放在一起才能转换；打开旧工程再保存时会让你选择新的 `.gsw`，不会删除或覆盖旧工程。

- 保存的是工程数据、已关联的完整数据集、所有已导入模型（包括隐藏模型）、位姿、显示状态、相机旁文件和 PLY 声明的纹理。两个同名的外部模型也会分别保存；不会因为链接了一个模型就复制它整个上级目录。源照片和模型不被改写。
- 旧模型可从模型目录及上级目录读取共享的 `cameras.json`。读取和保存时最多向上查找 8 层，到托管工作区根目录为止。根目录自身仍可提供相机位姿。已打包的内部文件不会自动清理。详见[搬移复核](PROJECT_PORTABILITY_QA.zh-CN.md)。
- 包内使用 ZIP64，流式存储，不重复压缩已有的图像、视频和模型。文件可能很大；保存时需为新包预留空间，打开时需在软件的工作区留出展开空间。工作区不放在工程文件旁，无需手动搬运。
- 先写临时文件，再整体替换上次保存的文件。缺少必要资源、遇到不支持的链接、取消或写入失败，都不会用不完整的包覆盖旧版。如果其他窗口已保存同一文件，请另存为。后台任务仍在写入时只保留工作区进度，任务结束后再保存单文件。
- 保存前会按当前数据集的清单核对已标定照片、初始化文件、归档标定原件和导入的原始媒体。清单记录了文件大小或 SHA-256 时，会核对相应的值。若提示无法收录资源，请保留上次的工程包，在工作副本或关联数据集内按原相对路径恢复对应版本的文件，再重试。不会根据同名文件自动重新关联。旧数据集没有清单时，软件无法据此发现已消失的文件。
- 「保存工程」和「工程另存为」会保存可编辑点云、3DGS 和 2DGS 的删点记录；重开仍显示裁剪后的结果，源 PLY 不改写。选区和逐步撤销历史不打包；重开后可以用一次撤销恢复该图层的已保存删点。含记录的工程需要支持此功能的新版；旧格式工程仍能打开。要交付不含被删点的模型，请另行导出裁剪 PLY，不要交付包含原始数据的工程。
- 普通保存状态、工程版本快照、托管输出和已保存的检查点可随工程移动。运行中的进程、未完成的导入事务和本机训练环境不打包；工程包不保证跨环境续训。分页模型和网格不因此变为可删点。
- 少数早期工程虽然叫 `.gsw`，实际上仍是 JSON。对此类工程，“保存”会原地保存清单，避免打断原有恢复／续训流程；要转换成独立文件，请用“另存为”并选择新文件名。

## English

**File → Save Project / Save Project As** writes one `.gsw` file. Move that file to another computer running a compatible Workbench. To convert a legacy project, leave its `.gsw.json` and matching `.files` together, open it, then save a new package. The original pair is retained.

Legacy models can share `cameras.json` with an ancestor up to eight levels above the model directory. Display and saving stop after checking the managed workspace root itself. Existing files inside saved packages are retained.

Packages carry managed data and outputs, linked datasets, all scene models (including hidden ones), poses, camera metadata, declared PLY textures and saved project snapshots. Unrelated files beside an external model are not included. Opening creates a private working copy; saving streams an uncompressed ZIP64 archive and atomically replaces the last save. Missing assets, unsupported links, cancellation and write failures do not publish a partial project. Concurrent saves are checked against the opened revision. Finish running jobs before packaging. Live processes, unfinished import transactions and training environments are not included; a project package does not guarantee resume across environments.

Saving checks the active dataset's declared camera views, initialization files, archived calibration and imported originals. Recorded sizes and SHA-256 values are checked where available. If a resource cannot be included, keep the last package, restore the matching file at its recorded relative path in the working copy or linked dataset, then retry. The application does not relink by filename. A legacy dataset without a manifest cannot identify a missing file this way.

Save Project and Save Project As retain point deletions in editable point clouds, 3DGS and 2DGS. Reopen to see the trimmed result without rewriting the original PLY. Selection and step-by-step undo history are not packaged; one undo after reopening can restore the layer's saved deletions. A project containing deletion records needs a compatible new reader; older projects still open. Export a separate cropped PLY to share only the kept points. This does not enable point edits on paged models or meshes.

Some older JSON manifests already used the `.gsw` extension. Ordinary Save keeps those manifests and their data roots in place, including during paused/interrupted training recovery. Use Save As with a new filename to convert one.

## 日本語

**ファイル → プロジェクトを保存／名前を付けて保存**で、ひとつの `.gsw` ファイルを作成します。対応バージョンのワークベンチが入った別の PC へは、このファイルだけをコピーします。従来形式は `.gsw.json` と同名の `.files` フォルダーを一緒に置いて開き、新しい `.gsw` として保存してください。元のファイルとフォルダーは保持します。

従来のモデルでは、モデルのフォルダーから最大 8 階層上まで共有の `cameras.json` を探します。表示時も保存時も管理対象の作業領域のルートを確認したところで探索を終えます。保存済みのプロジェクト内のファイルは自動削除されません。

管理対象のデータと出力、リンクされたデータセット、非表示を含む各モデル、カメラ姿勢・関連ファイル、PLY のテクスチャ、プロジェクトのスナップショットを収録します。外部モデルの隣にある無関係なファイルは収録しません。展開先はアプリの作業領域で、保存時には非圧縮 ZIP64 をストリーム書き込みし、完了後にだけ置き換えます。必要なファイルの不足、非対応のリンク、キャンセル、書き込み失敗で前回の保存内容は失われません。他のウィンドウで保存済みの場合は別名で保存してください。ジョブ実行中は完了後に保存してください。実行中のプロセス、未完了のインポート、学習環境は含まれません。異なる環境での学習再開は保証されません。

保存時には、現在のデータセットの一覧に記録された写真、初期化ファイル、保管済みのキャリブレーションデータと読み込み元の原本を確認します。サイズや SHA-256 の記録があれば照合します。リソースを収録できない場合は、前回のファイルを保持し、作業コピーまたはリンク先の元の相対パスに同じ版のファイルを戻してから再試行してください。同名ファイルへの自動再リンクは行いません。記録がない旧データセットの欠落はこの方法では検出できません。

上書き・別名保存では、編集可能な点群、3DGS と 2DGS の点削除を保存します。開き直してもクロップ結果が維持され、元の PLY は変更されません。選択状態と個々の操作履歴は保存せず、開き直した後の「元に戻す」1 回でそのレイヤーの保存済み削除を戻せます。削除記録付きの単一ファイルには対応する新版が必要ですが、旧プロジェクトは引き続き開けます。残した点だけを渡すには、別途クロップ済み PLY を出力してください。ページング表示中のモデルやメッシュの点削除には対応しません。

拡張子がすでに `.gsw` の旧 JSON 形式では、通常の「保存」は元の場所を維持します。停止・中断された学習の復元を妨げません。単一ファイルへの変換には「名前を付けて保存」で新しいファイル名を指定してください。
