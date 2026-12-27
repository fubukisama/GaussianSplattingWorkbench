> **[RC39 中文进度 · 2026-12-27](docs/rc39-progress/README.zh-CN.md)** · [RC39 source](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/6b3ed4beec97e324dbba761ae81565f969f7d4ed) · [JSON](docs/rc39-progress/index.json)
>
> 本页只记录进度。下方 Windows 预览安装器不包含 RC39。<br>
> This branch tracks progress. The Windows preview below predates RC39.<br>
> このブランチは進捗の記録用です。下記の Windows プレビューに RC39 は含まれていません。
>
> [RC34 历史快照](docs/rc34-progress/README.zh-CN.md) · [RC34 source](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787) · [RC34 JSON](docs/rc34-progress/index.json)

<div lang="en">

<p align="center">
  <img src="native/assets/gsw-app-icon.png" width="88" alt="Gaussian Splatting Workbench icon">
</p>

<h1 align="center" lang="en">Gaussian Splatting Workbench</h1>

<p align="center">
  <strong>From photos and known cameras to editable Gaussian scenes.</strong>
</p>

<p align="center">
  <a href="README_RELEASE.md#download-the-preview" title="Get the published Windows preview"><img src="https://img.shields.io/badge/native_preview-public-2563eb?style=flat-square" alt="Published native preview"></a>
  <a href="README_RELEASE.md#before-you-start" title="Windows platform and runtime requirements"><img src="https://img.shields.io/badge/platform-Windows_x64-334155?style=flat-square" alt="Windows x64"></a>
  <a href="native/LICENSE.md"><img src="https://img.shields.io/badge/desktop_license-GPL--3.0--or--later-16a34a?style=flat-square" alt="Original native desktop: GPL-3.0-or-later"></a>
</p>

<p align="center">
  <strong lang="en">English</strong> · <a href="README.zh-CN.md" lang="zh-CN">简体中文</a> · <a href="README.ja.md" lang="ja">日本語</a>
</p>

<p align="center">
  <a href="https://github.com/fubukisama/GaussianSplattingWorkbench/releases/download/v0.3.9-native-preview.20261120.1/gsw-windows-x64-preview-start.zip"><strong>Download the managed starter (Windows x64, ZIP)</strong></a> ·
  <a href="https://github.com/fubukisama/GaussianSplattingWorkbench/releases/download/v0.3.9-native-preview.20261120.1/SHA256SUMS">SHA-256</a> ·
  <a href="README_RELEASE.md#english">Install &amp; update guide</a>
</p>

<p align="center">
  <a href="docs/README.md">Documentation</a> ·
  <a href="CHANGELOG.md">Changelog</a> ·
  <a href="native/README.md">Build from source</a> ·
  <a href="https://github.com/fubukisama/GaussianSplattingWorkbench/issues">Report a bug</a>
</p>

---

**Gaussian Splatting Workbench (GSW)** connects photogrammetry, 3DGS / 2DGS training, multi-model editing and traceable export in a native Windows application. Start with photos or video, preserve an external camera solution, or bring in a model you already have.

**First launch:** Extract the [managed preview starter (f4b5886)](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview.20261120.1) into an empty folder. In `bin/`, open **Gaussian Scene Workbench Launcher.exe**.

**Enable automatic updates:** In **Help → Software updates…**, select **Preview**. Keep **Check automatically in the background (no popups)** enabled and turn on **Download automatically and install on normal exit**. A verified update takes effect after you exit normally and reopen the same launcher.

[Why GSW](#why-gsw) · [Choose your starting point](#choose-your-starting-point) · [Capabilities](#capabilities) · [Get started](#get-started) · [Documentation](#documentation)

## Watch it in action

**From 16 photos to a saved model.** Each recording starts with an empty project: select and import the synthetic photos, let COLMAP solve the cameras and generate a sparse point cloud, then watch the model take shape in Task Preview and save the project. Both show the whole GSW window in one uninterrupted take, with no precomputed cameras or model.

### 3D Gaussian Splatting

<p align="center">
  <a href="docs/media/gsw-3dgs-photos-to-model.mp4">
    <picture>
      <source media="(prefers-reduced-motion: reduce)" srcset="docs/images/gsw-3dgs-photos-to-model-poster.png">
      <img src="docs/images/gsw-3dgs-photos-to-model.gif" width="800" alt="Full GSW window: importing photos, solving cameras with COLMAP, training the 3DGS robot in Task Preview and saving the project">
    </picture>
  </a>
</p>

[Full 3DGS recording (MP4)](docs/media/gsw-3dgs-photos-to-model.mp4)

### 2D Gaussian Splatting

<p align="center">
  <a href="docs/media/gsw-2dgs-photos-to-model.mp4">
    <picture>
      <source media="(prefers-reduced-motion: reduce)" srcset="docs/images/gsw-2dgs-photos-to-model-poster.png">
      <img src="docs/images/gsw-2dgs-photos-to-model.gif" width="800" alt="Full GSW window: importing photos, solving cameras with COLMAP, training the 2DGS robot in Task Preview and saving the project">
    </picture>
  </a>
</p>

[Full 2DGS recording (MP4)](docs/media/gsw-2dgs-photos-to-model.mp4) · [Recording setup and source](docs/media/README.md#photos-to-model-in-one-take)

<sub>The 50 FPS GIFs hold captured frames as needed without generating new ones. Open an MP4 for the larger recording with the original timing.</sub>

### Inspect, edit and export the same robot

Orbit, pan and zoom, switch between Gaussian and point-cloud views, move the robot and undo, then export the PLY. This is the same 3DGS model saved above, opened in a separate project for the walkthrough.

<p align="center">
  <a href="docs/media/gsw-robot-model-operations.mp4">
    <picture>
      <source media="(prefers-reduced-motion: reduce)" srcset="docs/images/gsw-robot-model-operations-poster.png">
      <img src="docs/images/gsw-robot-model-operations.gif" width="800" alt="Full GSW window: orbit, pan and zoom the same robot, switch to point-cloud view, move and undo, then export the PLY">
    </picture>
  </a>
</p>

[Full operation recording (MP4)](docs/media/gsw-robot-model-operations.mp4) · [Chapters and source](docs/media/README.md#operate-the-same-robot)

<details>
<summary>Earlier operation recording and training material</summary>

[Window walkthrough on saved models](docs/media/gsw-native-operation.en.mp4) · [Subtitles](docs/media/gsw-native-operation.en.srt) · [Earlier operation excerpts](docs/media/gsw-native-preview.en.gif) · [Earlier training footage](docs/media/README.md#native-training-in-one-take)

</details>

## Development highlights

The [December 9 development build](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/594d7d0ce37d8dcc5c2c5e9cc9053e6f4df7ad4b) keeps calibrated photos aligned to visible model depth during orbit. Recent development builds also support [single-file projects](docs/PORTABLE_PROJECTS.md), [LAS/LAZ point clouds](docs/LAS_POINT_CLOUDS.md) and [Gaussian GLB export](docs/GAUSSIAN_GLB.md). These are development features, separate from the public starter linked above.

[Full-resolution point-cloud crop and tiling](docs/SOURCE_CLOUD_CROP.md)

<details>
<summary>Earlier interface gallery</summary>

Click an image to inspect the full-size controls. These are real application screens, not mockups.

<table>
<tr>
<td width="50%"><strong>1. Add photos or video</strong><br><a href="docs/images/readme/en/import.png"><img src="docs/images/readme/en/import.png" width="440" alt="English media import form with camera input policy and managed source list"></a></td>
<td width="50%"><strong>2. Inspect initialization</strong><br><a href="docs/images/readme/en/initialization.png"><img src="docs/images/readme/en/initialization.png" width="440" alt="English initialization controls with bounds, points and camera relationship diagram"></a></td>
</tr>
<tr>
<td width="50%"><strong>3. Review training settings</strong><br><a href="docs/images/readme/en/training-3dgs.png"><img src="docs/images/readme/en/training-3dgs.png" width="440" alt="English 3DGS training form with resolution, quality controls and memory-pressure policy"></a></td>
<td width="50%"><strong>4. Export a separate result</strong><br><a href="docs/images/readme/en/export.png"><img src="docs/images/readme/en/export.png" width="440" alt="English model export form with format, coordinates, units and output path"></a></td>
</tr>
</table>

[View the 2DGS settings screen](docs/images/readme/en/training-2dgs.png) · [Capture source and image hashes](docs/images/README.md#workflow-ui-gallery)

<sub>Captured in public CI with independent synthetic inputs, from the previous-name build `ac5c77b` (2026-10-29). These examples show controls—not executed training, GPU performance, current-build delivery acceptance or reconstruction quality. Values and runner paths are test fixtures, not recommended settings or user data.</sub>

</details>

<details>
<summary>Mixed-model viewport example</summary>

![Native viewport showing independent Gaussian, mesh and point-cloud test layers](docs/images/native-viewport-fixture.png)

<sub>Actual viewport capture from a synthetic mixed-model regression scene (2026-10-27). This older snapshot demonstrates layer display, not current UI acceptance or reconstruction quality. [Image provenance](docs/images/README.md).</sub>

</details>

## Why GSW

### Keep the whole experiment connected

Associate datasets, reconstruction, training jobs and results in one project. Monitor progress, pause compatible training safely, and compare experiments without replacing earlier models. Persistent batch tasks can continue independently of their observation window.

### Treat cameras and scale as data, not assumptions

Import known cameras with their full intrinsics, poses and data splits. The locked-camera route does not silently rerun SfM. Keep initialization, coordinate transforms, scale constraints and independent checks traceable; unknown units stay unknown.

### Inspect and edit alongside the original

Work with Gaussian models, 2DGS surfels, point clouds and meshes in one viewport. Select objects or supported point subsets, transform and crop with undo, then export a separate result. Existing source files and training checkpoints are not rewritten by viewport edits.

## Who it is for

- **Reconstruction researchers:** keep inputs, effective settings, camera policy and evaluation provenance together.
- **Scene editors:** inspect multiple results, adjust supported models and prepare format-specific exports.
- **Known-camera workflows:** bring calibrated, synthetic or externally reconstructed camera data without treating every input as a new SfM problem.

GSW is general-purpose: small objects, rooms and buildings are workflows, not hardcoded experiment templates.

## Choose your starting point

### Photos or video

Add media or link a dataset, reconstruct cameras with COLMAP, then train 3DGS or 2DGS. Follow the stages from sparse reconstruction and initialization to training preview and final output. [Import & reconstruction](docs/WORKSPACE_DROP.md) · [Training & full-state resume](docs/TRAINING_RESUME.md)

### Known cameras

Validate camera conventions, units and train / validation / test splits; choose and inspect initialization before training. Preserve the locked solution and recorded transform chain through supported exports. [Cameras & initialization](docs/CAMERA_SCALE_P0.md) · [Distance, baseline & control points](docs/CAMERA_SCALE_P1.md)

### Existing models

Import supported PLY / SPZ files, compare independent layers, adjust visibility and transforms, and export without rerunning training. [Multiple models](docs/MULTI_SCENE_IMPORT.md) · [Coordinates & units](docs/SCENE_COORDINATES.md)

## Capabilities

| Workflow | Available in GSW | What to check |
| --- | --- | --- |
| View and edit | Gaussian / 2DGS, point-cloud and mesh layers; selection, transforms, crop and undo | Supported source attributes and format-specific edit/export limits |
| Reconstruct | Photo / video import, dataset linking and COLMAP jobs | A compatible external COLMAP/runtime installation |
| Train and resume | Native 3DGS / 2DGS jobs, progress, safe pause and compatible complete-state resume | Matching backend and input identity; a PLY warm start is not full-state resume |
| Extract geometry | Rendered-depth point clouds and optional TSDF, SuGaR / GS2Mesh routes | Method-specific cameras, depth, runtime and scale requirements; not every route supports every input |
| Measure and compare | Paired-image PSNR / SSIM and independent geometry reports, including background / CLI tools | Valid reference data, alignment, units, splits and comparable measurement settings |

Gaussian delivery includes PLY / SPZ. Point-cloud and mesh exports have their own format and attribute rules; one supported format does not imply identical support for every representation. [Full pipeline matrix](docs/GENERATION_PIPELINES.md) · [Geometry routes & limits](docs/MESH_GENERATION.md) · [Gaussian export fidelity](docs/GAUSSIAN_PLY_BAKING.md)

## Get started

1. **Start with the Windows x64 managed preview.** Follow the [install & update guide](README_RELEASE.md#english), or [build the native application](native/README.md). A source ZIP is not a ready-to-run build.
2. **Choose viewing or compute.** Opening supported existing models does not require a training environment. Reconstruction and training use separately configured runtimes; CUDA training requires compatible NVIDIA hardware and backend dependencies. [Runtime setup](docs/WINDOWS_NATIVE_RUNTIME.md)
3. **Start with a small project.** Import a model, add media, or validate a known-camera dataset. Check the effective settings and output location before a long run.

The native interface supports **English, Simplified Chinese and Japanese**, with immediate language switching. Memory and GPU requirements depend on image resolution, model size and the selected method; there is no universal VRAM or quality guarantee.

> **Preview scope:** compatible full-state resume is specific to the native 3DGS / 2DGS backends. Rendered-depth geometry is an appearance proxy, not a certified material boundary. A completed task, low fitting residual or successful preview does not establish independent geometric accuracy.

## Documentation

- **Training & experiments:** [Pause / resume](docs/TRAINING_RESUME.md) · [Runtime controls](docs/RUNTIME_DECOUPLING.md) · [Quality measurement](docs/TRAINING_QUALITY.md) · [Persistent batches](docs/RECORDED_PLY_AND_BATCH.md)
- **Cameras & geometry:** [Known cameras](docs/CAMERA_SCALE_P0.md) · [Scale constraints](docs/CAMERA_SCALE_P1.md) · [Initialization, depth & evaluation](docs/GENERAL_RECONSTRUCTION.md)
- **Desktop & delivery:** [Display / navigation](docs/VIEWPORT_DISPLAY.md) · [Large-model budgets](docs/RESOURCE_BUDGETS.md) · [Updates / rollback](docs/NATIVE_UPDATES.md) · [Build from source](native/README.md)

[Browse all guides →](docs/README.md)

## Feedback and development

Report a reproducible issue with the version, relevant settings and a small non-private example where possible. Do not post private photographs, checkpoints or credentials in public issues. [Issue tracker](https://github.com/fubukisama/Gaussian-Scene-Workbench/issues) · [Native CI and diagnostics](docs/NATIVE_CI.md)

## License

The original native desktop is **GPL-3.0-or-later**; other original code and third-party components retain their own licenses. Graphdeco research backends have separate non-commercial restrictions—GPL does not grant commercial rights to every backend.

[License guide](docs/LICENSING.md#english) · [Native scope](native/LICENSE.md) · [Repository license](LICENSE) · [Third-party notices](THIRD_PARTY_LICENSES.md)

</div>
