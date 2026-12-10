# Actual training demo assets

<div lang="en">

## Photos to model in one take

[3DGS full-window MP4](gsw-3dgs-photos-to-model.mp4) · [2DGS full-window MP4](gsw-2dgs-photos-to-model.mp4) · [Source, timeline and SHA-256 evidence](gsw-photos-to-model-evidence.json)

Both recordings begin with an empty project and the same 16 original synthetic JPEGs of a textured robot. The file picker and import dialog are visible. Each take runs COLMAP 4.2.1 afresh, solves all 16 camera poses, and displays the resulting sparse cloud. It then trains its own model for 3,600 iterations from that reconstruction, shows real intermediate models in Task Preview, and saves the project with its new PLY. Neither take receives precomputed cameras, a sparse cache, a model, or a checkpoint.

The recorder uses an isolated build linked to the native GSW application. The native dialogs are contained in the recorded main-window client area; the menus, toolbars, view and docks remain part of the same capture. A private worker copy preserves the original preview metadata during serialization; it does not change the optimizer or the installed application. The MP4 keeps the actual captured timing, and the 50 FPS GIF is a version of the same take with held frames and no interpolation. There are no cuts, added screens, or model replays. These are synthetic workflow recordings, not speed, convergence, or physical-accuracy benchmarks.

<p lang="zh-CN">两条录像分别从空工程和同样的 16 张合成照片开始，各自求解相机、生成稀疏点云并从头训练。全程保留完整 GSW 界面和真实任务预览，直到新生成的 PLY 加入工程并保存。</p>

<p lang="ja">各録画は空のプロジェクトに同じ 16 枚の合成写真を取り込むところから始まります。カメラ姿勢と疎な点群をそれぞれ計算し、新規学習のプレビューから、生成した PLY を含むプロジェクトの保存まで、GSW のウィンドウ全体を収録しています。</p>

## Operate the same robot

[Full operation MP4](gsw-robot-model-operations.mp4) · [50 FPS GIF](../images/gsw-robot-model-operations.gif) · [Source and export evidence](gsw-robot-model-operations-evidence.json)

The walkthrough opens the exact 3DGS PLY from the [photos-to-model recording](#photos-to-model-in-one-take) in a separate project. It is one continuous full-window take, without new training, cuts, or compositing. The silent MP4 preserves the real capture timing; the GIF holds the same recorded states without interpolating motion.

| Approximate time | Action |
|---|---|
| 00:02–00:07 | Orbit around the robot. |
| 00:07–00:15 | Pan the view and zoom out and back in. |
| 00:15–00:19 | Switch from Gaussians to points and back. |
| 00:19–00:27 | Move along X by two scene units and undo to the exact original pose. |
| 00:27–00:35 | Export a new PLY in the source coordinates. Its bytes match the input model. |

<p lang="zh-CN">使用上一段生成实录保存的同一份 3DGS 机器人。绕转、平移、缩放、切换显示、移动与撤销、导出均为实际操作。位移采用未标定的场景单位，导出不改原文件。</p>

<p lang="ja">生成動画で保存した同じ 3DGS のロボットを使い、視点操作、表示切り替え、移動と取り消し、PLY 出力を実演します。移動量は実寸を示すものではなく、出力時に元のファイルは変更しません。</p>

## Native training in one take

[3DGS full-window recording](gsw-3dgs-training-one-take.mp4) · [2DGS full-window recording](gsw-2dgs-training-one-take.mp4) · [Capture and file hashes](gsw-training-one-take-evidence.json).

These earlier recordings start after the synthetic photo and locked-camera dataset was brought in. They show the actual Task Preview and training progress in the complete GSW main window, then show the final PLY attached to the project and the project being saved. The separate 43.51-second and 71.393-second recordings have no cuts, added overlays, synthetic UI, or archive playback. Both independent jobs ran 4,200 iterations on the same original synthetic fixture: 30 views, 24 used for training, locked cameras, and a random 12,000-Gaussian initialization.

The recordings use a private GSW instance built from the linked native source with a capture entry point. In the 2DGS recording only, a private copy of the worker adapter preserves the original preview metadata across status serialization. The regular application still validates and displays the actual observations. The change was not applied to the installed software or published as a product fix. See the capture evidence for the exact source and hashes.

The silent MP4s preserve all captured frames and their real presentation times; the separate GIFs use a 20 ms playback grid without interpolating any frames. Both show the entire main-window client area throughout. These are workflow recordings, not speed, quality or physical-accuracy benchmarks.

<p lang="zh-CN">3DGS 和 2DGS 分别从开始训练连续录到保存工程，过程中保留完整 GSW 主窗口和实际任务预览。2DGS 使用录制专用后端副本传递原始预览校验信息，不修改已安装软件或训练算法。</p>

<p lang="ja">3DGS と 2DGS を別々に、学習の開始からプロジェクトの保存まで、メインウィンドウ全体をワンカットで収録しています。2DGS の収録では、専用のワーカーコピーでプレビューの元の検証情報を保持しました。インストール済みのアプリと学習アルゴリズムは変更していません。</p>

## Feature tour

[69.5-second GIF at 50 FPS](../images/gsw-feature-tour.gif) · [Source ranges and hashes](gsw-feature-tour-evidence.json).

| Time in GIF | What you see |
| --- | --- |
| 00:00–00:15 | 3DGS takes shape from the initial Gaussian cloud during real optimization. |
| 00:15–00:36 | 2DGS develops at the same fixed camera, with measured step and Gaussian counts. |
| 00:36–00:42 | An earlier native build zooms the view and shows a saved 3DGS stage. |
| 00:42–00:55 | Export dialogs and saved PLY results for 3DGS and 2DGS in source coordinates. |
| 00:55–01:09 | Orbit, pan, move along X and undo the model transform. |

The operation chapter uses saved models; it does not show live optimization. Each excerpt retains its playback timing on a 20 ms grid and uses holds rather than invented transitions.

<p lang="zh-CN">前 36 秒是 3DGS 与 2DGS 的实际训练渲染。后半是早期原生界面的缩放、PLY 导出、绕转、平移、模型移动与撤销实录；操作使用已保存模型。</p>

<p lang="ja">前半 36 秒は 3DGS と 2DGS の学習中の描画です。後半は以前のネイティブ版で保存済みモデルをズーム・回転・パンし、PLY 出力、移動、取り消しを行った実録です。</p>

## Live training formation

[Full 58-second capture](gsw-live-training-formation.mp4) · [36-second, 50 FPS looping GIF](../images/gsw-live-training-formation.gif) · [Source and media hashes](gsw-live-training-formation-evidence.json).

Both optimization runs use the same original synthetic views and a locked camera. The CUDA renderers supplied 138 actual frames during 3DGS (steps 0–4,182) and 242 during 2DGS (steps 0–4,189). The fixed-camera video shows 3DGS first and switches to 2DGS at 00:21. Both optimizers completed 4,200 steps. No viewer was opened and no saved PLY was replayed to make this video.

The GIF has 1,800 playback frames of exactly 20 ms each. It retains 234 actual observations, holding each image until the next observation; no intermediate model states are interpolated. The source is a demo scene, not a quality, speed or measurement benchmark.

<p lang="zh-CN">同一固定相机，分别记录 138 张 3DGS 与 242 张 2DGS 训练中的真实渲染；两路从第 0 步开始。完整版 00:21 切换到 2DGS。动图固定为 50 FPS，状态之间仅保持原画面，不插补模型变化。</p>

<p lang="ja">同じ固定カメラで 3DGS の学習中に 138 枚、2DGS の学習中に 242 枚を取得しました。両方式ともステップ 0 から始まり、全編の 00:21 で 2DGS に切り替わります。GIF は固定 50 FPS で、学習状態の補間はありません。</p>

## Native walkthrough chapters

[Full 73-second recording](gsw-native-operation.en.mp4) · [30-second original-speed GIF](../images/gsw-native-walkthrough.gif) · [Preview source and hashes](native-walkthrough-preview-receipt.json).

| Approximate time in the MP4 | Operation | What changes on screen |
| --- | --- | --- |
| 00:01–00:13 | Orbit, pan and zoom | The camera moves around or toward the scene without editing the model. |
| 00:21–00:30 and 00:38–00:55 | Open saved 3DGS and 2DGS stages | The viewport shows the trained result after the random initialization volume. These are archived snapshots, not live training. |
| 00:30–00:34 and 00:55–00:59 | Export each result to PLY | The export dialog shows the source-coordinate option; the recorder verified both resulting files. |
| 01:06–01:13 | Move a 2DGS model and undo | The model moves by +1 in the source X coordinate, then Undo restores its original transform. This is not a metric measurement. |

<p lang="zh-CN">完整版为早期原生版原速录屏：00:01 绕转、平移和缩放；00:30 与 00:55 导出 PLY；01:06 起移动模型、再撤销。训练部分回放已保存的快照，训练中的真实帧见下一节。</p>

<p lang="ja">全編は以前のネイティブ版の等速録画です。00:01 から視点操作、00:30 と 00:55 に PLY 出力、01:06 からモデルを移動して取り消します。保存済みスナップショットの再生と、次節の学習中のフレームは別の素材です。</p>

## Generation workflow film

[35-second workflow MP4](gsw-generation-workflow.mp4) · [16-second GIF preview](../images/gsw-generation-preview.gif) · [English](gsw-generation-workflow.en.srt) · <a href="gsw-generation-workflow.zh-CN.srt" lang="zh-CN">简体中文</a> · <a href="gsw-generation-workflow.ja.srt" lang="ja">日本語</a> · [Evidence and media hashes](gsw-generation-evidence.json).

The demo follows one original synthetic scene: 24 training views with locked known cameras, the actual 12,000-point random initializer, recorded native framebuffers from both optimizers, and each final PLY saved at step 4,200. The training panels use real framebuffers captured **during** optimization on 2026-11-18 ([viewer and training source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/645872411c0ec7369f9c6c0990665c7fc7730208)). The native observer received periodic PLY snapshots; these are not synchronized viewpoints, continuous video or proof of shared-GPU rendering. The final two panels project sampled centers and base color from the actual saved files, not rendered splats. This edit does not imply new training, geometric accuracy, throughput, or acceptance of a subsequent installer. The older continuous operation example below remains unchanged.

<p lang="zh-CN">35 秒生成流程采用独立合成图像、实际初始化数据、两路优化过程中采集的原生预览帧和最终 PLY。不是实时录屏；末段为实际中心点投影，不是高斯渲染。两个结果分别保存于第 4,200 步；不用于比较精度或速度。</p>

<p lang="ja">35 秒の生成例は、独自の合成画像、実際の初期化、両方式の最適化中のネイティブフレームと最終 PLY に基づきます。連続録画ではなく、最後は保存した中心点の投影です。スプラット描画や精度・速度の比較ではありません。</p>

## Video and preview

[Continuous native-operation MP4](gsw-native-operation.en.mp4) (73.35 seconds, English UI) · Subtitles: [English](gsw-native-operation.en.srt), <a href="gsw-native-operation.zh-CN.srt" lang="zh-CN">简体中文</a>, <a href="gsw-native-operation.ja.srt" lang="ja">日本語</a>. The three localized GIFs are 16.63-second selected excerpts, not continuous captures: [English](gsw-native-preview.en.gif), <a href="gsw-native-preview.zh-CN.gif" lang="zh-CN">中文</a>, <a href="gsw-native-preview.ja.gif" lang="ja">日本語</a>.

[Remote recording run 40817099235](https://github.com/fubukisama/Gaussian-Scene-Workbench/actions/runs/40817099235) passed actual inputs, both original-coordinate PLY payload checks, and a numeric move followed by exact undo. The viewer is the genuine, source-bound `0.3.9-native-preview` build [`a5393be`](https://github.com/fubukisama/Gaussian-Scene-Workbench/tree/a5393be3772b8d49c6be93a767dc7dfd5abcec5a), under its former product name; the external capture driver is [`6be3d75`](https://github.com/fubukisama/Gaussian-Scene-Workbench/tree/6be3d756eff0db2f44209e2ea51cfdb11b6140bb). Neither is represented as acceptance of the latest installed application.

The full video retains all 1,327 decoded source frames and original timing. Its 1600 × 936 application area is neither cropped nor scaled; an 88-pixel English caption footer is added outside it. There are no cuts, motion interpolation, synthetic UI frames or added audio. H.264 re-encoding is lossy. The GIFs downsample the real UI and select source intervals, listed in the [composition receipt](composition-receipt.json). External captions use Segoe UI for Latin text, Microsoft YaHei for Chinese and Yu Gothic for Japanese; subtitle players choose their own fonts.

Media review on 2026-10-29 inspected actual video samples, both final models and export dialogs, move/undo states and localized preview/caption frames. Controls and captions remain readable and complete, with no unrelated local desktop content. The short-trained models retain visible low-opacity floaters; they were not retouched. This review is a presentation check, not model-quality or physical-accuracy acceptance. The generated receipt deliberately retains `composed_not_visually_accepted`: file generation does not grant visual or research acceptance.

## Training source

This directory contains an original synthetic demonstration, not user research data. [readme-training-demo.zip](readme-training-demo.zip) contains six real PLY snapshots (initialization, step 600 and step 1500 for both 3DGS and 2DGS), one training RGB image, and hash-bound manifests. ZIP SHA256: `58624bea4b458e5122d6f544ef96ab09fcd8e440cf99523c3724dae4bc6c9c44`.

The two native backends actually optimized 24 of 30 authored 320 × 320 views; validation and test images were excluded. Initialization used 12,000 neutral random-volume points, seed 73129 and explicit bounds, without truth depth, normals or surface points. Units remain unknown/arbitrary. Final counts are 13,818 (3DGS) and 9,532 (2DGS), with densification enabled. This small 1,500-step demonstration is not a convergence, speed, geometric-accuracy or full-state-resume benchmark.

Training source: [`f997710`](https://github.com/fubukisama/Gaussian-Scene-Workbench/tree/f9977105ee5024aa94c9b263410f84f0fed77862). The source helpers added with these assets reproduce the original CPU dataset, supervise bounded training and package sanitized snapshots: `scripts/readme_demo_dataset.py`, `scripts/readme_demo_training.py`, and `scripts/package_readme_training_demo.py`. Compatible external CUDA training environments are required; these are not bundled by the demo.

The dispatch-only README recording workflow uses real native inputs on a disposable remote Windows runner. It replays the retained training snapshots; it does **not** pretend the runner performs live GPU training. Its pinned historical viewer/source identity is separate from the training identity and from current desktop-delivery acceptance. Per-snapshot file-write times include startup and I/O and are only approximate observations. No user photographs, projects, recordings or checkpoints are included.

</div>

<div lang="zh-CN">

## 视频与预览

[完整原生操作 MP4](gsw-native-operation.en.mp4) 为 73.35 秒英文界面原速录像，另附[中文字幕](gsw-native-operation.zh-CN.srt)。[中文动图](gsw-native-preview.zh-CN.gif) 为 16.63 秒真实选段，包含两个后端的生成阶段、视角操作、移动撤销和导出，不是连续训练录像。

录制由[远端运行 40817099235](https://github.com/fubukisama/Gaussian-Scene-Workbench/actions/runs/40817099235) 完成，核对了两个导出文件的原始高斯数据，以及移动后撤销恢复的状态。查看器为源码绑定的历史 `a5393be` / `0.3.9-native-preview`，仍使用旧产品名；录制器为 `6be3d75`，训练源码身份见下文，不能据此宣称当前安装版已验收。

完整版保留全部 1,327 个源帧与原始时序，1600 × 936 应用区域不裁切、不缩放，字幕底栏在画面外增加。无剪切、插帧、合成 UI 或新增音频；H.264 转码有损。动图仅缩小并选取实际片段，来源区间及哈希见[制作清单](composition-receipt.json)。中文、日文、拉丁文字分别使用微软雅黑、游ゴシック和 Segoe UI；独立字幕的字体由播放器控制。

2026-10-29 已检查实际视频抽样帧、两种模型及导出弹窗、移动撤销与三语字幕，未裁去控件或修饰模型。模型仍可见低透明度浮点，本次只验收演示素材，不代表训练质量、实物精度或当前软件全套验收。生成清单的 `composed_not_visually_accepted` 保持原样，不将“生成文件”自动升级为视觉或研究结论。

## 训练来源

此目录仅包含原创合成演示，不是用户研究数据。[readme-training-demo.zip](readme-training-demo.zip) 包含 3DGS、2DGS 各自的初始化、第 600 步和第 1500 步真实 PLY、一张训练图及哈希绑定清单。

两个原生后端均实际训练 1,500 步，仅使用 30 张原创 320 × 320 图像中的 24 张训练图，验证图与测试图不参与优化。初始化为 12,000 个中性灰随机体积点，种子 73129、范围显式指定，不使用真值深度、法向或表面点；单位保持未知／任意。启用增密后的最终数量分别为 13,818 和 9,532。本演示不证明长期收敛、训练速度、几何精度或完整状态续训。

远端原生操作录像回放上述真实训练快照，并非远端实时 GPU 训练。训练源码身份、历史查看器身份与当前软件交付验收分别记录；阶段文件写入时间包含启动与 I/O，仅为近似观测。素材不包含用户照片、工程、录屏或检查点。复现脚本及训练源码链接见上方，需自行配置兼容的外部 CUDA 运行库。

</div>

<div lang="ja">

## 動画とプレビュー

[ネイティブ操作の全編 MP4](gsw-native-operation.en.mp4) は英語 UI の 73.35 秒の等速録画で、[日本語字幕](gsw-native-operation.ja.srt)を用意しています。[日本語 GIF](gsw-native-preview.ja.gif) は実際の映像を抜粋した 16.63 秒で、両バックエンドの保存結果、視点操作、移動と取り消し、出力を示します。連続した学習録画ではありません。

[リモート実行 40817099235](https://github.com/fubukisama/Gaussian-Scene-Workbench/actions/runs/40817099235) で、両出力の元ガウシアンデータおよび移動後の取り消し状態を検証しました。ビューアーは旧製品名の履歴ビルド `a5393be` / `0.3.9-native-preview`、録画ドライバーは `6be3d75` です。学習ソースとは別の識別情報であり、現在のインストール版の受入検証を意味しません。

全編は元の 1,327 フレームと時系列を保持し、1600 × 936 のアプリ領域を切り抜き・拡縮せず、外側に字幕フッターを追加しています。カット、フレーム補間、合成 UI、追加音声はありません。H.264 再符号化は非可逆です。GIF の抜粋区間とハッシュは[制作マニフェスト](composition-receipt.json)を参照してください。ラテン文字は Segoe UI、中国語は Microsoft YaHei、日本語は游ゴシックを使用し、字幕プレーヤーの字体は各プレーヤーに依存します。

2026-10-29 に実際の動画の抽出フレーム、両モデルと出力ダイアログ、移動と取り消し、各言語字幕を確認しました。モデルには低不透明度の浮遊ガウシアンが残り、修整していません。これはデモ素材の表示確認であり、品質・実物精度・現行版全体の検証ではありません。生成マニフェストの `composed_not_visually_accepted` は変更せず、ファイル生成だけで視覚・研究上の合格としません。

## 学習データの出所

このディレクトリは独自の合成デモのみを含み、ユーザーの研究データではありません。[readme-training-demo.zip](readme-training-demo.zip) には、3DGS と 2DGS それぞれの初期化・600 ステップ・1,500 ステップの実際の PLY、学習用画像 1 枚、およびハッシュで対応付けたマニフェストを収録しています。

両ネイティブバックエンドで実際に 1,500 ステップ学習し、独自に生成した 320 × 320 の 30 視点のうち 24 視点のみを最適化に使用しました。検証・テスト画像は使用していません。初期化は明示範囲内の中立グレーのランダム点 12,000 個、シード 73129 で、正解深度・法線・表面点を使いません。単位は未知／任意のままです。高密度化を有効にした最終数は 13,818 個と 9,532 個です。長期収束、速度、幾何精度、完全状態からの再開を示すベンチマークではありません。

リモートのネイティブ操作録画は実際の学習スナップショットの再生であり、リモートでのリアルタイム GPU 学習ではありません。学習ソース、履歴のあるビューアー、現在の配布版の受入検証は区別して記録します。段階ごとのファイル書き込み時刻は起動と I/O を含む概算です。ユーザーの写真、プロジェクト、録画、チェックポイントは含みません。再現用スクリプトと学習ソースは上記を参照してください。互換性のある外部 CUDA 実行環境が必要です。

</div>
