<div lang="en">

# Changelog

[English](CHANGELOG.md) · [简体中文](CHANGELOG.zh-CN.md) · [日本語](CHANGELOG.ja.md)

User-facing changes to Gaussian Splatting Workbench, newest first. This recovered
history covers 2026-10-23–30; it is a curated summary, not a reconstruction of every
older change. Dates use Japan time. [Complete source history](https://github.com/fubukisama/GaussianSplattingWorkbench/commits/main/).

**Status key:** **Implemented** means the linked source change exists. It does not
mean full verification, a public Release or installation on a particular computer.
Those require their own exact-version evidence. See the [download guide](README_RELEASE.md)
for the published Windows preview and [update/rollback guide](docs/NATIVE_UPDATES.md)
for managed installations. CI artifacts and local preview deliveries are not
automatically public Releases.

Future user-facing additions, changes and fixes must update all three changelogs
in the same change, with affected capabilities, limitations and verification or
delivery status. Implementation, verification, publication and installation remain
separate claims.

## 2026-12-29

- **Windows first installation.** If a file is briefly in use, the installer
  retries only the final folder rename, checking the staged files and
  destination again. It will not overwrite an existing folder or repeat the
  signed download. A persistent failure is still reported. Existing installations
  and the preview update channel are unchanged.
  [Fix commit](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bd0a087124780e9410d67ae119b40a9c1eb778b1) ·
  [Previous installer](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8ef45bb5b224fb339f3739cac0c34e308ebe1166/native/src/NativeFirstInstall.cpp)

## 2026-12-23

- **Fitted photo coverage.** In 3DGS and 2DGS, Fit Photo with Surroundings
  in front at 100% opacity covers the active photo field without showing
  Gaussians through depth gaps or transparent texels. Depth maps now allow
  a 2048 px long edge and the local depth estimates use half rather than
  quarter resolution in this mode. When switching cameras, newly exposed
  areas prefer nearby colours visible on the same depth layer in the photo
  to reduce foreground ghosts. Filling gaps reuses verified colours from
  the current frame instead of reprojecting every neighbour. The photo
  stays visible on the first frame of a drag or viewport resize.
  Fill is for viewing, not measurement. Strict Surface Projection,
  translucent and rear layers, source images and models are unchanged.
  [Previous behavior](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ed7bb0f6ea7ece0ca172daa78101c7228ad115b8)

## 2026-12-20

- **Reconstruction diagnostics:** 3DGS, 2DGS and the mesh/depth dialogs now show a
  read-only risk summary. Inspect per-image matches, RMS and P95 pixel errors,
  detail and flags, locate areas with fewer than three views, and export all
  results to JSON. Tie point support is distinct from estimated visibility at
  a selected Gaussian iteration. Missing tracks stay unknown. This does not
  change training inputs, camera poses or admission thresholds.
  [Method and limits](docs/RECONSTRUCTION_DIAGNOSTICS.md) · [Previous review](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/181382ddec18edda2dc1fd41483cec0bd6dbb4d0)

## 2026-12-17

- **Selection and orbit (implemented).** In edit mode, drag from empty space to orbit
  without clearing selected models or points. A plain click on empty space clears the
  selection. Both themes use open corner marks at rest and full edges during transforms.
  **View → Tight Selection Bounds** is optional and remembered. It estimates the middle
  98% of retained point centers per local axis. Small or preview-only data keeps full
  bounds. The display option never crops data or changes picking, pivots or exports.

- **Edit History:** Undo and redo point deletions, moves, rotations and scales in
  commit order regardless of the current tool. Hover to preview the next step or
  open Edit History under Edit or View to jump to a step. A new edit clears later
  steps. History is session-only; reopening combines saved deletions per editable
  layer. File formats and sources stay unchanged. [Previous behavior](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/911bc15fe71e4ed4add16f6004f7aa238bb0fa56)

- **Dark viewport:** At rest, the selection box highlights the actual corners
  and leaves the edges open to keep sparse points and Gaussian silhouettes visible.
  Dragging shows the full outline, with finer strokes on small selections.
  Light mode, model geometry, selection and project files are unchanged.
  [Original edit bounds](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b4d609b07e93ba645b76a12ba2fae807d03355f9)

## 2026-12-16

- **The edit box follows the remaining model.** Deleting points, undoing,
  redoing or reopening a saved crop now updates the selection box, Find Model
  and the transform gizmo for point clouds, 3DGS and 2DGS. Solid near edges,
  subdued dashed back edges and short corner accents clarify depth. The source
  frame, grid and export reference stay fixed. No project conversion is required.

- **Viewport and tooltips (implemented):** Hovering over a model or the initialization preview no longer covers it with instructions. Hover over View Trackball for shortcuts. Long tips in toolbars, dialogs and lists wrap to suit the screen and UI scale. Only the popup abbreviates exceptionally long content. Both themes keep their original tooltip text colors; controls, files and training are unchanged.

- **Photo detail and free orbit (candidate):** Left-drag now orbits
  continuously through 360° in both directions, even across the poles.
  Choose Upright Orbit to keep the scene vertical. Front overlays on
  3DGS and 2DGS prefer the calibrated photo over a consistent visible
  surface, without tint from the trackball. Depth estimates are for
  display only. Strict projection, Go to camera and files are unchanged.
  [Previous photo boundary](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/817afaf1905a92cd226f0406187a290facc8c0db)

- **Photo outline (candidate):** In Fit Photo with Surroundings, the
  active 3DGS or 2DGS model is temporarily clipped to the projected photo
  boundary. Turning the overlay off restores the full model. This only
  affects display; it does not delete splats, move the camera or change
  the other photo modes. [Previous overlay](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aadd14251391681683c9ad45ee2935223e5e4fca)

## 2026-12-15

- **Consistent orbit:** The scene's camera poses now define the vertical
  even while protected task photos are unavailable or loading. Showing or
  hiding photos no longer switches rotation behavior. [Overlay changes](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/dc9ba798f36d0adfc256322f4b85f01c79529acf)

- **Photo overlay and orbit (candidate):** Fit Photo with Surroundings
  keeps the subject aligned and warps the surrounding photograph as you
  orbit. Extended areas are visual estimates, not measurement data.
  Fit Photo to Surface, the tilted sheet, whole photo and strict projection remain
  available. In calibrated scenes, left-drag orbits upright with photos
  on or off; hold Alt and drag a colored arc to rotate about its axis.
  Go to camera shows the full matching calibrated photo. Orbiting returns
  to surface fit without changing the lens. This affects the display of
  3DGS and 2DGS, not the data or measurement accuracy.

- [Scene photo and navigation changes](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bcad881f083fa6795344df25b2c4637c970a3e29)

- **Show Images follows the scene.** In 3DGS and 2DGS, the full photo now tilts around the subject without being cut up by scene depth. Near edge-on views only the display plane’s tilt is limited. Drag and pan use the normal viewport controls by default. Registered Photo Overlay, strict projection, Object Orbit, Terrain Navigation and Go to camera remain separate choices. The photo plane is for viewing, not measurement. No retraining or project conversion is required.

## 2026-12-14

- **Free orbit with photos.** Registered overlays now follow the live 3DGS or 2DGS view. Dragging reveals other sides of the model, and releasing the mouse or switching photos no longer restores a capture pose. Use **Go to camera** to move to a capture. Background fill is for viewing only. No model edits or retraining are needed.

- [Registered navigation implementation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0eba8241d64d86f22c5cd5738c6901e8ed7c55b5)

- **Registered photo navigation.** 3DGS and 2DGS now keep the selected photo and model moving together between camera positions. Opening a photo in free view no longer depends on a distant scene centre being in front of its camera. In **Object Orbit**, left-drag to orbit and right-drag horizontally for deliberate roll. Choose **Terrain Navigation** to keep the horizon level and turn with the right button. Middle-drag or Ctrl+left-drag pans. The separate whole-photo and strict surface modes, camera calibration, model files and training remain unchanged. [Viewport source](native/src/NativeViewport.cpp)

## 2026-12-13

- **Registered Photo Overlay** is now the default for Show Images. The model and intact photo use the same calibrated camera. Orbit to follow nearby captures, or lock a photo and pan, rotate or zoom them together. A blue outline marks the frame before the image appears. Locating a camera fits the entire photo even in a narrow viewport. Switch to Whole Photo in Scene for a centered reference, or Strict Surface Projection for depth checks. The change applies to 3DGS and 2DGS and does not edit camera poses or source data. [Previous display](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a1a9faae962d1bd321870fac0d1c6c87e421358f)

- **Reconstruction review.** The six photo columns now fit their translated headings and font size. You can still resize columns or scroll across the table. Input, registration and training counts stay visible. Expand **Dataset and diagnostics** with a click or Space to read paths, list sources and admission reasons. Narrow windows reserve room for photo rows at large text sizes. The summary returns after camera navigation. This read-only view does not alter 3DGS, 2DGS or other training inputs or thresholds. [Previous layout](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a1a9faae962d1bd321870fac0d1c6c87e421358f)

## 2026-12-12

- **Whole Photo in Scene** now displays the entire verified camera image at its original aspect ratio. Orbit to follow the nearest view or lock a photo. The image no longer bends around splats or fills gaps with nearby colours. In free view, camera cards and the trackball stay out of the foreground photo. Opacity starts at **100%** (previously 50%); lower it or place the photo behind the model to compare. Use **Strict Surface Projection** for depth-aligned inspection. Shared by 3DGS and 2DGS; no source images, camera poses or models are changed. [Previous behaviour](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01456391ba2bcafc25c228e39490e556efb4dfd5)

- **Adaptive workspace.** Toolbar labels give way to icons before commands move into More actions. The brush radius label and editor stay together. Default side panels now share space with the scene and wrap long paths. The task area starts compact when idle and makes room for records, training and logs. Manually sized docks retain their layout; Reset Workspace Layout restores adaptive defaults. Short viewports move tools and shorten the selection hint; full shortcuts remain in viewport details. This changes presentation, not model data, camera poses or training settings. [Previous workspace](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01456391ba2bcafc25c228e39490e556efb4dfd5)
- **Render toolbar:** Show Images now uses spare room beside Show Cameras for its label. In a narrower window the label folds away before whole controls move to overflow. The photo toggle and its menu arrow have separate space, and the SH Display arrow stays centered. The photo shortcut (**Ctrl+Shift+I**) and display modes are unchanged. [Previous toolbar](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4f15c3390ea6aa6cb31e0c977bd4bb80b7524aad)
- Fixed the whole-photo reference breaking into fragments or disappearing during zoom, orbit and pan in 3DGS and 2DGS scenes. The rear layer still leaves foreground geometry visible. Strict surface projection, camera calibration and original files are unchanged. Windows crop verification now releases temporary PLY files before cleanup. [Previous reference implementation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e93e3a97ad670f559ef3741586c323f2ded14e32)
- **Photo overlays during navigation.** With Show Images enabled, dragging now follows the view and updates Camera Photos when a verified image is ready. Lock Current Photo holds the image, not the camera. The whole-photo view separates measured surfaces from a planar background to prevent foreground streaks across depth breaks. Only matching, low-contrast background samples may bridge an uncovered edge for visual comparison. Use strict surface projection for depth checks. No source image, pose or model is edited. [Previous display path](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4f15c3390ea6aa6cb31e0c977bd4bb80b7524aad).
- **Compare the whole selected photo in the scene.** Click **Show Images** beside **Show Cameras**, or press **Ctrl+Shift+I**. Use the arrow for **Strict Surface Projection** if you only want depth-supported pixels. The whole reference zooms and orbits with the scene; placing it behind the model keeps visible geometry in front. Areas without reliable depth are for visual comparison, not measurement. Neither mode moves the camera, edits the 3DGS/2DGS model or retrains it. [Viewport implementation](native/src/NativeViewport.cpp) [Earlier surface-only overlay](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d2fb76acaeee2a317fb636a6aab00375ae3729a).
- **Full-resolution point-cloud crop and tiling.** Use **Scene → Crop and Tile Source Point Cloud…** for a single box or non-overlapping grid. It reads original PLY or LAS/LAZ records, not the viewport sample, and honors existing deletions and source coordinates. Add new portable layers or export to a new folder; failures and cancellation leave originals intact. No change to mesh/Gaussian editing. [Usage, limits and CLI](docs/SOURCE_CLOUD_CROP.md). [Implementation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9ce18e61a1cbf7369bb9976406860940c3d26414). E57 tiles retain the source station name and pose; the project tree shows the tile filename separately.

## 2026-12-10

- **Calibrated photos remain visible over layered 3DGS and 2DGS surfaces.** Photo overlay now recognizes supported surfaces made of several translucent splats while retaining the depth, facing and occlusion checks. If there is no aligned area, a labeled side preview shows the calibrated image without shifting the view. The model, **Go to camera**, photo opacity and original file are unaffected. Display only; no change to training or measured accuracy. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d2fb76acaeee2a317fb636a6aab00375ae3729a)

## 2026-12-09

- **Project Save retains point deletions and crops.** Save, Save As and reopen retain the exact trimmed state of editable point clouds, 3DGS and 2DGS without changing the original model. A package with saved edits requires the current reader; older packages still open. Export a separate cropped PLY to share only the kept points. During an active writer, Save still updates the recovery workspace without replacing the existing single-file project. [Project and compatibility details](docs/PORTABLE_PROJECTS.md)

- **Calibrated photos stay aligned while orbiting.** 3DGS and 2DGS use visible display depth to project the photo onto matching areas instead of placing a flat image through the scene. Occluded or unsupported areas keep the model visible. Front/back, opacity, the archived original, and the complete comparison at **Go to camera** are still separate. Display only; no retraining, model edits, or accuracy claim. [Viewport source](native/src/NativeViewport.cpp)

- **Training checkpoints in Chinese and Japanese paths.** 3DGS and 2DGS now write periodic checkpoints at their original paths even when an older Windows PyTorch would wrongly report a missing folder. Failed writes do not replace a previous complete file. Full-state pause and resume still use the existing verified checkpoint and compatibility checks; a retained PLY or legacy periodic file is not a full-state resume. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/56f2bf4afecf155a213c094d12bfdea5d4024070).

- **Scene photo overlay keeps the current view.** The verified calibrated photo is shown on a scene reference plane in both 3DGS and 2DGS. Orbit, pan, zoom, and photo changes no longer switch the view to the capture camera; Go to camera remains separate. The plane is a display aid, not a measured surface, and does not retrain or edit the model. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14108f8c19f44779939ea6107207a863491bf17e)

## 2026-12-08

- **Show a camera photo in its folder.** In the Camera Photos dock, select the photo, then click the folder icon beside **View original**. Windows Explorer selects the file bound to that camera (the archived original for a training task). Missing or replaced photos do not open a different file. The preview, model and photo bytes stay unchanged. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a9e135d2f22b314592d265826b99fa56f7d1a252).

- **Camera photos fit the dock.** **View original** and double-clicking a camera card now show the whole archived photo at its aspect ratio, including when the dock is resized. Higher-resolution image data is still used; the original file and calibrated overlay are unchanged. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98e6db0eab48dcf133ad706f047a92f624e552b7).

## 2026-12-03

- **Re-export after reopening a survey project.** When Save As and Open rebind the same layer in quick succession, the viewport loads the newest working file. The visible point cloud and Export Model now refer to the relocated survey rather than the old session. [Prior observed source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/176b724e0a2ad7616a57a4b56f6ba86103426e95).

- **Safer LAS/LAZ input.** A truncated compressed survey is refused before decoding. A private background process handles external survey data; cancellation or a codec failure leaves the workbench, active layers and destination files intact. [Format notes](docs/LAS_POINT_CLOUDS.md) · [Original observed source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fea61f03cd96c90986ee9ef3b1b11bb7dad467ce). The codec ships with the application; the independent test reader is not needed on the desktop.

## 2026-12-02

- **LAS/LAZ point clouds.** Import or drop standard non-waveform LiDAR surveys, display RGB/intensity and export full-source LAS or losslessly compressed LAZ. Portable projects retain original integer coordinates, scales, offsets and survey attributes; unsupported records and interrupted writes do not silently replace data. [Formats and limits](docs/LAS_POINT_CLOUDS.md) · [Previous import/export behavior](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2c91e2556ce2029a653db46c12b1f4333078a6d8).
- **Batch Gaussian GLB:** Selected Models and All Visible Models can now write one GLB per object in a new folder. The files preserve shared scene placement, edits/crops and the distinct 3DGS ellipsoid or 2DGS disc appearance. Selected hidden objects are included only when explicitly selected. PLY remains the default; uncalibrated or unsupported members stop the batch without replacing anything. [Format and viewer compatibility](docs/GAUSSIAN_GLB.md) · [file/appearance acceptance harness](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8d5b1754f81639ccbfc6e4e7e9eb9846557ad25a).


- **XYZ/CSV point cloud import.** Reopen standard Workbench text exports directly, or preview and map external coordinate, color and intensity columns. Portable projects retain original values and missing readings; failed/cancelled imports leave the scene unchanged. The existing six-column export layout is unchanged. [Controls and limits](docs/TEXT_POINT_IMPORT.md) · [Previous input behavior](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2b00eef5d31b1d667d3af32815afd5a1a61d120c). The model file chooser also keeps the width you set when switching language or appearance, even with all six supported extensions.

- **E57 laser scans:** import a multi-station file as separate, independently visible clouds. Original station poses, double-precision positions, RGB and raw intensities survive portable-project save/reopen. Toggle **Show Scan Intensity** without changing the source; missing intensity is not zero. No partial import on failure or cancellation. Paged point previews remain read-only; existing disk preview caches rebuild once. [Scope and controls](docs/E57_STATIONS.md).
  [Source of the pre-upgrade import baseline](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa7df18c79e27a752ef8f77f03fa4c9c49ce60c0).

- **Model export:** Gaussian GLB now carries splat shape, orientation, opacity and SH appearance instead of centre points. Standard 3DGS and true-disc 2DGS use distinct kernels. Both can be reopened in Workbench; external 2DGS readers need the documented [surfel extension](docs/GAUSSIAN_GLB.md). Unknown scale or unsupported appearance is not silently approximated. Mesh/point GLB and selected/visible PLY collection export are unchanged.
  [Gaussian GLB implementation (939060d)](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/939060d6e7ea221044bfa23b0d245688272c4086).

## 2026-12-01

- **Large text in the collection export dialog.** Scope and destination rows wrap instead of squeezing the output path at large display scales. The scope, path and action buttons stay available when the dialog is resized.

- **Export selected or visible models together.** File → Export Model (Ctrl+E) can write a new folder of independent full-source PLY files in common scene coordinates, with names, retained points, Gaussian attributes and referenced textures. Cancellation, missing assets or an unsafe conversion never leave a partially published collection. The existing single-model formats and project save are unchanged. [Original single-model observation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/09e1a430120556e771736c653b024cca29f552a7).

- **Windows package verification.** When temporary server errors (HTTP 502, 503 or 504) interrupt the start of a package download during release checks, verification retries the same ZIP up to three times. File identity, size and SHA-256 must still match before delivery. This changes build verification, not the desktop updater or the project format.
  The [original failure was reproduced on this source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa5fb08abe518f8dce3d7bdc4eb2c7278615a2f9); a passing replay alone does not approve a desktop update.

## 2026-11-30

- **Clearer camera positions in dense captures.** Blue image planes leave space between neighbouring camera positions. In **View → Camera Display**, set **Camera Size** or use **Shift + wheel** to resize the markers without zooming. Thumbnails and picking follow the same frames; originals, camera calibration and training data are unchanged.

- **Camera frames scale with the scene.** In perspective, nearer camera frames
  appear larger and distant ones smaller. In orthographic view, depth alone
  does not change frame size. Zoom now scales the blue frames, selected outline,
  photo thumbnails and their clickable area together; camera poses and training
  data are unchanged.

- **3DGS and 2DGS training on older PyTorch runtimes.** Training can now count
  photo-cache and optimizer storage on PyTorch 1.12.1 / Python 3.7 as well as newer
  runtimes. A successful camera alignment no longer leads to a startup failure
  just because `untyped_storage` is unavailable. Shared views still count once;
  no change to training parameters, memory budgets, or the user's environment.
  [Implementation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ccbcc4b6cdb36623584dd35818599b3d3a461b28).

- **Save a whole project as one file.** Save/Save As now creates a portable
  `.gsw` containing managed data, linked datasets, all models and their
  camera/texture assets. Move it and reopen it without the original folders.
  Old JSON-plus-folder projects still open and convert without being deleted.
  Incomplete writes do not replace the last save. [Format and limits](docs/PORTABLE_PROJECTS.md).
  [Implementation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98382c919b444b2087ec0ca06c5c595b0d18e4d2).
  For legacy JSON files already named `.gsw`, ordinary Save keeps the existing
  location for training recovery; use Save As to convert to a package.

## 2026-11-29

- **Keyboard access to the main menu.** From the active workbench window, press F10
  to open its first available menu. Use the arrow keys to navigate and Esc to return.
  Opening the menu does not run a command or change the model or training job.
  Modal dialogs and modified shortcuts retain their own key handling.
  [Implementation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/18002cedd3dd77d5ea52fbff75e99e328c57f9a4).

## 2026-11-26

- **Fix: photos on completed protected checkpoints.** Reopened 3DGS and 2DGS
  results kept as internal checkpoints can show the owning task's verified
  original and calibrated overlay even if export failed. No retraining is
  required; unmatched or competing task records are not substituted.

- **Added: camera labels and calibrated photo comparison.** Show names and
  leader lines on camera cards; in crowded views the selected label gets
  priority. Independently show a verified registered image from its calibrated
  pose in front of or behind the model, adjust opacity or lock the photo. Turn
  the overlay off to return to the previous view. These are display-only
  features shared by 3DGS and 2DGS, including owned training previews. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fc8074a8d0909daecb27ba4c9e5db310ab06fd42)
- **Photo compatibility:** comparison uses a raster verified against its
  pinhole calibration. The registered/undistorted image is distinct from
  **View Original**; mismatched or unverifiable images are not substituted.

## 2026-11-25

- **Fixed: striped list and table rows.** The media import list and task records
  use a uniform background for ordinary rows in both themes. Selection, hover,
  keyboard focus and task status are unchanged. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fecf2b5e697c42dccadc59d5fee0194efbd87349)

- **Fixed: View Original with Python 3.8.** The shared 3DGS/2DGS photo review
  can verify originals in existing training environments without upgrading
  Python or retraining. The source-path and original-image checks are unchanged.

- **Fixed: scrollbars against form controls.** Native forms, lists, tables and
  panels share a scaled 8 px gap at 100% between content and the vertical
  or horizontal scroll track. The thumb stays the same width and the gap does
  not replace a button or scroll action. Windows verification and local
  delivery are recorded separately. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5e56686832be65ae1f655985640c678e77473179)

## 2026-11-24

- **Fixed: Original photos in task previews.** View the corresponding original from the task's own dataset during 3DGS or 2DGS training, and on previews retained after pausing or cancelling. Missing or ambiguous original links remain unavailable; same-name processed training images are never substituted. No retraining or source-image changes are required.

- **Fixed: Project tree selection.** After the last model is unloaded, clicking a project row no longer selects the entire tree. Clicking blank space clears the selection; Ctrl+A selects only model rows. Model files are not changed. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/516af6cee79879f61b91b3f422453636bbdd2df2)

## 2026-11-23

- **Camera display and real photos.** The viewport displays compact oriented blue
  camera cards instead of a dense frustum-and-line overlay. Thumbnails, full
  frusta and record-order lines are independent. Select a card or an image to
  find its counterpart and view the verified photo in the app. Photo access is
  scoped to the bound dataset; missing, changed, and unbound photos leave a
  plain camera card. This changes display, not calibration, model transforms
  or training. Build, runtime verification, release and install evidence remain separate.

- **Managed Windows preview:** A separate starter ZIP provides a stable launcher and versioned updates. A verified update is applied on normal exit after automatic download is enabled. Classic Setup now checks for updates but is run manually from the official release page, avoiding unattended launch of a downloaded installer. The signed stable route is unchanged. [Update guide](docs/NATIVE_UPDATES.md#github-preview)

- **Fixed:** A delayed older COLMAP snapshot no longer replaces a newer sparse preview during standalone reconstruction or 3DGS and 2DGS preparation. Newer observations may still contain fewer points, and the validated final point cloud takes precedence. Reconstruction and training outputs are unchanged.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4d5d8196160bdd7c54b0efdd0f7678e25c8e306e)

## 2026-11-20

- **Grid Settings and Viewport Details:** Check marks, drop-down arrows and numeric step arrows
  use vector icons in the existing controls. Details now uses the interface font for the selected
  language; raw task logs remain monospaced. Keyboard controls, model coordinates and grid values
  are unchanged. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b444467292723a0fe45e7692502ede69cd4c1cc7). Remote verification and desktop delivery are recorded separately.

- **Windows preview updates:** Eligible Setup and unanchored managed installations can check this project's immutable GitHub Releases. With automatic download enabled, a verified newer preview is applied on normal exit; cancelling exit, a damaged package or a Windows policy refusal keeps the old version. Commercial Windows code signing is not required. The stable signed channel is unchanged. [Update guide](docs/NATIVE_UPDATES.md#github-preview)

- **Sparse reconstruction preview:** The scene toolbar row is present once a dataset is attached, so the first point snapshot does not push the viewport and inspector down. Unavailable editing actions stay disabled. Successive sparse snapshots keep the first valid cloud's grid datum without freezing measured point bounds, navigation or the world-zero option. This source change is not a release or installation.
  [Fix source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6de4af73b99a8132f31eb333bd8db5e54bd0478c) · [Regression probe source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fbecef12c4cf958a2660c1bf6cc9bd9ff8a918b6)

- **Added (implementation; remote acceptance pending):** Read-only reconstruction
  review in 3DGS/2DGS training and applicable mesh/depth/texture workflows. Original
  inputs, component registrations and verified training references are separate;
  filter unregistered images, inspect originals and compare available components.
  Verified poses navigate only in an isolated sparse preview with view restoration,
  never an unrelated main model. Missing/ambiguous/stale sources remain explicit.
  No generation starts, no source/project writes, no changed admission thresholds,
  presets, resume semantics or canonical-camera mesh restrictions. Three live
  languages and bounded asynchronous reads are included. Per-image errors and
  unsupported distorted-camera navigation remain unavailable. See
  [scope and acceptance](docs/RECONSTRUCTION_QUALITY.md#read-only-image-review-2026-11-20).
  No public release or local installation is performed by this change.
  Follow-up guards propagate cancellation even before files exist, keep ambiguous
  case-fold identities unknown, recheck preview-root links and serialize on-demand
  image decoding. Exact-source remote retesting is required.
  Review-camera shortcuts cannot substitute the first camera for an inspected
  row; asynchronous navigation preserves the view at click time. Window coverage
  also checks actual original-image pixels, 150% narrow layouts and stale contexts.
  The isolated preview labels its displayed sparse subset and camera count as read-only.
  Corrected the real-window filter failure: filter/component controls now retain
  explicit string identities instead of relying on an ambiguous Qt overload.
  Closing or hiding the review also suppresses deferred initial reads and polling;
  owned verification fixtures use explicit build-local temporary roots.
  The camera regression uses COLMAP's world-to-camera convention and records
  numeric center/forward/up evidence; its 0.0001 tolerance is unchanged.
  Locked inputs mark SfM admission as not applicable. Legacy evaluation/custom
  image policies without a verified training manifest retain unknown membership.
  [Filter correction source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/68bc3b7a263e6f260f454eb0c1d2a5dc8e7bf0dc).
  [Row-navigation guard](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ae81c54508b7d17f1ae86831c72428805b95df65).
  [Implementation source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/87116348a54d719f2556cbddbd1913aa759313b6).
  [Read-only guard and selected mesh-source fix](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ca6dd21c200c8395bc81b1065845b3ad39f00ebf).

## 2026-11-18

- **Distribution:** The [November 18 native preview](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview.20261118)
  brings live training observations and the optional LichtFeld projection to
  the Windows Setup download. The [November 17 preview](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview)
  remains available. Both are manual downloads, not an automatic-update channel.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/390847cdc1238db7a1025eb417672e9c4dac95bf)

- **Fixed:** The Windows native package includes the worker module needed by
  live 3DGS and 2DGS training previews. An isolated package import check now
  runs before the native build, and the final installer checks still run.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9c6b00ce898c97761359c48e52a1cb436cfddfb3)

- **Fixed:** On Windows, reconnecting to a live batch and requesting pause or
  cancellation now briefly retry a sharing conflict while reading the batch
  lease. The new read still checks the worker and session identities; an
  inaccessible or closed lease cannot send a command. Existing time limits
  remain unchanged. Full CI and delivery are tracked separately.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3e230eff66db5d535d1a95da5128e82767f2afde)

- **Distribution:** The [0.3.9 Windows x64 native preview](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview)
  is available as a manual Setup download with SHA-256. It is the verified
  November 17 build, not the newer training preview changes below. The Setup
  is unsigned; no public automatic-update channel was enabled.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/726f32a42ea807e2df32255ce235706e23f4e139)

- **Training preview:** Bind live 3DGS and 2DGS observations to their runs,
  input data and training frames. The native viewport verifies file digests and
  keeps the latest snapshot when unpausing; the 2DGS model retains two scales.
  Local GPU fixtures exercised free navigation, live model updates, real
  growth/removal and exact full-state restore. This is not the full LS renderer
  or a CUDA/OpenGL sharing or release acceptance claim.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/645872411c0ec7369f9c6c0990665c7fc7730208)

- **Experimental:** [LichtFeld training-preview projection](docs/LICHTFELD_VISUALIZATION.md)
  adds an opt-in 3DGS viewport path with the ported covariance projection and
  screen extent limit. The choice resets on exit; training, original models,
  exports, 2DGS and Full Mip-Splatting keep their existing paths. This source
  change does not deliver the full LS renderer or a verified GPU release.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c0560be52a28187867c9cbbb1602c150ff6e70da)

## 2026-11-17

- **Changed:** The [native updater](docs/NATIVE_UPDATES.md) checks silently about
  10 seconds after startup, then every four hours. When automatic download is
  enabled, verified updates install on an accepted normal exit, not while the
  current build is in use. No forced restart or change to training exit guards.
  The fixed launcher and signature checks are unchanged. This change does not
  enable the public update feed. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/726f32a42ea807e2df32255ce235706e23f4e139)

## 2026-11-16

- **Implemented:** [Fresh managed installation](docs/native_auto_update/FIRST_INSTALL.md)
  verifies a pinned bootstrap kit and uses the existing signed updater before
  creating the new installation. It refuses existing destinations and does not
  migrate older installations. This change does not publish a public installer
  or enable a production update feed. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/499e9ae963eb586612ca70af247d81e1e560681e)

- **First-install download:** Reuse the verified metadata HTTPS client so a
  fresh install does not depend on Schannel's implicit outbound credentials.
  Keep signed archive verification and the existing-install update path.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d52c290eb3536ace94ebeb1ef5b944b9707a048)

## 2026-11-13

- **Fixed:** With **View → Show Frame Rate** on, loaded point-cloud, mesh,
  3DGS and 2DGS views keep rendering and show measured FPS after input stops.
  Turning it off restores on-demand rendering. The live refresh does not run
  while the view is hidden, minimized or paused; training refresh limits are
  retained. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3f146c26bcbf7864bc02e0605789ee3d849d5239). Implemented; remote and package verification
  are tracked separately.

Status: **Implemented**; remote verification is recorded separately. No public
Release or local installation is part of this change.

- **Improved:** the native viewport directly uses SIBR Core's 60-interval
  counter and shows live FPS and the mean presented-frame interval, for example
  `125.00 FPS (8.00 ms)`. Narrow views prioritize FPS; details retain the interval.
  Point, mesh, 3DGS and 2DGS previews share the same measurement. The interval
  is not GPU execution time, monitor refresh rate, or training speed.
- **Added:** **View → Show Frame Rate** is enabled by default, remembers the
  setting and changes only the display. Idle, waiting and preview-pause states
  remain truthful without starting a continuous render loop.
- **Compatibility:** no renderer, training, project format or updater changes.
  The pinned Apache-2.0 SIBR source and notices accompany corresponding source
  and binaries. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/050672c6884ccf74502bb9266546be2b501fa9cf).

- **Fixed:** at 150% UI scale, the viewport no longer reserves space for
  navigation controls outside the status row. A narrow viewport keeps the whole
  FPS value or shows only the details button when it cannot fit; the mean frame
  interval remains available in details. The Windows build probe also inherits
  the SIBR header dependency. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/92ac8101cf178ba913c9bfe92f40f0fe447b1121).

## 2026-10-30

Status: **Implemented**; this section is a source record, not a release or installation receipt.

- **Changed:** restored dated English, Simplified Chinese and Japanese update
  records and their homepage entry points; made ongoing changelog maintenance a
  shared project rule, including Codex project forks. Documentation checks now
  guard localized history, dates, source references and homepage entry points.
- **Fixed:** taskbar relaunch metadata takes its display branding from the running
  application resource while keeping the stable launcher as the launch target.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e1ec20a69f7a44523bc747fbbb71000984864684).
- **Improved:** automatic appearance and idle pause/unavailable resume menu items
  expose their explanations through accessibility, rather than leaving disabled
  actions unexplained.
  [Appearance](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa09ab26ba637387f3b1049dc11492916cce2b11) · [Pause/resume](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d87343fa215389815c6cf037aef85153a5bf6b91).

## 2026-10-29

Status: **Implemented**; verification and delivery remain bound to their separately recorded source versions.

- **Changed:** the display product name is now **Gaussian Splatting Workbench**.
  Existing executable names, settings keys and application identity remain
  compatible. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b0aacf85bb5e87b82b6bfcde0ce0a6ba5728b93b).
- **Improved:** initialization and batch forms handle bounded windows more
  consistently; field accessibility and job-state presentation were clarified.
  [Form layout](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c170af833aa8b35bed560da0a403d1160b4657c0) · [Accessible fields and jobs](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c3e667a249e0de1b4384aa3d97d29172e08a474b).
- **Added:** an independent recovery entry and explicitly reverified recovery
  choices; downloading checks available capacity before starting. These updater
  components do not enable a public signed update channel or prove the complete
  first-install/update workflow. [Recovery](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3ed5a4857ded622e9c188847494bc4d2c59ed650) · [Capacity checks](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9db10d37bb0e9d2ce60d38d91c573dab530a6d2e).
- **Documentation:** added a real 3DGS/2DGS training-stage and native-operation
  video. Saved-stage replay and synthetic inputs are identified; the demonstration
  is not a reconstruction-quality, accuracy or performance benchmark.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7222c1203ebdc791d89d02768baf81cf27275915).

## 2026-10-28

Status: **Implemented**; isolated component checks are not whole-product or public-channel acceptance.

- **Improved:** initialization controls scroll within a bounded window while
  keeping the action row accessible.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa1c39fe2fcf5cacd3bb39e266a2b0bc10dc9b7b).
- **Added:** a silent-by-default **Help → Software Updates** interface with live
  three-language text. Online use still requires a compatible trusted bootstrap
  and configured signed source; it does not announce a deployed public service.
  [Interface](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/55064f8c5c5b26d99f6feab1d063423e20af1e7e) · [Application integration](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ce3e4e044647dfd59a9508674f77c2ed5db74320).
- **Security:** strengthened complete archive/source verification, long Unicode
  update paths, offline startup checks and explicit rollback verification. These
  safeguards do not constitute production signing or update-feed approval.
  [Paths and rollback](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa1c39fe2fcf5cacd3bb39e266a2b0bc10dc9b7b) · [Offline startup and source proof](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ce3e4e044647dfd59a9508674f77c2ed5db74320).

## 2026-10-27

Status: **Implemented**; a source commit alone does not show that an existing desktop was updated.

- **Added:** project-persistent automatic/fixed grid spacing, grid/axis visibility,
  display units and read-only viewport details. Idle/waiting states replace stale
  FPS claims; display settings do not change model scale or reconstruction accuracy.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d9e1d361fa5daee23617852bcacf11cd64156d50).
- **Fixed:** hiding the last visible model retains the canvas layout and reference
  plane instead of resizing the viewport or resetting its basis.
  [Canvas layout](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6ea81a50c0f8641c03056d9f5fa0922096ec8d70) · [Reference bounds](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/17cef1e1222b07c7e4109de59deab5a3e4294d7d).
- **Added:** a stable native launcher and verified atomic version-slot publication,
  with subsequent fixes to preserve shortcut options and atomic pointer replacement.
  Running and rollback versions remain separate from the newly prepared slot.
  [Launcher and publication](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8653293e4ce7209ce9396cc597a89e199ead4da4) · [Shortcut preservation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/32f8e8d904ea462d5ace2717211170fb54466045) · [Atomic replacement](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/87a797bd2fe5072df1a72e5587414841f62ee494).
- **Fixed:** transient Windows file-sharing conflicts during atomic worker-state
  publication receive bounded retries rather than immediate failure.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b87448ece4bb5664b713881a00ebd553bebb085e).

## 2026-10-26

Status: **Implemented**; background rendering checks do not replace the recorded foreground-bug recheck.

- **Fixed:** static Gaussian object picking uses a read-only path; mixed-model
  selection and overlays isolate and restore OpenGL state/readback so selection
  does not intentionally change model data or peer rendering.
  [Gaussian picking](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c8901e2ff70845d23f97a724da34afe8d6552bb6) · [Mixed-model state isolation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14be3f9aba02d166a5f25db817f67887c5c6cb0f).
- **Fixed:** translation generation has one shared resource owner, avoiding
  parallel consumers reading unfinished catalogs during language switching.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d8df7867e475e4f271eb9c1a505895c6c47b8d90).

## 2026-10-25

Status: **Implemented**; no universal speedup or memory-limit guarantee is inferred.

- **Improved:** hidden models retain their coordinate identity while viewport
  rendering and resource scheduling become demand-driven; hidden sources defer
  unnecessary GPU admission. [Scheduling](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/253b35fec2ebea58822066ce2b280129745f8207) · [Hidden-source resources](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/68186326266ef9cd6abc7a3a0294e4599cc630e9).
- **Fixed:** disk-paged source export keeps the original source available; package
  startup checks isolate residue from earlier runs instead of accepting stale files.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bd521628558d62612c8d077df0bd6a655fd70f03).

## 2026-10-24

Status: **Implemented**; these viewing controls do not register or merge separate reconstructions.

- **Added:** per-model eye controls in the project tree, with visibility persisted
  in the project. Name selection and visibility updates remain separate operations.
  [Visibility controls](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b7c91307813c46b9258d48e2fdb3c9c365cee3a0) · [Selection preservation](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3552eb20374f321cf19a60dbb352681d05761597).
- **Changed:** Blender-derived axis navigation enters the selected orthographic
  view and restores perspective when freely orbiting from an axis view; panning
  and zooming preserve projection, and the central projection toggle is removed.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4627ae3db353f027dbb01e695d0563f3e8ac6ea5).

## 2026-10-23

Status: **Implemented**; experimental method execution is not final visual-quality or independent geometry acceptance.

- **Added:** full-source 3DGS/2DGS PLY transform baking with attribute fidelity.
  Unsupported nonuniform transforms with directional spherical harmonics are
  rejected instead of silently approximated; two-scale 2DGS gains no invented
  thickness. [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0a7116bba76ee83ad53b0567df91e60e5f079dba).
- **Added:** opt-in experimental quality plans and Mip-aware delivery. Shared
  workflow identity and mask/depth supervision cover 3DGS/2DGS, but volumetric methods are
  not presented as interchangeable surfel algorithms; MCMC remains unavailable
  in the desktop selector pending its own acceptance.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bc09c7dbe3b103c7b54617b123bd5a89ee1d4120).
- **Fixed:** equivalent Windows result paths and persistent metadata sharing no
  longer cause the documented result-publication/pause failures.
  [Source](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0bbea50994a0dea6431672977887d6fc5b9bc470).

</div>
