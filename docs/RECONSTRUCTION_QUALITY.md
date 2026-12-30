# Reconstruction admission and Gaussian quality regression

## Finding a model photo (RC13 candidate)

In **View → Camera Display → Camera Photos**, enter a complete, case-sensitive
view ID or part of a relative path. Press **Enter** or **Find next**. An exact
view ID takes priority. Path matches ignore case, include linked archive paths
and cycle in camera order. Search selects a row in the active trajectory.
It does not change the viewpoint. Use **Go to camera** separately. Typing,
clearing and unsuccessful searches leave the selection alone.

When available, the caption identifies the model file frame and unit before
display and layer transforms. The split comes from the matching model record.
It describes an assignment to `train`, `val` or `test`. It does not establish
that a training run used a particular pixel. Missing evidence leaves fields
absent. A retained pose may still be usable after a photo goes offline. The
panel only describes a photo as checked when the selected bytes pass the
existing checks and a decoded image is present. This does not establish point
visibility, occlusion, pose accuracy, metric scale or a BIM coordinate system.
Use [Reconstruction Review](RECONSTRUCTION_DIAGNOSTICS.md) for recorded tracks
and estimates of coverage.

中文：选择 **视图 → 相机显示 → 相机照片**。输入完整视图 ID（区分大小写，优先匹配）
或部分相对路径（不区分大小写，包括已关联的归档路径）。按 **Enter** 或 **查找下一张**
依次选中当前轨迹中的匹配项。需要切换视角时再点 **定位相机**。有依据时显示模型文件
坐标系、单位和记录划分，不包含图层变换。保留位姿不代表照片仍可用，照片核验也不能
证明测点可见、未被遮挡或模型具备测量精度。

日本語：**ビュー → カメラ表示 → カメラの写真** で、完全なビュー ID（大文字と小文字を
区別し、優先して照合）または相対パスの一部（区別なし、関連付け済みの保存先も対象）
を入力します。**Enter** または **次を検索** で現在のカメラ順に写真を選択します。
視点を移動するには **カメラ位置へ移動** を選びます。記録があれば、レイヤー変換前の
モデルファイルの座標系、単位、データの分割を表示します。写真の照合だけでは測点の
可視性、遮蔽状態、位置・姿勢の精度は判断できません。

## Read-only image review (2026-11-20)

Use **Review reconstruction** beside the training-source summary (shared by
3DGS and 2DGS), or the same entry in the mesh/depth/texture dialog. It launches
only `native/worker/reconstruction_review.py`, not a training worker, COLMAP,
mesh generation, or source recovery. Closing cancels that inspection process.
The mesh entry reads the selected model's bounded, literal-only `cfg_args`
source reference using the existing mesh metadata reader, not whichever dataset
happens to be active in the project. Unknown/relative references are refused.
Canonical model inputs additionally require the selected original camera dataset
to match the stored `input_data_identity`; inspection never relaxes mesh support.
Legacy model configurations with evaluation splitting or a custom image directory
do not receive an inferred training count: without a verified execution manifest
that membership is unavailable. Locked-camera validation is not labeled as a
passed SfM minimum-viability check.

The original list comes from the bounded recursive `input` tree. If unavailable,
an existing import manifest can enumerate archived photos only when every record
has an exact safe `trainingPath` to `archivePath` mapping. A video's frame count
alone cannot enumerate missing originals. `images` is never substituted as the
original list. Current-group registration comes from that group's validated
COLMAP image records; calibrations are counted separately. The training list is
the current `sparse/0` image list with verified undistorted PINHOLE references in
`images`, or a verified locked-camera train split. Absent/unsupported references
remain **not prepared or unverifiable**, not a count inferred from registration.

The list exposes full relative names, original membership, registration, training
membership and split. Filter unregistered images or file/identity problems; search
uses the full relative path. Nested equal basenames are independent. Unsafe paths,
links, Unicode/case-fold ambiguity, duplicate IDs, missing files and corrupt models
are refused or diagnosed, never resolved by basename or list position. Existing
admission thresholds and resume/mesh compatibility rules are not changed.

Choose an available component to inspect it; this does not select it for training.
The component summary uses the existing admission function and labels the stored
valid sparse-point mean ERROR in px. It is not a per-image projection residual.
Per-image error is deliberately unavailable until real observations and tracks
are evaluated; unknown is not zero. Registration coverage is not surface
completeness, metric accuracy or held-out quality. Candidate history without
verifiable model files is not fabricated.

Only an explicitly selected **Go to camera** action or double-click on a row with
a verified pose navigates. It uses a separate read-only sparse viewport in the
selected model's source frame (canonical frame for locked inputs), never the
possibly unrelated main model. Source center, orientation/roll and intrinsics
reuse the native source-camera path; unsupported distorted projection cannot
navigate. **Restore view** restores target, projection, orbit and distance, also
after free navigation. Originals can be previewed without a pose. Previews read
the original bytes on demand and are display-scaled, not the undistorted image;
the original file is never written.
Generic first-camera shortcuts cannot initiate review navigation. The selected
row is revalidated by stable identity, and the pre-navigation view is frozen at
click time while the asynchronous source check runs. Unusable same-frame display
geometry disables navigation rather than jumping in an unrelated viewport.

The versioned `gsw.reconstruction_review/1` report binds dataset path, component,
content SHA-256, size/time and directory membership. Navigation reruns the full
identity check; image reads verify exact image bytes and safe containment.
Changed sources expire the report and disable actions. Closing/superseding a
request invalidates late process/image callbacks. Viewing uses no CUDA. Limits:
20,000 images/views, 128 components, 256 MiB per model file, 2 GiB hashed input,
12,000 display-only sparse points, 32 MiB report and 30-second helper deadline.
Photo previews use one cancellable decode queue, at most 256 MiB encoded bytes
and 64 million source pixels; decoder allocation limits still apply. The image
is display-scaled to at most 1280 × 900, and only one image is decoded at a time.
Oversized sources stop with an unavailable report, not a partial quality pass.

Locked camera/transforms sources keep train/val/test membership and report SfM
registration as not applicable. Review does not send held-out images to SfM,
initialization or training. Existing canonical-camera restrictions on external
mesh/texture backends remain in force. All mesh methods share observation facts,
not a new claim that their camera readers support canonical inputs.

Remote acceptance surfaces: `native_reconstruction_review_contracts` (owned
binary/text, 2/9, paths, corrupt/missing sources, identity and split fixtures) and
`native_reconstruction_review` (actual native filter, photo thumbnail, isolated
camera pose/restore, three languages, both themes and normal/narrow layouts).
The existing `native_training_preflight` and language/camera gates remain intact.
Implementation, exact-source remote results, public release and local installation
are separate: this source change does not itself publish or install a version.

中文：训练和网格窗口共用“查看重建质检”。原始输入、当前分组注册图与实际训练图
分别列出；没有原图清单时不按计数捏造未注册照片。切换分组仅供查看。原图按需读取，
有效位姿仅在本分组独立稀疏预览中定位并可返回，不替换主模型。只读检查不启动生成，
不改门槛、预设、工程或原始数据；未知误差不填零。三语即时切换保留当前审阅状态。

日本語：学習・メッシュ画面で共通の「再構築の品質を確認」を使用します。元画像、
選択コンポーネントの登録画像、実際の学習一覧を分け、不明な一覧や誤差を捏造しません。
コンポーネントの閲覧は学習の選択を変更しません。元画像を必要時に読み込み、検証済み
姿勢への移動と復帰は独立した疎点群プレビューのみで行います。主モデル、工程、入力、
既存の受け入れ条件や非対応バックエンドの制限は変更せず、生成処理を開始しません。

## Shared workflow

COLMAP output components are not ordered by quality. The native compute backend now inspects every component before undistortion. A viable candidate needs at least 3 registered views, 100 finite sparse points supported by at least two registered images, at most 4 px reprojection error for those points, and at least 50% input-image registration. At least 95% of the sparse points must meet the point checks. Among viable components, registration coverage takes priority, then valid point count and reprojection error. Registration below 80% is reported as partial coverage, not hidden as success.

These are minimum viability thresholds, not guarantees of camera-baseline geometry, metric accuracy, complete surface coverage, held-out image quality or good appearance from arbitrary viewpoints. Intrinsics remain the responsibility of COLMAP and the training loader. Binary/text model consistency and finite poses are checked, but this gate is not a complete photogrammetric bundle-adjustment audit.

When the preferred coverage is unavailable, recovery makes at most two additional attempts: deterministic lower-angle initialization with the same calibration, then an optional SIMPLE_RADIAL single-camera reconstruction with a new database. Explicit camera models are not changed unless the user enables fallback. The reconstruction dialog has an immediately localized quality-recovery switch. Disabling retries does not disable admission checks.

Original input frames are retained in `input` before a registered/undistorted subset is published to `images`. Legacy datasets recover from their archived original photos/video; the recorded extraction rate or one unambiguous matching import configuration is required. Unknown rates, missing archives and frame-count mismatches stop recovery without publishing partial input. Existing training output is not removed until reconstruction admission succeeds. Optimizer-state resume never rebuilds or substitutes the original dataset; an invalid reconstruction blocks resume.

| Pipeline | COLMAP-based source gate | Remaining acceptance boundary |
| --- | --- | --- |
| 3DGS | Shared reconstruction recovery and admission; quick defaults 10,000 iterations / resolution 2, followed by refinement after densification | Representative held-out and geometric quality, not just training PSNR; preserve volumetric covariance, not the 2DGS surfel shader |
| 2DGS | Same gate; quick defaults 10,000 iterations / resolution 2; perspective-correct surfel snapshots and final viewport | Native center-sorted OpenGL compositing is not pixel-identical to the upstream CUDA tile renderer; held-out coverage remains untested |
| Bounded / unbounded TSDF | Re-check the available source dataset before mesh work | Source surface/depth quality; no voxel-state resume |
| SuGaR / GS2Mesh | Re-check the available source dataset before refinement/fusion | Independent real refinement/depth-fusion runtime acceptance |
| OpenMVS / COLMAP photo texture | Shared source admission before photo texturing; also inherited from native mesh jobs | Representative photo bake and material accuracy |

External, relocated or synthetic inputs without an available COLMAP dataset cannot receive a fabricated quality pass. Their existing backend-specific validation remains necessary. PLY warm starts and mesh previews are not full optimizer-state resume.

## 2DGS preset and native camera view

2DGS quick defaults are now 10,000 iterations and half-resolution (`-r 2`). Same-size CUDA/native comparisons show that quarter-resolution training still leaves fine needle artifacts at desktop resolution, so acceptance must not rely on thumbnail appearance. The upstream normal-consistency phase starts after iteration 7,000; the previous 7,000-iteration quick run never entered it. Explicit manual iteration/resolution settings remain unchanged. More Gaussians are not a quality target in themselves.

3DGS Quick Preview now shares the 10,000-iteration / half-resolution fidelity target. Its growth phase still ends at iteration 7,000, leaving 3,000 iterations of photometric refinement; its density threshold, volumetric covariance, optimizer and antialiasing settings are unchanged. 2DGS keeps its own surfel regularization and 5,000-iteration growth endpoint. This is not a transfer of the 2DGS normal-consistency loss or renderer into 3DGS. The native training dialog and its configuration defaults match the backend, and its explanation is updated together in Simplified Chinese, English and Japanese. Live language switching preserves edited iteration and resolution values.

The other preset profiles remain unchanged in both backends. The legacy Standard profile uses resolution 8 to limit resource use; it must not be interpreted as a guarantee of better fine-detail reconstruction than the new half-resolution quick run. Increasing training resolution raises runtime and memory demands. New defaults do not rewrite saved jobs, historical result metadata, manual options or full optimizer-state resume: a saved 7,000-iteration / resolution-8 job still runs and displays those explicit values. Retraining at higher resolution is a new generation job, not restoration of the old optimizer state.

Protected training results retain `cameras.json`, `training_backend.json` and `reconstruction_quality.json` beside their PLY. Source-camera view respects the camera's image-up/roll, calibrated vertical field of view and focal-axis ratio, and applies the same display/model coordinate transform as the model. Returning from source-camera view restores the prior orbit/projection settings. Orbiting away remains possible. A different viewport aspect ratio changes framing; this is not a pixel-identical photo viewer.

Two-scale PLYs select a native perspective-correct surfel shader. The bounds and per-fragment ray/surface intersection are directly adapted from the official 2DGS rasterizer with its research-use license retained. This removes the affine thin-disk approximation; 3DGS retains its existing covariance shader. Live 2DGS snapshots keep the original two-scale contract rather than fabricating a third scale. GPU tests exercise off-center perspective inversion, orthographic inversion, projected support bounds, projection-pole guards, and tilted-surface occlusion against opaque geometry. Native blending still uses center depth order and does not reproduce CUDA tile early termination; outside captured camera coverage no new-view quality guarantee is made.

COLMAP inputs containing only `points3D.ply` lack point tracks and reprojection errors needed by this admission gate. They cannot receive a quality pass by counts alone. New training may reconstruct from the original images; full-state resume does not do so and is blocked until a complete original binary/text reconstruction is supplied.

Chinese, English and Japanese monitoring show registered/input view counts and valid sparse-point counts, plus repairing, rejected, accepted or partial status. Language changes retain worker and model state. Historical/raw backend logs remain untranslated.

Media-import and training preflight entrypoints explicitly add the selected installed backend root to Python's module search path before loading the staged server. This applies to both 3DGS and 2DGS training checks and to the shared media-import path used by all generation pipelines. It does not depend on the developer checkout, launch directory or inherited `PYTHONPATH`. Isolated subprocess regression tests cover both loaders, and packaging runs the installed media-preflight entrypoint with Python isolated mode so a repository import cannot hide a missing staged dependency.

## Reproduced user regression (2026-10-01)

The supplied C0001 video produced 9 extracted frames, but the selected old component contained only 2 registered images and 31 sparse points. Another component contained 5 images but only 2 points. The original published training-images folder contained only two frames, so a second reconstruction could silently lose coverage. The 7,000-iteration result contained 16,845 Gaussians but did not represent a reliable multi-view model.

In an independent source-preserving replay of the original archived video, the corrected selection/recovery registered all 9 frames, produced 2,330 usable undistorted sparse points at mean reprojection error about 0.43 px, and generated 81,630 Gaussians at 10,000 iterations. Official CUDA renders visibly recover the exhibit. Mean training-view PSNR was 39.10 dB over 9 training views, with **zero held-out views**. This is regression evidence, not a novel-view quality benchmark. A nine-frame short video does not establish complete 360-degree coverage.

The final packaged-backend replay on 2026-10-02 used the corrected quick preset (10,000 iterations, resolution 2) and the same archived source video. It registered 9/9 frames, admitted 2,509 valid sparse points with mean reprojection error 0.424 px, and produced 111,689 Gaussians. Official CUDA evaluation at 964 x 542 measured mean training-view PSNR 36.44 dB over 9 training views and **zero held-out views**. The earlier quarter-resolution PSNR is not directly comparable to this half-resolution run. Training took about 6 minutes 32 seconds on the local validation device; this is not a general performance promise.

The installed native renderer was exercised with all 111,689 Gaussians at 1674 x 1032, using the calibrated source-camera view. The exhibit is visibly coherent in this view; fine background artifacts remain. Median frame times were 4.67 ms at rest and 5.77 ms while orbiting on the validation device. The resident/indexed and compatibility paths differed by at most one color-channel level; editing, delete/undo and residency cleanup passed. This evidence is from the real native viewport, not only a CUDA thumbnail. Moving the camera outside the captured views can still expose unobserved or poorly constrained surfaces. The source-camera control provides a reproducible starting view without automatically replacing the user's orbit at processing completion.

Development checks use Python with NumPy, plyfile, Pillow and trimesh; on Python 3.13+ the legacy server also needs `legacy-cgi`. See `scripts/requirements-native-checks.txt`. These check dependencies do not replace the pinned CUDA training runtimes.

## 3DGS quick-preset replay (2026-10-02)

The temporary project associated with the latest 97.4K-Gaussian screenshot was no longer present during the resumed task. It was not substituted with another user's project. A controlled replay instead used the preserved C0001 source video and the same independent, admitted nine-view reconstruction used for the final 2DGS regression: 9/9 registered views, 2,509 valid sparse points and mean reprojection error 0.424 px. Both 3DGS runs used identical source images/calibration, unchanged density settings and the volumetric CUDA renderer. The replay is a comparison of preset behavior, not a claim to have recovered the exact lost 97.4K model.

| Controlled 3DGS run | Iterations / training scale | Gaussians | Mean training-view PSNR at the **same** 964 x 542 evaluation size |
| --- | --- | --- | --- |
| Previous quick preset | 7,000 / resolution 8 | 100,188 | 19.21 dB |
| New packaged quick preset | 10,000 / resolution 2 | 176,541 | 36.09 dB |

There were 9 training views and **zero held-out views**. The previous preset's thin streaks and blurred appearance reproduced in the official CUDA renderer at desktop size, so this symptom is not exclusively a native display problem. The new half-resolution run visibly recovers the exhibit in both official CUDA and the installed native viewport at 1674 x 1032, including an interpolated-camera qualitative check inside the captured trajectory. Background display/glass artifacts and unobserved-view limits remain; the short video does not establish complete 360-degree coverage. The two changed parameters are evaluated together, not an ablation attributing all improvement to one of them. Training took about 124 seconds on the validation RTX 4070 Laptop GPU; hardware and source size affect timing.

The installed native renderer drew all 176,541 new Gaussians. Median frame times on the initial pass were 5.17 ms at rest and 5.72 ms while orbiting. That pass met the existing strict resident/indexed-versus-compatibility image comparison (maximum difference one 8-bit channel level), editing, delete/undo and GPU-residency cleanup; subsequent pixel-equivalence repeats are qualified below. Both actual CUDA training backends also passed complete optimizer/Adam/RNG-state pause/resume checks against uninterrupted continuation. Both runtime preflights, media preflight, three live languages and completion/edit access across the generation capability matrix passed. The native CTest suite passed 44/44; the packaged worker check suite ran 134 tests with 8 documented runtime-specific skips, and the broader backend suite ran 100 tests with 1 skip.

Supplemental repeats found a resident/compatibility differential above the strict one-level tolerance on **both** the old-preset replay and a delivered copy of the upgraded model: maximum channel difference two, involving a very small number of the 1,259,648 compared pixels. The earlier upgraded-model pass does not establish repeatable strict equivalence. An added complete source-order comparison verifies the draw order rather than assuming it from visually similar frames. The differential-test threshold has not been relaxed; pixel-equivalence failure remains a failing return code while independent editing and cleanup checks still execute. The exact real-model floating-point precision boundary remains an open acceptance gate, distinct from the large visible streak/blur regression. Neither shader arithmetic nor depth-order caching was changed in this upgrade to hide that gate. Do not report every supplemental render check as passed.

## Orthographic projected support regression (2026-10-03)

The native volumetric 3DGS shader previously used the perspective covariance Jacobian in orthographic view. Its footprint incorrectly changed with depth and did not follow orthographic zoom consistently. Orthographic projection now uses the constant focal-axis Jacobian; perspective projection retains its depth-dependent Jacobian. The existing perspective-correct 2DGS surfel path is unchanged.

The real OpenGL framebuffer regression covers both 3DGS and 2DGS, on resident/indexed and compatibility paths. On the validation device, the same orthographic fixture occupied 92 x 138 pixels at baseline, nearer and farther depths. Model scale 1.5 produced 138 x 208 pixels, and view zoom 1.19048 produced 110 x 164 pixels. Perspective support still changed from 92 x 138 to 142 x 212 nearer and 68 x 102 farther. The old volumetric shader failed the depth-invariance gate before the fix; the corrected paths pass without loosening tolerances. These are projected-support tests, not training-quality or photogrammetric-accuracy measurements. The independent occasional two-level real-model resident/compatibility precision gate described above remains open.

中文：修复 3DGS 正交投影仍使用透视协方差导数的问题，保持真实模型缩放和视图缩放。3DGS、2DGS 的驻留/索引与兼容渲染路径均通过真实 GPU 画面尺寸回归。该检查不代表重建质量提升，也不关闭上文尚未解决的真实模型像素精度验收项。

日本語：3DGS の正投影で透視投影用の共分散ヤコビアンを使用していた不具合を修正し、モデル倍率とビュー倍率を維持しました。3DGS・2DGS の常駐／インデックス描画と互換描画で、実 GPU の投影サイズ回帰が通過しました。再構成品質の改善を示す測定ではなく、上記の実モデルの画素精度ゲートは引き続き未解決です。

Primary references: [COLMAP camera-model guidance](https://colmap.github.io/faq.html#camera-models), [COLMAP reconstruction format](https://colmap.github.io/format.html), the [official 3DGS implementation and resolution options](https://github.com/graphdeco-inria/gaussian-splatting), and the [official 2DGS implementation](https://github.com/hbb1/2d-gaussian-splatting). Official 3DGS and 2DGS remain under their upstream research-use licenses, included in the package; no upstream renderer code is relicensed as MIT.
