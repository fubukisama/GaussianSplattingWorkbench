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

## 2027-01-01

- Compared with [31a1486](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/31a14864eefe130e3f84bd84b595571384d4eec6), restoring an external backup now verifies the files and repairs links in a private staging area before making the project available. Occupied destinations and conflicting file mappings are refused. An existing empty destination folder stays in place. Restoring a history snapshot also respects names taken while saving.
- Press Ctrl+F in Reconstruction Review to focus the photo search; Esc clears a nonempty query first. In Task Details, Ctrl+F searches the retained log. Enter or F3 advances, Shift reverses direction and Esc closes Find. Neither search edits the original files. Verification, release and installation are tracked separately.

- Compared with [ece4b96](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ece4b96b6ae0e3ee38acb75130b2daa45a23c24d), batch PLY and GLB exports identify the affected model and stop before publishing if a camera scale record appears, disappears or changes. This applies to both 3DGS and 2DGS.
- The training monitor shows “-” for missing registered-camera, input-image and valid sparse-point counts. Reported zeros remain 0, including when reopening a job. Training parameters and thresholds are unchanged. Verification, release and installation are tracked separately.

- Compared with [402ae1a](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/402ae1ae29097b78622b964b01db04931e9c30b1), the image measurement, manifest preparation and quality comparison commands publish new JSON files only after writing and syncing them. Failed writes no longer block retries with the same name. A competing file is preserved. POSIX output requires hard-link support. Scoring and thresholds are unchanged. Verification, release and installation are tracked separately.

## 2026-12-31

- Compared with [287062c](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/287062c2b3cec5b205dfaaea9b1e1882954032f2), an external backup now stops without replacing an existing shared file if it cannot be read or its checksum differs. The workbench also refuses to write through redirected folders inside the backup store. Normal deduplication and restore are unchanged.
- Before publishing a batch PLY or GLB export, the workbench compares source file identities when available. If it detects a replacement, even with the same size and modification time, it names the model and stops the entire export. This covers both 3DGS and 2DGS. Verification, release and installation are tracked separately.

- Compared with [e056c0e](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e056c0e6bbd87a38248518b0f2823bacf8b45cf9), recovery, snapshot and external backup lists reserve space for full timestamps. Snapshots include milliseconds, making same-day records easier to distinguish.
- Quality Comparison and Image Quality Measurement size columns for translated labels, fonts and numeric content. Narrow tables scroll horizontally. Width adjustments survive language and scale changes while the dialog is open. File pairing, measurements, tolerances and verdicts are unchanged. Verification, release and installation are tracked separately.

- Compared with [afe370e](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/afe370ef7e2f2a941ca84b2640123e8a95d62196), Save and Save As verify the original LAS/LAZ survey and its working cloud together. A mismatch stops the save and leaves the destination intact. Restore the matching copies before trying again.
- In the 3DGS and 2DGS training dialog, the method and quality selectors reserve space for their full names. Apply Quality Preset wraps below it when needed. Selecting a preset still leaves manual settings unchanged until you apply it.
- Training diagnostics preserve the renderer mismatch when a resume is blocked, including after reopening the job. Cancelling or pausing at a checkpoint no longer appears as a GPU memory failure. Structured errors include the trainer exit code; raw logs remain available. Acceptance, release and installation are tracked separately.

- Compared with [56fe579](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/56fe5793ddde5b5a6429e19e1a40cd8ce3ff91da), registered camera photos over 3DGS and 2DGS can reuse shared grid vertices. If the dedicated buffers are unavailable, rendering falls back to the original path. Grid density, depth matching and projection modes are unchanged. Actual speed depends on the driver. Verification, release and installation are tracked separately.

- Compared with [68e75dc](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/68e75dc275fc4a781cc832ace2639855ec35ac26), the 3DGS and 2DGS monitors distinguish an unavailable growth peak estimate (`-`) from a measured zero. The offline checker flags growth recorded as admitted below the effective device-free memory minimum, even with cache credit. Training policy is unchanged.
- Batch, PTX and E57 preflight commands use UTF-8 for redirected summaries, help and argument errors to avoid garbled text and interruptions on legacy code pages. Terminal encoding and JSON fields are unchanged. Acceptance, release and installation are tracked separately.

- Compared with [dc29cff](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/dc29cff5a723dd0c61e1175e9b0a08f33502203f), quality manifests can be prepared on another Windows volume using absolute image paths. Both 3DGS and 2DGS reject downsampling requests that conflict with keeping original resolution. Project history refuses redirected directories and rechecks snapshot identity before pruning. Resume source-locked training with its matching original version. Validation, release and installation are separate.

## 2026-12-30

- Windows model scaling now releases the staged PLY on cancellation or invalid geometry so the original error survives. The offline projection diagnostic checks the integrated initialization and prepared-camera sources. Existing plan and checkpoint identities are unchanged. Windows acceptance and installation are separate.
  [RC190](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b2d719f2ed52e855105356610bae43f9232d100c) · [First candidate](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2194be01003b50e2d72627e07727c22cd9f89c8d)

## 2026-12-29

- **Cloud integration.** Camera preparation checks the requested resolution before either 3DGS or 2DGS starts. Initialization reuses projected-point buffers. Overlapping control labels keep distinct residuals. Geometry evaluation avoids extra copies without an ROI. The edit history scrolls in smaller windows and the undistortion dialog follows language changes. Offline scan, measurement and snapshot tools are included. Existing locked batches need their original matching sources; PLY is not full resume. Test and delivery status must be checked separately.
  [RC190](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b2d719f2ed52e855105356610bae43f9232d100c) · [307 branch records](docs/validation/rc190-integration/README.md)

- **Windows first installation.** If a file is briefly in use, the installer
  retries only the final folder rename, checking the staged files and
  destination again. It will not overwrite an existing folder or repeat the
  signed download. A persistent failure is still reported. Existing installations
  and the preview update channel are unchanged.
  [Fix commit](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bd0a087124780e9410d67ae119b40a9c1eb778b1) ·
  [Previous installer](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8ef45bb5b224fb339f3739cac0c34e308ebe1166/native/src/NativeFirstInstall.cpp)

- **[RC187 offline PSNR pooling](docs/validation/rc187-psnr-metric-handoff-2026-12-29.md)** An optional read-only command weights per-view MSE by valid channel counts before converting to dB. Select one method and scope from a complete RC100 group. Results stay on hold and training defaults are unchanged. Tested on synthetic Linux CPU data. Unreleased and not installed.

- **[RC183 ASCII PLY read errors](docs/validation/rc183-ply-read-diagnostics-2026-12-29.md)** Read errors now identify the one-based record within each element and the property when known. Paged reads show the expected vertex and property. Counts do not refer to file lines. Import checks and parsing rules are unchanged. Tested on synthetic Linux CPU data. Unreleased and not installed.
- **[RC182 ASCII PLY readback](docs/validation/rc182-ascii-ply-readback-validation-2026-12-29.md)** An optional read-only command locates the first plyfile record error by line, vertex and property when available. Limited to small vertex-only ASCII files. Reopen the copy in Workbench to confirm. Import and export defaults are unchanged. Tested on synthetic Linux CPU fixtures. Unreleased and not installed.
- **[RC179 paged point-cloud cache](docs/validation/rc179-paged-cache-throughput-2026-12-29.md)** Building a cache now writes fully buffered leaves directly to the new payload. Leaves that already spilled to disk keep their original path. Paired synthetic Linux CPU tests verified faster builds with identical page bytes. No change to paging limits or cache hits. No release or installation.
- **[RC177 binary PLY export after point deletion](docs/validation/rc177-binary-row-filter-throughput-2026-12-29.md)** Crop Save As and source-coordinate PLY export can now copy fixed-width vertices in blocks, preserving source order, attribute bytes and existing refusals. Tested with synthetic inputs on Linux CPU. No release or installation.
- **[RC176 source crop diagnostics](docs/validation/rc176-source-crop-diagnostics-2026-12-29.md)** A non-finite XYZ coordinate now identifies the first affected source point (counting from 1). Back up the original and filter a separate copy before retrying. Mask size and PLY read errors are reported separately. Linux CPU CLI verified. No release or installation.
- **[RC170 portable project handoff](docs/validation/rc170-cumulative-save-integrity-2026-12-29.md)** Combined recorded camera checks, sparse previews and protection for saved point deletions. Keep your last working package and reopen a new copy after restoring matching originals. Existing damage cannot be repaired by this change. Linux CPU source candidate only.
- **[RC169 recorded models and sparse previews](docs/validation/rc169-cumulative-recorded-preview-2026-12-29.md)** Combines RC166 companion checks with RC167 sparse preview recovery. Keep each export together and restore missing companions before retrying. Linux CPU candidate. No release or installation.
- **[RC168 · Portable save integrity](docs/validation/rc168-portable-asset-packing-2026-12-29.md)** Save and Save As now recheck the bytes packed for each model with saved point deletions and its deletion record. A mismatch after preflight stops publication even when size and modification time are unchanged. Separate paths still have separate payloads. Additional checks can increase save time. Linux CPU source candidate only.
- **[RC167 source handoff](docs/validation/rc167-preview-roi-2026-12-29.md)** Combines RC165 sparse preview handling with RC164 optional ROI checks. Sampling and evaluation settings are unchanged. Linux CPU checks covered saved edits and same-version replay. Installation and release remain pending.
- **[RC166 recorded PLY attachments](docs/validation/rc166-recorded-roundtrip-2026-12-29.md)** A PLY marked with the training frame now requires its own camera-scale record for camera lookup and portable saving. Missing records no longer allow ordinary scene baking for training, source or canonical frames. Restore the matching files and retry. Unmarked legacy layers retain their existing behavior. Linux CPU source candidate only.
- **[RC164 geometry workflow](docs/validation/rc164-cumulative-roi-2026-12-29.md)** Collects RC160’s CPU evidence and RC163’s optional ROI audits in one source tree. Synthetic CLI comparisons retained their results, including refusals. Desktop builds and installation were outside this check.
- **[Optional mesh ROI box pruning](docs/validation/rc163-mesh-support-2026-12-29.md)** The read-only mesh audit accepts `--certify-boxes`. It can check up to 524,288 pairs with at most 16,384 exact projections, preserving the full floating-point checks. Separated synthetic triangles benefited, fully overlapping faces were slower. The exhaustive default and scores stay unchanged. Linux CPU tests only.
- **[RC162 · PLY preview](docs/validation/rc162-resident-preview-2026-12-29.md)** If all scheduled points have unusable positions, resident point clouds, 2DGS and 3DGS can now show the first usable source row in each nonempty sample interval. A single usable scheduled point keeps the original sample unchanged. The data file and point limit stay unchanged. Linux CPU candidate only.
- **[Finite-triangle ROI support](docs/validation/rc161-mesh-roi-support-2026-12-29.md)** An optional read-only command checks where the nearest point lies on a full mesh after replaying a pinned archive. Ties and near-boundary hits remain separate. At most 16,384 query–triangle pairs across both directions. No change to scores or to the point-cloud command’s refusal of meshes. Linux CPU synthetic checks only.
- **[C2C nearest points across ROI boundaries](docs/validation/rc159-roi-support-2026-12-29.md)** An optional read-only Python command checks a pinned report and two explicit point clouds against the distance archive, then counts inside, exterior-only, ambiguous and unknown support in each direction. Existing scores and reports remain unchanged. Linux CPU synthetic checks only.
- **[RC158 Linux handoff](docs/validation/rc158-las-independent-and-paired-geometry-2026-12-29.md)** The original LAS/LAZ exchange test now passes with the independent decoder. Use the optional paired geometry command for archived direct PLY reports. Linux CPU only, no install or release.
- **[RC156 Linux source candidate](docs/validation/rc156-cumulative-clean-linux-2026-12-29.md)** A clean build linked the application. Eleven of twelve focused CTest entries passed. The independent LAS check still needs laspy and lazrs. Windows, graphics and installation remain unverified.
- **[Paired geometry recomputation](docs/validation/rc155-geometry-pair-2026-12-29.md)** A new opt-in Python command checks two archived report declarations and explicit PLY inputs before recomputing under one pinned evaluator. It publishes a new pair only when protocols and denominators hold and the existing comparison check passes. Linux CPU synthetic validation only.
- **[RC153 mesh coverage at large origins](docs/validation/rc153-geometry-offset-2026-12-29.md)** Sampling now preserves each coordinate shared exactly by all three vertices of a face. This corrects some boundary counts without changing the distance threshold. Keep prior reports and rerun both sides with the same evaluator. Synthetic Linux CPU checks only.
- **[RC150 display spacing](docs/SCENE_COORDINATES.md#float32-display-spacing)** An optional read-only command estimates local float32 buffer spacing per axis from a coordinate report JSON. Check close points against the source records. Desktop defaults and reports are unchanged. Tested on Linux CPU only. No release or installation.

- **[RC149 layer placement and optional tools](docs/OPT_IN_TOOLS.md)** Newly cropped project layers use RC146 placement. Existing layers retain their saved transforms. Rebuild the optional Linux E57 and PTX tools against this source. The tested receipts and public crop files match RC147. Cropping in those tools remains off by default.
- **[RC147 optional commands](docs/OPT_IN_TOOLS.md)** Choose E57/PTX provenance or run the geometry and mask checks independently. Cropping and fast diagnostics remain opt-in. A mask match still requires review. Linux CPU tests only. No desktop changes, installation or release.
- **[Keep cropped layers aligned](docs/validation/rc146-layer-transform-2026-12-29.zh-CN.md)** Corrected a shift when cropping a rotated or scaled cloud into new layers with different pivot points. Source coordinates, existing projects and crop-to-folder behavior are unchanged.

- **[Read the two diagnostics together](docs/validation/rc144-training-diagnostics-2026-12-29.md)** Match the exit code to its command. A matching mask record still requires review, including when geometry fails or remains unknown.
- **[Review training masks against an independent record](docs/validation/rc142-mask-binding-preflight-2026-12-29.zh-CN.md)** A read-only command checks the original image grid, per-view image and mask hashes, and label meanings. A match still requires manual review of alignment and invalid regions. The command never applies masks or starts training.
- **[Optional faster initialization check](docs/validation/rc139-inspection-only-optimization-2026-12-29.zh-CN.md)** Use `--fast-diagnostic` with the read-only 3DGS/2DGS command for larger point sets. It projects every center and checks every camera against the original implementation. Small or mostly rejected cases may take longer. Training readiness remains unverified. Defaults, saved batches and checkpoint checks stay unchanged. Tested on synthetic Linux CPU data only. No release or installation.

- **[E57 relative output paths](docs/validation/rc145-e57-relative-output-2026-12-29.json)** The optional Linux `crop-create` command now accepts a relative `--bundle`, including spaces and Unicode. Use a new directory under an existing parent. The previous [RC143](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a92c08131c30b0bcc775134ff57c66761557208d) build needs an absolute path. Cropping stays off by default. Linux CPU checks passed. No installation or release.

- **[E57 and PTX provenance tools](docs/STRUCTURED_SCAN_TOOLS.md)** Both standalone tools are available together. Cropping stays off by default. Use an absolute output directory, especially for E57. Linux CPU checks only. No desktop changes, installation or release.

- **[PTX crop verification](scripts/ptx_provenance/CROP.md)** An optional Linux command creates and replays new crops against the full station, saved deletion policy and original cell numbers. Existing output stays unchanged. No historical backfill, installer or release.
- **[Cyclone PTX station receipts](scripts/ptx_provenance/README.md)** The optional standalone tool checks an original PTX and its complete native PLY, including source slots with no returns. It needs both trusted hashes and the original PTX path. Default import and project files stay unchanged. Linux CPU tests only. No installer or release.
- **[Saving large initialization reports](docs/validation/rc135-training-ui-acceptance-2026-12-29.zh-CN.md)** If indentation alone would exceed 16 MiB, Save As also tries compact JSON when optional per-image hints are absent. The full accepted report, size cap and protection against overwriting files are preserved. Tested on Linux with synthetic data and Qt offscreen. Windows and installation remain unverified.
- **[Initialization coverage by image](docs/validation/rc133-initialization-ui-report-2026-12-29.zh-CN.md)** The inspector shows training images by dataset-relative path and explains the point center projection for each view in 3DGS and 2DGS. An explicitly saved inspection report can now include those names. The checks, defaults and version archives are unchanged. Tested with synthetic Linux CPU and Qt offscreen inputs. Windows and training remain unverified.
- **[Read-only initialization check](docs/validation/rc132-init-diagnostics-2026-12-29.zh-CN.md)** The optional command lists every rejected training image with depth, near-plane and framing counts. It distinguishes a geometry check from training readiness and does not infer measured RGB or mask use. Existing jobs and thresholds are unchanged. Tested with synthetic Linux CPU inputs. Windows remains unverified. No installation or release.

- **[Provenance for new E57 crops](scripts/e57_provenance/CROP.md)** Optional Linux standalone build, off by default. Bind a new crop to a verified station receipt, explicit saved deletions or none, and individual tiles. Legacy crops cannot be certified. Desktop output is unchanged. [CPU checks](docs/validation/rc138-crop-structure-2026-12-29.zh-CN.md) only. No release or installation.

- **[Optional E57 record mapping](scripts/e57_provenance/README.md)** Export or verify a separate JSONL for a pinned E57 and its unchanged full station PLY. Keep the original to trace rows, columns and returns. No mapping of crops, extensions or past edits. Desktop defaults and formats are unchanged. [Linux CPU checks](docs/validation/rc136-structured-provenance-2026-12-29.zh-CN.md) only. No release or installation.

[RC130 combined source and Windows A/B checklist](docs/validation/rc130-cumulative-2026-12-29.zh-CN.md)

- **[Crop and Tile Source Point Cloud](docs/validation/rc120-ply-crop-axes-2026-12-29.zh-CN.md)** Scalar PLY coordinates now accept either case. A file with both `X` and `x`, for example, stops before output. The existing Gaussian field checks also ignore case. Retained rows keep their original attributes and spelling. Verified on synthetic Linux CPU inputs. Windows checks, installation and release remain pending.
- **[PLY scene export](docs/validation/rc122-survey-scale-2026-12-29.zh-CN.md)** A plain point cloud with one isolated `scale_0` survey column can now be saved with its scene transform. The column keeps its original values. Existing Gaussian and partial-field checks remain in place. Tested on synthetic Linux CPU data. Windows verification, release and installation remain pending.

[Combined workspace verification](docs/validation/rc127-workspace-integration-2026-12-29.zh-CN.md) on Linux Qt offscreen covered rejected unload, failed restore, retry and Save As in the same session. Windows and nonempty undo history still need verification.

- **[Restore a project version safely](docs/validation/rc125-workspace-transaction-2026-12-29.zh-CN.md)** If a single-file project's working manifest cannot be written, Version History keeps the current edits and history intact. Save a separate copy of any edits you want to keep before a successful restore. Verified with Linux Qt offscreen dialogs and project package tests. Windows remains untested. No release or installation.

- **[Unloading selected models](docs/validation/rc123-project-workflow-2026-12-29.zh-CN.md)** If a retained layer’s saved point deletions cannot be verified, the workbench now reports the error and preserves the document’s modified state. The false success log is gone. Verified with synthetic projects on Linux Qt offscreen. Windows remains untested. No release or installation.

## 2026-12-28

- **[Isolated Python import check](docs/validation/rc112-isolated-python-preflight-2026-12-28.zh-CN.md)** Run this optional read-only tool with a trusted QA interpreter to check NumPy, Pillow and plyfile without the outer Python search path or user site. Additional QA packages are reported separately. Linux CPU checks only. No change to the desktop runtime, installation or release.
- **[Windows handoff preflight](docs/validation/rc108-windows-handoff-2026-12-28.zh-CN.md)** Optional read-only source and file checks for each PC. Missing evidence and local changes put the handoff on hold. No build, deployment or training is started. Tested on synthetic Linux repositories only. No Windows acceptance, installation or release.
- **[Fixed-camera test views](docs/validation/rc103-test-split-evidence-2026-12-28.zh-CN.md)** The project and training summaries now distinguish split membership from matching file hashes. Different files may contain the same pixels. Pose estimation and viewpoint separation remain unverified. Existing reports and training plans are unchanged.
- **[Per-metric mask diagnostics](docs/validation/rc100-masked-metric-availability-2026-12-28.zh-CN.md)** The optional read-only command keeps pixel MSE and PSNR available on small valid regions and reports SSIM as unknown without a complete 11×11 window. Check the planned and common counts for each metric. Existing plans, reports and training are unchanged. Synthetic Linux CPU checks only. No release or installation.
- **[Fixed-view mask diagnostics](docs/validation/rc97-masked-evidence-scoring-2026-12-28.zh-CN.md)** Pin a full RC95 validation or test split and explicitly list predictions for two or more methods. The optional read-only command shows whole-image and masked metrics with missing views retained. Training independence and fair scoring remain on hold. Existing reports and training defaults are unchanged. Synthetic Linux CPU checks only. No release or installation.
- **[External COLMAP validity masks](docs/validation/rc95-camera-validity-mask-preflight-2026-12-28.zh-CN.md)** The optional read-only command checks explicit photo, split and 0/255 mask mappings. Keep the original bundle and receipt. Exit 3 means hold training and scoring. Existing imports, plans and checkpoints are unchanged. Synthetic Linux CPU checks only. No release or installation.
- [RC92](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/42d2ec120196972f28d4f768fa3c261dab683ee6) · **[Rebuild the PLY point cache](docs/PLY_CACHE_REFRESH.md)** Use `--rebuild-point-cache` after replacing a standalone point source in place with the same size and timestamp. The opt-in command checks the contents again before publishing. Normal opens keep the fast metadata check. Cache paths now distinguish case on Windows too, so aliases may build separate caches. Linux CPU checks only. Windows and the full app remain unverified. No release or installation.
- [RC90](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/811462f643fe6b6d16c1eef37728f2f5a65f54c3) · **[Paged PLY cache](docs/validation/rc90-native-ply-loader-2026-12-28.zh-CN.md)** On non-Windows systems, the point cloud cache now distinguishes source paths that differ only in letter case. This prevents loading the wrong points when both files have the same size and modification time. An older index may need rebuilding. Windows behavior is unchanged. Tested with synthetic files on Linux CPU only. No release or installation.
- **[E57 project checks](docs/validation/rc87-e57-project-roundtrip-2026-12-28.zh-CN.md)** Opening and saving a project now checks each recorded scan against its working PLY, including hidden stations. If a file is missing or its station record disagrees, restore the original working copy and retry. Matching older projects still open without the original E57. Tested with synthetic Linux files. No release or installation.
- **[Saved text layer](docs/TEXT_POINT_IMPORT.md)** Ctrl+E can show a copyable reference for the current saved XYZ/CSV layer. The separate attribute script now accepts `--saved-layer` and rejects a different saved revision. The source bundle includes the script in its build rules. Ordinary exports and snapshot requirements are unchanged. [Linux CPU checks](docs/validation/rc81-saved-layer-2026-12-28.zh-CN.md), desktop acceptance pending. No release or installation.
- **[XYZ and CSV point cloud import](docs/validation/rc80-scan-import-performance-2026-12-28.zh-CN.md)** The native reader now reuses a bounded line buffer and reads unquoted cells without making a separate string per field. Synthetic Linux CPU imports took less time with identical working PLY files. Column defaults, validity flags, line limits and both source checks are unchanged. Desktop and Windows timings remain unverified. No release or installation.
- **[Snapshot attribute CSV](docs/TEXT_POINT_IMPORT.md)** The optional CLI can export a historical text layer from an explicitly selected native snapshot and matching working PLY. Supply the exact deletion record when present. A bare linked manifest cannot verify the PLY. Retain originals and use Save Project As for a verified current copy. Desktop and portable exports are unchanged. [Linux CPU synthetic checks](docs/validation/rc79-linked-attribute-export-2026-12-28.zh-CN.md) only. No release or installation.
- **[Raw attribute CSV](docs/TEXT_POINT_IMPORT.md)** A separate [Python command](scripts/export_text_point_attributes.py) exports a saved XYZ/CSV layer with declared units, raw measurements, validity flags and working PLY indices. It verifies saved deletions, refuses ambiguous mappings and writes only a new file. Desktop XYZ/CSV exports are unchanged. The color flag records RGB validity. This importer does not store an alpha channel for export. [Synthetic Linux CPU checks](docs/validation/rc78-cumulative-2026-12-28.zh-CN.md) only. No release or installation.
- **[Optional RGB validity column](docs/validation/rc77-cumulative-2026-12-28.zh-CN.md)** In the text point mapper, choose all three RGB channels and a separate color flag when 1 means valid and 0 means invalid. Valid black stays black. Invalid colors appear neutral gray and retain their raw components. The flag defaults to off and works independently of intensity. Synthetic Linux CPU tests and dialog syntax check only. No release or installation.
- **[Optional intensity validity column](docs/validation/rc76-cumulative-2026-12-28.zh-CN.md)** In the text point mapper, select a raw intensity column and an optional flag column when the source defines 1 as valid and 0 as invalid. Valid zeros count. Invalid readings stay out of the range and display statistics. The flag defaults to off. Existing projects are unchanged. Synthetic Linux CPU checks and dialog syntax check only. No release or installation.
- **[Text point cloud intensity](docs/validation/rc75-cumulative-2026-12-28.zh-CN.md)** Column suggestions now distinguish raw readings from Workbench display codes and validity flags. If a separate intensity flag is present, review missing values and select the measurement column manually. Existing projects retain their saved choices. Synthetic Linux CPU checks only. No release or installation.
- **[First row of XYZ and CSV scans](docs/validation/rc74-cumulative-2026-12-28.zh-CN.md)** Automatic header detection now keeps rows made entirely of missing or nonfinite readings in coordinate validation. An invalid first point stops the import and shows the source line. For an intentional header made of such labels, select the first row as the header. Existing projects are unchanged. Synthetic Linux CPU checks only. No release or installation.
- **[RC73 cumulative candidate](docs/validation/rc73-cumulative-2026-12-28.zh-CN.md)** The model scale CLI also reserves the selected PLY’s companion `.cameras.json` path and, for an unbound model, the shared `cameras.json` in its folder. Save reports in a separate folder and choose a fresh version directory. The desktop’s manual save dialogs are unchanged.
- **[Model scale output paths](docs/validation/rc73-scale-sidecar-2026-12-28.zh-CN.md)** The scale CLI now rejects reports and version directories at the selected PLY model’s reserved `.quality.json` path before writing. Use a different name to keep the original model readable. Existing sidecars and prior versions are left intact. Synthetic Linux CPU checks only. No release or installation.
- **[RC72 cumulative candidate](docs/validation/rc72-cumulative-2026-12-28.zh-CN.md)** Includes both geometry changes below and retains the RC70 delivery checks. Keep original reports and run records. For a common evaluation, replay each original input with the same evaluator and environment in fresh destinations. The optional evaluator records compare declarations only. Linux CPU synthetic checks only. No release or installation.
- **[Cancelling geometry reports](docs/validation/rc72-geometry-cancel-2026-12-28.zh-CN.md)** New evaluations and report replays now check for cancellation while writing the report and just before publishing it. A cancellation detected then leaves the destination available for retry. Published results, sampling and report formats are unchanged. Verified with synthetic Linux CPU workers. No release or installation.
- **[Mesh evaluation memory](docs/validation/rc71-mesh-evaluation-2026-12-28.zh-CN.md)** Independent geometry evaluation batches PLY triangle indices and releases source arrays earlier. Peak process memory fell in all 24 synthetic Linux CPU pairs. Elapsed time varied. Sampling, precision, thresholds and report formats are unchanged. No release or installation.
- **[RC70 cumulative candidate](docs/validation/rc70-cumulative-2026-12-28.zh-CN.md)** Packed PLY decoding includes the reader compatibility checks and their startup cost. Full Mip automatic selection requires a verified chain from the original through the fused model, cameras and quality records to the metre export. Model-only scaling still cannot rebind Full Mip. Individual candidate timings and status below refer to the original checks. No release or installation.
- **[PLY export compatibility](docs/validation/rc70-ply-reader-2026-12-28.zh-CN.md)** Block reads use the checked plyfile 0.8.1 and 1.0.3 interfaces. An unknown distribution, module mismatch or changed private signature selects the public reader. Parse failures now return structured diagnostics. Compatibility checks add startup cost. Linux CPU synthetic checks only. No release or installation.
- **[Binary PLY coordinate export](docs/validation/rc69-coordinate-read-2026-12-28.zh-CN.md)** The exporter reads fixed-width, single-table vertex data in blocks, keeping the original precision and source checks. On three synthetic Linux CPU cases, median command time with cancellation polling fell by 78–83%. ASCII files, lists and meshes keep the existing decoder. No release or installation.
- **[Full Mip automatic selection](docs/validation/rc68-full-mip-selection-2026-12-28.zh-CN.md)** Verify the original 3DGS, fused model, cameras, quality records and metre export before selecting a delivery. Keep the whole output directory. Incomplete bundles stay unselected. Model-only scaling still cannot rebind Full Mip. Separate, unreleased candidate.
- **[Model scale versions](docs/validation/rc68-model-source-archive-2026-12-28.zh-CN.md)** Creating a version now keeps the referenced camera file with the archived source. Missing or mismatched cameras and conflicting recorded textures stop creation. Restore the matching files and try again. For Full Mip, use coordinate export. Model-only scaling cannot rebind the required quality record. Existing archives remain unchanged. Linux CPU synthetic checks only. No release or installation.
- **[Opening earlier deliveries](docs/validation/rc67-native-receipt-2026-12-28.zh-CN.md)** Automatic selection now skips ambiguous or edited Gaussian exports even when an earlier receipt says ready. Keep the original receipt and file group for separate review. Full Mip automatic selection remains limited. Linux CPU checks only. Not released or installed.
- **[Metric model delivery](docs/validation/rc67-metric-delivery-reuse-2026-12-28.zh-CN.md)** A retry now reports a conflict if the delivery name holds a cropped, scene-edited or ordinary point-cloud export of the same input. The worker keeps the existing files and the completed training status. Check earlier receipts against the exported sidecars. Linux CPU synthetic checks only. No release or installation.
- **[Fixed-camera import](docs/validation/rc66-camera-input-overwrite-2026-12-28.zh-CN.md)** Overwrite now stops if the destination contains a referenced photo, calibration file or initialization input, including an empty SfM point table. Choose a new scene name to retry. Earlier imports cannot restore missing originals automatically. Verified with synthetic Linux CPU data only. No release or installation.
- **[Duplicate PLY coordinates](docs/validation/rc64-native-ply-axes-2026-12-28.zh-CN.md)** This separate candidate stops native loading and cropped export when multiple vertex columns describe the same axis, such as `X` and `x`. Keep the source and check the intended mapping before preparing a separate copy. Unique mixed-case axes still work. Headless Linux CPU tests only. Not released or installed.
- **[PLY geometry evaluation](docs/validation/rc65-evaluation-ply-xyz-2026-12-28.zh-CN.md)** Both inputs now accept unique scalar axes such as `X/y/Z`. Duplicate or list-valued coordinates stop evaluation before a report is written. Existing reports remain unchanged. The evaluator source digest changed. Check ambiguous originals and rerun comparison groups with one evaluator. Synthetic Linux CPU checks only. No release or installation.
- **[PLY coordinate fields](docs/validation/rc64-ply-position-fields-2026-12-28.zh-CN.md)** Recorded-coordinate export and model scaling now accept uniquely named XYZ columns such as `X/y/Z` on point clouds and meshes, preserving their spelling and order. Conflicting axes such as `X` alongside `x` stop export before writing a new model. Check older results against the original. Synthetic Linux CPU checks only. No release or installation.
- **[Rotated PLY normals](docs/validation/rc63-ply-normal-rotation-2026-12-28.zh-CN.md)** Recorded-coordinate export and model alignment now rotate complete vertex and face normals with names such as `NX/NY/NZ` or `nx/NY/Nz`. They keep the original spelling and stop if the rotation would require guessing between duplicate axes. Re-export affected files from the retained originals. Synthetic Linux CPU checks only. No release or installation.

## 2026-12-27

- **[Fixed-camera lens declarations](docs/validation/rc61-camera-lens-2026-12-27.zh-CN.md)** Metric camera JSON import stops when a view explicitly declares uncorrected distortion, nonzero coefficients or an unsupported projection. Use matching undistorted photos and pinhole calibration. Existing datasets are unchanged. Verified on Linux CPU only.
- **[Recorded PLY mesh crops](docs/validation/rc60-mesh-crop-2026-12-27.zh-CN.md)** If deleting vertices removes every polygon, the coordinate exporter stops before writing any files. Keep at least one complete polygon and retry with the same output name. Existing files are unchanged. Linux CPU CLI checks only. Unreleased and uninstalled.
- **[Initialization CLI output conflict](docs/validation/rc58-output-recovery-2026-12-27.zh-CN.md)** `create-version` now rejects a report path that resolves to the same location as the new version directory before publishing anything. Correct the report path and retry with the same directory name. Existing versions and training settings are unchanged. Linux CPU CLI checks only. Unreleased and uninstalled.
- **[Mesh evaluation](docs/validation/rc57-evaluation-collinearity-2026-12-27.zh-CN.md)** Geometry evaluation now rejects collinear source triangles even when rotation produces a tiny apparent area. Existing reports are unchanged.
- **[Reimporting a managed camera dataset](docs/validation/rc56-camera-reimport-2026-12-27.zh-CN.md)** Blender splits, metric camera JSON and trajectory datasets can reuse the calibration files archived with the managed copy when the original relative files are absent. A conflicting file or digest still stops import. Training and checkpoint checks are unchanged. Linux CPU worker tests only. No release or installation.
- **[PLY source CRS on model scaling](docs/validation/rc56-obj-info-crs-2026-12-27.zh-CN.md)** New baked metric versions retain explicit `obj_info` CRS declarations in the input provenance field of the sidecar. The output stays in a local metric frame. Existing files remain unchanged. Verified on synthetic data with Linux CPU only. Unreleased and uninstalled.
- **[Camera paths in experiment history](docs/validation/rc56-camera-history-2026-12-27.zh-CN.md)** Moving a newly saved project now keeps its managed camera manifest with the dataset. Saving a portable project also maps the manifest of a linked dataset included in the package. Existing data identities and checkpoint checks are unchanged. Linux CPU storage tests only. No release or installation.
- **[Geometry comparison CSV](docs/GEOMETRY_COMPARISON.zh-CN.md)** Add `--csv` for UTF-8 spreadsheet rows. Incomplete or incompatible groups return only the header. Default tables, JSON, metrics and exit codes are unchanged. Synthetic Linux CPU checks only. No Excel or Windows test, release or installation.
- **[Fixed-camera dataset summary](native/src/CameraDatasetInfo.cpp)** The summary explains existing EXIF orientation and high bit depth warnings in all three languages and keeps the original codes. Import, calibration and training are unchanged. Checked with synthetic Linux QtCore summaries only. No release or installation.
- **[Geometry comparison output](docs/GEOMETRY_COMPARISON.zh-CN.md)** The CLI now writes UTF-8 to redirected output and error streams. Inherited CP932 no longer turns valid tables into input errors. JSON fields and metrics are unchanged. Tested on synthetic Linux CPU inputs only. No release or installation.
- **[Geometry run records](docs/GEOMETRY_COMPARISON.zh-CN.md)** An optional command runs the evaluation or replay worker and prints a report digest, evaluator source digest and selected runtime versions. Incomplete records are marked unknown. The default worker, metrics and output files are unchanged. Synthetic Linux CPU checks only. No release or installation.
- **[Evaluator declarations](docs/GEOMETRY_COMPARISON.zh-CN.md)** The optional `--evaluator-records` file matches user declarations to report labels and SHA-256 digests. Different or incomplete records suppress measurements. Actual builds remain unverified. Existing reports and default comparisons are unchanged. Synthetic Linux CPU tests only. No release or installation.
- **[XYZ/CSV header detection](docs/validation/rc49-text-cloud-2026-12-27.zh-CN.md)** When a comment lists columns, automatic import now recognizes a following nonnumeric header with unambiguous X, Y and Z names. Numeric points keep their original values. Comment-only units remain unknown. Independent RC49 candidate checked with synthetic Linux QtCore inputs. No release or installation.
- **[Compare geometry reports](docs/GEOMETRY_COMPARISON.zh-CN.md)** The RC48 source candidate adds a read-only Python CLI for selected v1 summaries. It checks the reference, transforms, sampling records and coverage denominator before showing both directions. Incomplete or differing protocols suppress group scores. No evaluation or training defaults changed. Linux CPU synthetic checks only. No release or installation.
- **[RC47 geometry statistics](docs/validation/rc47-2026-12-27.zh-CN.md)** RC46 now batches distance quantiles and reuses contiguous, finite arrays read-only. Reports, distance order, input checks and UTF-8 scale receipts are preserved. Synthetic Linux CPU checks with NumPy 2.3.5 only. Whole-task speed on large models is untested. No release or installation.
- **[RC45 geometry report performance](docs/validation/rc45-cpu-io-efficiency-2026-12-27.zh-CN.md)** Computing several distance percentiles now shares work. Contiguous distance arrays with no missing values avoid a filtering copy. Existing reports, thresholds, sample order and source checks stay unchanged. The measurements cover CPU statistics on synthetic data only.
- **[RC46 scale command receipts](docs/validation/rc46-2026-12-27.zh-CN.md)** RC45 now includes UTF-8 JSON receipts for scale commands, including refusals to overwrite a report. Existing geometry reports, training checks and file identities are preserved. Synthetic Linux CPU CLI checks only. Windows and third-party readers are untested. No release or installation.
- **[Unicode paths in scale commands](docs/validation/rc44-unicode-input-2026-12-27.zh-CN.md)** Inspection, solving and version creation now write UTF-8 JSON even when the worker inherits CP932. Previously a saved version could appear to fail. File identities and training checks are unchanged. Independent RC44 follow-up tested on synthetic Linux CPU inputs only. Windows and desktop UI untested. No release or installation.
- **[RC45 geometry reports](docs/validation/rc45-2026-12-27.zh-CN.md)** RC44 now includes per-side sampling details in new v1 reports. The comparison tool checks those details separately from the original fields. Existing reports, thresholds and photo warnings are preserved. Check strict third-party readers before use.
- **[RC43 geometry sampling details](docs/validation/rc43-metric-report-2026-12-27.zh-CN.md)** New `report.json` files identify how each side was sampled and which seed was used. Repeated point rows count separately. Mesh sampling uses triangle area. Existing reports, defaults and metrics stay unchanged. Synthetic Linux CPU checks only. No release or installation.
- **[RC44 photo import](docs/validation/rc44-2026-12-27.zh-CN.md)** The bit depth advisory below is now integrated with RC43. New fixed-camera imports can report both bit depth and EXIF orientation. Check decoded pixels before training. Original images, calibration and training behavior are unchanged.
- **[RC42 fixed-camera image bit depth](docs/validation/rc42-image-channel-2026-12-27.zh-CN.md)** New fixed-camera imports warn once when a PNG or TIFF declares more than 8 bits per sample. Training may see reduced precision or reject the decoded image mode. Check the pixels before training. Original files, calibration and existing jobs stay unchanged. Synthetic Linux CPU checks only. No release or installation.
- **[RC43 material checks and model scaling](docs/validation/rc43-2026-12-27.zh-CN.md)** SuGaR stops before preview if OBJ and geometry PLY vertex or triangle counts differ. New exports fix the omitted log scales noted at the summary stage below. Re-export affected older versions from the original model.
- **[RC41 scaled model export](docs/validation/rc41-scale-export-2026-12-27.zh-CN.md)** Creating a scaled PLY version now adjusts each log scale for complete, unambiguous mixed-case 2DGS and 3DGS fields. Rotations with directional SH keep the original and a transform manifest. Re-export affected versions from the retained original. Existing files are unchanged. Linux CPU synthetic checks only. No release or installation.
- **[RC41 model scale summary](docs/validation/rc41-scale-summary-2026-12-27.zh-CN.md)** For PLYs without faces, `summary.gaussianDimensions` now counts axes for complete, unambiguous mixed-case scalar opacity, scale and rotation fields. This only reports the layout. Baking is unchanged and may leave mixed-case log scales unadjusted when positions change. Keep the original model. Training and rendering support are unchanged. Linux CPU synthetic checks only. No release or installation.
- **[RC42 SuGaR mesh and material counts](docs/validation/rc42-material-mapping-2026-12-27.zh-CN.md)** The worker now compares vertex and triangle counts for the generated OBJ and its geometry PLY before showing a preview. A mismatch stops the job and keeps the files for inspection. This check cannot recover omitted geometry. Verified on synthetic Linux CPU inputs only. No release or installation.
- **[RC40 fixed-camera photo orientation](docs/validation/rc40-photo-orientation-2026-12-27.zh-CN.md)** New fixed-camera imports warn once when EXIF orientation needs review. Check the calibration against the decoded pixels before training. Image bytes, camera parameters and existing jobs are unchanged. Verified on synthetic Linux CPU inputs only. No release or installation.
- **[RC40 Gaussian detection in geometry evaluation](docs/validation/rc40-model-kind-2026-12-27.zh-CN.md)** Candidate and reference PLYs without faces are now rejected as raw Gaussian centres when the complete scalar opacity, scale and rotation fields use mixed case. Existing lowercase checks remain in place. Ordinary points, meshes, source files and old reports are preserved. Linux CPU synthetic checks only. No release or installation.
- **[RC37 source cloud crop counts](docs/validation/rc37-point-sampling-2026-12-27.zh-CN.md)** Scalar PLY tiles now count a color only when all three RGB channels are present. Channel aliases match the reader regardless of case. Original rows and intensity values are unchanged. All 78 synthetic QtCore checks passed. The full CLI and Windows remain unverified. Source candidate only.
- **[RC38 coordinate storage notice](docs/validation/rc38-coordinate-storage-2026-12-27.zh-CN.md)** SuGaR jobs now identify differing XYZ axes and field types in the worker log and `result.json` when the geometry and material preview PLY files decode to different positions. Keep the OBJ referenced by `texture.obj` for the original vertex text. The notice leaves formats, units and coordinates unchanged and cannot restore lost detail. Linux CPU synthetic files only. No release or installation.
- **[RC37 PLY tangent frames](docs/validation/rc37-mesh-export-invariance-2026-12-27.zh-CN.md)** When aligning an existing model, the new PLY now rotates complete floating-point tangent and bitangent triples on vertices and faces along with the surface. This keeps the directions consistent with rotated normals. Scale alone leaves them unchanged. The original model is retained. Verified on synthetic Linux CPU inputs. No release or installation.
- **[RC36 Gaussian PLY attribute fix](docs/validation/rc36-splat-attributes-2026-12-27.zh-CN.md)** Rotating an existing 2DGS or 3DGS model now writes integer quaternion components as doubles in the new PLY to avoid a zero quaternion. Recorded-coordinate export and model scaling keep double precision through log-scale addition and quaternion rotation. The source file, opacity and number of axes stay unchanged. Linux CPU fixtures only. No release or installation.
- **[RC36 cumulative source candidate](docs/validation/rc36-2026-12-27.zh-CN.md)** Independent geometry evaluation preserves small distances near coverage thresholds at large coordinates. Automatic camera import respects the selected GSW JSON even with a `transforms_` filename. Old managed camera files and geometry reports remain readable. Recomputed distances can change. Project formats and training defaults are unchanged. Synthetic Linux CPU checks only. No release or installation.
- **[Known-camera file selection](docs/validation/rc35-camera-consistency-2026-12-27.zh-CN.md)** Automatic import respects a selected GSW camera JSON even if its name starts with `transforms_`. When selecting a file for Blender import, choose `transforms_train.json`, `transforms_val.json` or `transforms_test.json`. Unrelated backup files can no longer load neighboring views.
- **[RC34 independent geometry fix](docs/validation/rc34-geometry-invariance-2026-12-27.zh-CN.md)** Bounded plane measurements now avoid rounding that could change coverage near a threshold at large coordinates. The evaluator rejects nonfinite transformed patches and rescales extreme distances when needed for RMSE. Thresholds, sampling and file formats are unchanged. Replaying an affected report can produce corrected values. Synthetic Linux CPU checks only. No release or installation.
- **[RC35 source candidate](docs/validation/rc35-2026-12-27.zh-CN.md)** Integrates task status and log selection fixes with RC34. RC34’s unoptimized mesh timing and failures when saving through symbolic links remain open.
- **[Task status and log selection](docs/validation/rc33-training-log-2026-12-27.zh-CN.md)** A new task can no longer take over the previous task’s result during launch or final log processing. Closing the supervisor during launch prevents the worker from starting. With automatic scrolling off, selected text stays in place when the log limit splits a Windows line break.
- **[RC34 source candidate](docs/validation/rc34-2026-12-27.zh-CN.md)** Large point clouds avoid repeated index checks within a draw pass. On Linux, the budget dialog accounts for available memory and visible cgroup limits. RC33 mesh memory handling and focused-window F11 shortcuts are preserved. Point detail, budget limits, project formats and build defaults are unchanged. Synthetic Linux software rendering only. Some unoptimized mesh runs still miss timing limits. No release or installation.
- **[RC33 source candidate](docs/validation/rc33-2026-12-27.zh-CN.md)** Combines RC32 focused-window F11 handling with the verified mesh memory changes. The viewport releases unused upload buffers and the mesh cache reuses memory across build stages. Budget limits, quality, project format and build defaults are unchanged. Linux software rendering with synthetic data only. Unoptimized runs can miss timing targets. No release or installation.
- **[RC32 · F11 in floating panels](docs/validation/rc32-2026-12-27.zh-CN.md)** When a floating panel has focus, F11 toggles that panel. Focus the main viewport to toggle the main window. Verified with synthetic projects on Linux and Mesa software rendering. Moving a loaded viewport between top-level windows remains unsupported. Source candidate only, with no release or installation.
- **[RC31 mesh paging candidate](docs/validation/rc31-mesh-2026-12-27.zh-CN.md)** A large mesh can now switch to paging or reappear beside another layer under a tight shared budget. The viewport releases unused upload buffers and cache building reuses temporary memory between stages. Budget limits, display quality and project formats are unchanged. Tested with synthetic Linux software rendering. Unoptimized builds can still miss timing targets. No release or installation.
- **[RC31 point paging and Linux RAM](docs/validation/rc31-point-budget-2026-12-27.zh-CN.md)** The viewport checks the full point index once per draw pass and skips eviction scans when a page fits. On Linux the budget dialog now uses available memory and visible cgroup limits. Point detail, user limits and safety reserves are unchanged. Synthetic Linux software rendering only. No release or installation.
- **[RC31 source candidate](docs/validation/rc31-2026-12-27.zh-CN.md)** Combines RC30 history and navigation with scan import checks. Truncated PLY records fail before the layer is added. If a replacement disappears during confirmation, unsaved point deletions stay intact. Dropping multiple files keeps completed layers and reports where import stopped. Project format and defaults are unchanged. Linux synthetic checks only. No release or installation.
- **[Scan import and replacement](docs/validation/rc28-scan-batch-2026-12-27.zh-CN.md)** The RC28 candidate checks PLY record lengths before adding a layer. A missing replacement file leaves unsaved point deletions intact. A multi-file drop stops at the first failure or cancellation, keeps completed files and reports the stopping position by file. Larger ASCII and list-based PLY files may take longer to check. Linux Qt tests used synthetic scans. A timed PTX cancellation test intermittently missed the button on a memory disk. Windows is unverified. No release or installation.

- **[RC30 source candidate](docs/validation/rc30-2026-12-27.zh-CN.md)** Combines RC29 history checks with perspective navigation. If the optional floating-point target or its readback buffer is unavailable, navigation retries with the previous method and its precision limits. Defaults and display quality settings are unchanged. Synthetic Linux software tests only. Moving a viewport with a loaded mesh directly between windows still fails in a separate test. No release or installation.
- **[RC29 source candidate](docs/validation/rc29-2026-12-27.zh-CN.md)** Selecting a snapshot in a single-file project warns if a working PLY is missing. Put the original back and reselect to check again. If a model was never packaged, the message directs you to a project that contains it. Restore still checks recorded SHA-256 digests. No package format change or installer release. Built from [RC28](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729) and [e1a31478](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e1a31478222f0d39a6a44b535f06f96628ba2188). Tested on Linux with synthetic projects.

- **[Perspective orbit pivot](docs/validation/rc28-nav-unit-2026-12-27.zh-CN.md)** Double-clicking a distant surface in locked inspection now uses the selected fragment’s linear camera depth when available. This reduces unit-dependent shifts for point clouds, meshes, 2DGS and 3DGS. Picking order, coordinates, measurements, display settings and project format are unchanged. Synthetic Linux software rendering checks only. No release or installation.

## 2026-12-26

- **[RC28 history selection candidate](docs/validation/rc28-history-status-2026-12-26.zh-CN.md)** Selecting a packaged project snapshot warns when a working PLY appears to be missing. Put the original back and reselect to refresh. Restore checks remain unchanged. Tested on Linux with a synthetic project.
- **[RC28 source candidate](docs/validation/rc28-2026-12-26.zh-CN.md)** Protects current edits when a model in an older snapshot was never packaged. Adds orbit center guidance and optional depth diagnostics, disabled by default. Navigation and measurement remain unchanged. Linux synthetic checks only. No release or installation.
- **[History restore candidate](docs/validation/rc27-temporary-history-2026-12-26.zh-CN.md)** Based on RC27 `dae3f3ac`. A snapshot whose model was never packaged now explains why restore is unavailable and preserves current edits, including for older records without digests. Save the replacement layer in a project before switching back. No change to the project format, performance settings or file collection. Tested on Linux with synthetic projects. No release or installation.
- **[Orbit center guidance](docs/validation/navigation-pick-2026-12-26.zh-CN.md)** Trackball help distinguishes navigation from measurement. A miss suggests backing away if a nearby surface disappears. Optional logging shows sensitivity to adjacent depth readbacks. The observed distant pivot offset remains. Picking, clipping, units and measurement are unchanged. Synthetic Linux Qt checks only. No release or installation.
- **[RC27 source candidate](docs/validation/rc27-2026-12-26.zh-CN.md)** Combines the LAS/LAZ dialog fix with working PLY checks during history recovery. Uses Qt SHA-256. No new runtime dependency or change to the project format version. Linux verification only. No release or installation.
- **Snapshot integrity candidate (RC26 `a31f9bbc`)** New history entries record SHA-256 digests of the working PLY files. Recovery checks them before replacing edits or writing a restored project. Older snapshots remain usable and show when the original content cannot be verified. Save As retains the records across path changes. Each distinct new snapshot and checked recovery reads the referenced PLY files. Linux Qt synthetic checks only. No release or installation.
- **[LAS and LAZ import dialogs](docs/validation/las-import-dialogs-2026-12-26.zh-CN.md)** Based on [RC26](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f). Cancelling stops progress updates. When an import fails, the progress window stays closed so you can dismiss the error and retry. File formats, coordinates and defaults are unchanged. Tested in three languages with synthetic data on Linux Qt and Mesa. Windows and hardware GPUs remain untested. No release or installation.
- **RC26 candidate (RC25 `c1ecc731`)** Closing reconstruction review stops its pending helper. Cancelled E57 and PTX progress dialogs stay closed. With editing locked, the orbit center favors the visible sample under the cursor across layers. Navigation precision, clipping, project files and defaults are unchanged.
- **Closing a reconstruction review (candidate based on RC23 `7b8c9a8b`)** Closing or refreshing a review now stops its own helper and lets Qt finish handling its exit before releasing the process object. This avoids a premature destruction warning. Existing reports, save behavior and quality settings are unchanged. Checked with synthetic inputs in Linux Qt offscreen. Windows and hardware GPU testing remain pending. No release or installation.
- **[Cancel scan import](docs/SCAN_IMPORT_RESPONSIVENESS.zh-CN.md)** The E57 and Cyclone PTX progress window now stays closed after you cancel while temporary station files are removed. A completed file from the same drop stays in the project. Reading, precision, units and project formats are unchanged. Tested on synthetic scans with Linux Qt and Mesa against RC23 `7b8c9a8b`. No release or installation.
- **[Double-clicking across layers](docs/validation/surface-picking-2026-12-26.md)** With editing locked, double-clicking a surface now sets the orbit center there even when a foreground point in another layer is a few pixels away. Equally close pixels still favor the nearer surface. Object selection, clipping, coordinates and project files are unchanged. Distant depth errors remain possible. Tested with synthetic scenes on RC23 using Linux Qt and Mesa software rendering. Windows and hardware GPUs remain untested. No release or installation.
- **RC25 candidate (RC24 `82c7703e`)** Small group moves retain their distance across far-apart layers. Restoring a saved version refreshes the transform fields. Scale actions fit smaller screens. Managed workspaces exclude unrelated parent camera poses, and near-vertical camera views keep their tilt. Existing project contents and defaults are preserved.
- **Multi-layer transforms (RC22 `c3af10bf` follow-up)** Small moves now reach all selected layers even when their origins are far apart. Restoring an earlier version of the active layer immediately refreshes its position, rotation and scale. File formats and defaults are unchanged. [Synthetic Linux Qt checks and limitations](docs/validation/group-translation-2026-12-26.md). Windows and hardware GPU checks are pending. Unreleased and uninstalled.
- **Scale and Align on smaller screens (candidate based on `08edf867`)** The initial window now leaves room for the action buttons when the desktop is short or scaled. The usual size is retained where it fits. Manual resizing, dock layout, controls and project data are unchanged. [Test results and limits](docs/validation/coordinate-desktop-2026-12-26.md) cover synthetic Linux Qt sessions. Windows and hardware GPU checks are pending. Unreleased and uninstalled.
- **Project portability (candidate on RC22 `c3af10bf`)** Opening or saving a managed working copy no longer picks up a host folder’s unrelated legacy camera poses. Shared poses inside the workspace still work. Files already inside a package are retained. [Synthetic Linux Qt checks](docs/PROJECT_PORTABILITY_QA.zh-CN.md) only. Windows pending. Unreleased and uninstalled.
- **Go to camera near vertical (candidate based on RC22 `c3af10bf`)** Locating a camera aimed almost straight up or down now retains its small tilt and keeps the optical center aligned with the imported pose. Photo selection, project files and defaults are unchanged. Checked with synthetic COLMAP views and metre and centimetre exports on Linux using Qt offscreen and CPU projection. Windows, GPU rendering and real captures remain unverified. No release or installation.
- **RC24 candidate (RC23 `7b8c9a8b`, geometry `b33d4067`, image quality `e9340969`)** In Quality Comparison, check a saved geometry evaluation before rerunning it with relocated files. Review image pairs again after changing a folder. The scoring rules and original reports are preserved.
- **Independent geometry rerun (candidate on `95e193f4`)** Open a saved report, reselect renamed or moved inputs by role and verify their full hashes before rerunning in a fresh folder. Reports missing the request or required hashes remain view-only. [Synthetic Linux Qt checks](docs/GEOMETRY_REPLAY_QA.zh-CN.md) only. Windows pending. Unreleased and uninstalled.
- **Independent geometry evaluation (candidate based on RC19 `4703c9b1`)** New and reopened summaries show thresholds, units, directional RMSE, sampling details and input identifiers. Missing distances appear separately from finite distances above threshold. Basic summaries remain readable. Defaults and file formats are unchanged. [Synthetic Linux offscreen checks](docs/GEOMETRY_REPORT_QA.zh-CN.md) only. Windows pending. Unreleased and uninstalled.
- **Image measurement progress and masks (candidate on `e09ccec0`)** Folder measurements show the reviewed total from the start. The CPU skips SSIM filtering only for tiles with no complete valid window. Adopting a report rechecks identical bytes without parsing the same JSON again. Defaults, hashes and scoring are unchanged. Tested with synthetic images on Linux CPU and offscreen Qt. Windows, GPU rendering and training remain unverified. Unreleased and uninstalled.
- **Image Quality Measurement (candidate on RC19 `4703c9b1`)** Refresh and review changed folder pairs before measuring. Advanced manifests can check declared pinhole cameras, crop bounds and file hashes. Measurement and comparison show the split and valid counts. Inconsistent Workbench summaries are rejected. Existing pairing defaults and PSNR/SSIM formulas are unchanged. Declarations cannot establish independent validation or geometry accuracy. Tested with synthetic images on Linux CPU and offscreen Qt. Windows, GPU rendering and training remain unverified. Unreleased and uninstalled.
- **RC23 candidate (RC22 `c3af10bf`, units `d1d28914`, navigation `576e299a`)** When you open a project with a hidden active layer, visible layers finish framing as they load unless you have already changed the view. Check conflicting units in Properties before comparing measurements. Existing coordinates and unit priorities are preserved.
- **[Layer unit conflicts](docs/UNIT_CONFLICT_CHECKS.md)** The inspector and coordinate reports now flag conflicting PLY or projection units and identify the unit in use. Existing precedence, scale validation and geometry are preserved. Verified against `9b170d2b` with synthetic Linux Qt projects. Windows and hardware GPU checks are pending. No release or installation.
- **Opening a project with a hidden active layer (increment after `21c9cff4`)** The first view now finishes fitting the visible layers when their data arrives. Zooming while they load keeps your chosen view. Settings, rendering quality and project files are unchanged. Tested with the desktop on Linux and Mesa software rendering. Windows and hardware rendering remain unverified. No release or installation.
- **Reset View and wheel zoom (RC19 candidate based on `4703c9b1`)** When the active layer is hidden, Home and wheel zoom reuse the visible layers’ exact transformed corners within each operation. Projection also computes the camera position once per call. The change preserves quality, settings and project files. Tested with synthetic layers on Linux and Qt offscreen. Windows and GPU rendering remain unverified. No release or installation.
- **RC22 candidate (RC21 `52d04605` and E57 `ab71751b`)** Reopen station PLY files without applying the scanner pose twice. The history checks and the separate source and fitted units in the scale CSV remain in place. Existing projects and defaults are unchanged.
- **E57 station export and reopen (candidate based on RC19 `4703c9b1`)** Reopening a Workbench station PLY restores its identity, original pose and intensity control. Use a project to retain display settings. LAS/LAZ now scales 8-bit colors correctly and requires a known supported RGB range. Export hints describe which formats omit station data. Checked on synthetic scans with Linux Qt offscreen and the native exporters. Windows and GPU checks are pending. No release or installation.
- **RC21 candidate (history `4696aaf5`, scale observations `9b170d2b`)** After restoring a PLY layer marked `obj_info units cm`, the CSV records 0.01 metres per input unit even if the control points yield a fitted scale of 0.02. If a working copy is incomplete, you can keep editing the current layers and retry once the copy is complete. This source update leaves existing exports and defaults unchanged.
- **Scale observations CSV (RC19 `4703c9b1` follow-up)** For PLY files without a scale sidecar, the CSV now reads standalone unit declarations from both `obj_info` and `comment`. Conflicting declarations leave the unit unknown and the conversion factor blank. Existing control-point requests, fitted scales and project formats are unchanged. Tested on synthetic data with Qt offscreen on Linux. Windows verification is pending. No release or installation.
- **Project history (RC20 candidate based on RC19 `4703c9b1`)** File → Version History checks the selected snapshot’s working PLY files before switching layers. If a copy ends early, unsaved layers stay open. Restore the complete PLY and retry. Save and Save As also check the current layers, including hidden ones. The project format is unchanged. These checks cover declared record lengths and counts and cannot detect every change to a value. Tested with synthetic projects on Linux using offscreen Qt. Unreleased and uninstalled.

## 2026-12-24

- **Gaussian GLB provenance (independent candidate on RC15 `3d961d5b`)** Newly imported layers identify the PLY working copy, layer ID, original filename and available SHA-256. Keep the GLB separately. Older projects retain unknown origins. Saving in RC15 drops the annotations from the current scene. Verified with synthetic data on Linux offscreen Qt only. Unreleased and uninstalled.

- **Find Layer (private candidate on RC15 3d961d5b)** Use View → Find Layer… or Ctrl+F in the project tree to look up model layers by name, full ID or recorded model path. Confirm a result to reveal its row while preserving the selection, viewport and hidden state. F and photo search are unchanged. No project format changes. Tested on synthetic data with Qt offscreen on Linux. Windows and GPU checks are pending. Unreleased and not installed.

- [Direct textured OBJ and PLY exports](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4703c9b1aabfce691993e098d3571dece0e783f3) now honor cancellation before finalization. The final write disables cancellation and reports the actual result. The OBJ and PLY progress window also stays closed when an export error appears. Collection exports are unchanged.

- **GLB and triangle mesh export (private RC14 candidate, fa2c0467)** Cancelling a single GLB before finalization keeps the existing file. Finalization disables cancellation and reports the result. OBJ and GLB omit placeholder colors on uncolored meshes. Renamed PLYs and portable projects retain matching UV textures. Restore missing declared images before export. Linux CPU checks only. Unreleased and uninstalled.

- **Camera Photos (private candidate on RC13 `ede3309e`)** In 3DGS and 2DGS projects, find a photo by its full view ID or a relative path fragment. Enter cycles through matches without reordering cameras or changing the viewpoint. The panel shows the model file frame and recorded split when available. A missing, changed or unreadable photo no longer displays a verification claim. Linux offscreen Qt with synthetic data only. Unreleased and uninstalled.

- **Gaussian memory (private delta on 8ef45bb5, RC12 tree 24fca709)** View → Resource Budget shows the shared ledger, extra 3DGS and 2DGS arrays, recent GPU requests and queued replacements separately. The loading count covers all model types. No new limits, settings, project changes or training changes. Linux offscreen Qt and simulated uploads only. Windows and real GPUs remain unverified. Unreleased and uninstalled.

- **Depth cloud comparison (opt-in prototype based on 13401fd3)** Preview two XYZ products from one training contract. Create a new project with one copy converted to the reference frame or restore the original pair. Requires declared metric units. Desktop defaults are unchanged. Linux CPU checks only. Unreleased and uninstalled.

- **Compare depth point clouds (candidate based on c3e44aa7)** The Workflow menu previews two original XYZ depth products from the same training contract. Explicit confirmation creates a separate project, preserving the originals and current project. Gaussian models are unsupported. Linux Qt offscreen checks only. Unreleased and uninstalled.

- **Training monitor (standalone private candidate on RC10 tree 13401fd3)** 3DGS and 2DGS hide the remaining training time on pause, cancellation, failure, or completion and during delivery after training. Late events no longer change the confirmed status or progress bar. Active timing and log handling stay unchanged. Checked on Linux with CPU fixtures and offscreen Qt. Unreleased and uninstalled.

- **Known cameras from Metashape exports (private candidate on RC11-build `caec9eb2`, upstream `8ef45bb5`)** Two opt-in [XML 2.0.0 modes](docs/METASHAPE_CAMERAS.md) keep internal coordinates or apply one local chunk transform. Requires explicit zero distortion and matching undistorted photos. Scale stays unknown. The CLI can bind every XML or COLMAP image to a split. Without a map all views train. Managed reimport checks archived calibration bytes when the primary file is absent. Linux CPU and offscreen Qt checks on synthetic data only. Native projects and real exports remain unverified. Unreleased and uninstalled.

- **Desktop geometry evaluation (private delta on 8ef45bb5, tree 01b781bb)** Open **Workflow → Compare Quality… → Evaluate Geometry…** with an existing request. Exact CPU BVH search is optional and resets to off on reopening. Each successful run saves new files. Viewing a saved summary leaves the project and quality comparison unchanged. Tested with synthetic data in Linux offscreen Qt only. Unreleased and uninstalled.

- **Cyclone PTX import (private delta from 55812a7d)** Import Model and drag-and-drop accept confirmed metre-based Cyclone ASCII scans. Each scan keeps its own source measurements and scanner pose. Missing colors are marked, and CRS stays unknown. Synthetic Linux checks only. Other exporters and Windows remain unverified. Unreleased and uninstalled.

- **Independent geometry evaluation (private delta on 8ef45bb5, tree a5934b0f)** The CLI can use `--mesh-search bvh` for bounded CPU point-to-triangle search. Reports identify indexed directions. The default NumPy scan, sampling and coverage rule are unchanged. Dense overlap can exhaust the index budget. Linux synthetic checks only. Unreleased and uninstalled.

- **Known-camera preparation (private delta on 8ef45bb5, RC12 tree 24fca709)** The [offline CLI](docs/CAMERA_UNDISTORT.md) exports explicitly calibrated OpenCV Brown4 views to a fresh directory with validity masks, unchanged poses and splits. Only fully covered sets produce a locked import manifest. Default import and training behavior are unchanged. Synthetic Linux CPU checks only. Unreleased and uninstalled.

- **Brown4 desktop preparation (private delta on bc815230)** Open [Prepare undistorted photos…](docs/CAMERA_UNDISTORT.md) in Workflow to check original photos, K, splits and mask coverage before confirming. Cancel or open a verified result without editing the project. Only fully valid exports support separate locked import. Synthetic Linux Qt tests only. Unreleased and uninstalled.

- **E57 station export (private RC10 candidate, a5934b0)** PLY export after point deletion now records the retained point and valid intensity counts. Baked scene coordinates are marked separately from the original pose. Sensor values and the file-wide intensity range stay intact. Linux CPU checks only. Unreleased and uninstalled.

- **Text point cloud units (private RC10 candidate, a5934b0)** New XYZ and CSV imports keep a matching explicit m, cm or mm unit on all three mapped axis headers. Raw numbers stay unchanged. Incomplete or conflicting labels leave the unit unknown. Linux CPU checks only. Unreleased and uninstalled.

- **Paged meshes (private RC10 candidate, a5934b0)** If a replacement fails during a page read, the original mesh can request that page again. A late result leaves a newer read of the same page intact. Linux CPU checks only. Unreleased and uninstalled.

- **LAS/LAZ survey clouds (private RC10 candidate, a5934b0)** New imports of custom projected GeoTIFF grids no longer label the point axes with the base geographic EPSG code. Existing work copies keep their saved label. Import reuses its point buffer and isolated export avoids an intermediate file copy. Source measurements, projection records and final save checks are retained. Tested with synthetic data on Linux CPU. Unreleased and uninstalled.

- **Viewport memory (private RC10 candidate, a5934b0)** The viewer releases CPU staging after upload and discards sorting buffers when closing or suspending a scene. For indexed 3DGS and 2DGS, setting `GSW_SHARE_GAUSSIAN_ORDER=1` before launch lets the uploader reuse the exact sorted indices. Off by default. Linux CPU checks only. Unreleased and uninstalled.

- **UI fix (private RC10 candidate, a5934b0)** Linking and recovering datasets, naming media import tasks and suggesting training experiments now preserve literal %1 and %2 in names. Linux Qt Core checks only. Unreleased.

- **Coordinate reports (private RC9 paths increment, 8ef45bb5)** JSON and CSV exports now reject destinations that refer to the loaded model, including file links. Separate reports can still be replaced. Tested on Linux with synthetic data only. Unreleased.

- **Fixed-camera import (private RC9 increment, 8ef45bb5)** Import now stops before replacing a dataset when a managed file would collide with metadata or another path, or has a Windows-incompatible name. Files with the same name in distinct folders remain valid. Linux synthetic checks only. Unreleased and uninstalled.

- **Scale observations (private RC13 increment, `ede3309e`)** Model and camera scale dialogs export one CSV row per original constraint in input order, with separate input units, reference units and check results. Saving and reusing constraints preserves unedited structured provenance. Keep the JSON files for replay. Solver, training and version creation rules are unchanged. Unreleased and uninstalled.

## 2026-12-23

- **Legacy COLMAP initialization (private RC7 delta, 8ef45bb5)** Native 3DGS and 2DGS check existing `points3D.ply` coordinates and colors against the camera model’s sparse points. Ambiguous input or a training rerun that would replace this file stops before launch. Use a separate copy for realignment. Declared external and random initialization are unchanged. Keep prior batches on their matching runtime. Linux CPU checks only. Unpublished and uninstalled.

- **Multi-object editing (private RC4 follow-up, 8ef45bb5)** Switching transform tools cancels the previous preview for the entire selection. Group transforms wait for every source. A stale batch for a replaced source is rejected. Opening a project clears the previous session’s history and selection even when object IDs and paths match. Saved point cuts remain undoable. Linux Qt CPU checks only. No file format change, release or installation.

- **Scale and alignment (RC4 increment, 8ef45bb5)** An incomplete control no longer masks a failed independent pair. Baking uses verified copies. The dialog preserves report bytes and checks the estimate and receipts before adopting a new version. The CLI can pin an estimate with `--expected-solution-sha256`. Resume existing batches in their original runtime. Cloud candidate, unreleased.

- **Locked COLMAP import (private RC5 follow-up, 8ef45bb5)** Selecting a cameras, images or points3D file pins its folder and format. An incomplete camera pair or conflicting format is rejected. Folder auto-detection still prefers binary within a model. Optional sparse points use the selected format only. Existing imports are unchanged. Keep the original runtime for source-pinned resumes. Linux CPU checks only. Unreleased and uninstalled.

- **Training metrics and memory checks (RC3 candidate, 8ef45bb5)** Both trainers sample up to five distinct training views and pool squared channel errors for PSNR. Exact fits clear stale display values. Image measurement rejects incomplete PNG chunks and bad checksums. Paired images remain unverified. Growth checks reject malformed tensor layouts and give inconsistent allocator counters no cache credit. Keep the original runtime for source-pinned batches and quality-plan resumes. Linux CPU checks only. Unreleased.

- **RC4 batch resume** When the training sources differ from the saved queue or cannot be verified, resume is disabled and the prior coordinator receipt is preserved. Use the version that created the queue to resume. Unreleased Linux cloud candidate.

- **SPZ exchange (private RC3 candidate)** Reject impossible rotations, nonzero v4 reserved bytes and source changes detected during import. Check size and memory limits before replacing an export. For exceptionally repetitive v4 data, choose v3 or PLY. Correct the last degree-four SH sign on Y-axis flips. Older files lack a writer identifier, so that coefficient may differ. Prefer the original PLY for re-export. Linux CPU checks only. No Windows, release or installation acceptance.

- **RC3 crop import** If a binary tile is too short for its declared vertex scalars, the entire group is rejected before any layer is added. The previous scene stays active.

- **Survey crop (RC2 candidate)** Corrected rounding at shared grid faces and rejected incomplete LAZ chunk tables and short PLY staging files before publication. Completed tiles release their temporary rows early to reduce peak storage for multi-tile jobs. Single-tile crops still need temporary space. Linux headless checks only. Windows acceptance, release and installation remain pending.

- **Gaussian GLB import and collection export (RC2 candidate)** Both 3DGS and 2DGS now check the local position bounds and attribute layout before committing a working copy. A changed source detected after the final progress callback stops publication of the collection. Existing projects and source assets keep their formats. Linux CPU checks only. Windows and rendering checks pending. Unreleased.

- **Runtime checks (8ef45bb5 + RC3)** Import and 3DGS/2DGS preflight reject incompatible reports and incomplete probes. Video checks distinguish FFmpeg from ffprobe and retain the OpenCV fallback. Training probes keep the selected virtual environment. The source setup script skips Miniforge installation and runtime directory creation in check-only mode. Use the original version for batches pinned to its source. Linux CPU checks and static PowerShell review only. Windows and CUDA acceptance pending. Unreleased.

- **RC2 scene protection** A binary PLY that cannot contain its declared vertex scalars is rejected before appending or replacing a model. The current scene and transforms are preserved. The check runs before any prompt to discard unsaved point edits. It does not scan variable-length lists.

- **Point selection and precise edits (candidate)** For point clouds, 3DGS and 2DGS, a brush click uses the displayed
  radius and open strokes leave the interior untouched. Visible-only selection in perspective also limits depth
  to 0.6% beyond the nearest point in each cell. Close-up picking respects the near plane. Fine rotations and
  small changes on a different axis survive undo and save. Overflowing numeric edits are discarded. Coordinate labels
  and CSV keep distinct double values. Source models and the project format stay unchanged.
  Cloud CPU and Qt offscreen checks on [8ef45bb5](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166) + RC1. Windows and GPU checks pending. Unreleased.

- **Depth and mesh generation (RC2 candidate)** 3DGS and 2DGS jobs check the admitted model, coordinate frame, units and output files before reporting success. Renderer shutdown failures and late cancellation retain depth evidence without publishing a completed point cloud. All four mesh methods reject truncated binary training data, incompatible scale layouts, output inside the model directory and non-integral face indices. TSDF checks renderer and Open3D imports. GS2Mesh checks frame numbers, sampled visibility masks and the model digest. Older cache manifests may require regeneration. Defaults and depth definitions are unchanged. Linux CPU checks on 8ef45bb5 + RC2 only. Windows and GPU validation, release and installation remain pending.

- **Training recovery and coordinate export (candidate)** New 3DGS and 2DGS checkpoints store NumPy random keys
  as integers for restricted loading. Existing checkpoints are unchanged. Keep the original runtime for paused
  jobs with an explicit quality plan. Recovery rejects empty project roots and linked or oversized records and
  reports POSIX path lookup errors. PLY export removes conflicting unit declarations and reduces rounding on
  repeated exports in the same frame. Based on [8ef45bb](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166), unreleased.

- **Training queue and process recovery (candidate on RC1)** Reopened queues show verified live progress and
  completed and failed counts. A stale control window cannot stop a replacement worker. Explicit recovery checks
  the previous writer and the interrupted run before dispatch. Damaged messages stay in the log. A failure or
  cancellation reported by a worker is no longer shown as success on exit code zero. Linux CPU fixtures and
  offscreen Qt only. Windows and CUDA remain unverified. Unreleased and not installed.

- **Safer media imports and lower peak memory.** Managed imports now stop if a selected
  file disappears, has an unsupported archive name, is empty, or fails a size check.
  The previous scene stays available for retry. Both 3DGS and 2DGS use bounded reads
  for COLMAP text observations and solve-image verification. File formats and training
  defaults are unchanged. Tested on synthetic CPU fixtures in a cloud checkout based on
  [8ef45bb](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166).
  Windows desktop validation, release and installation are pending.

- **Project dependencies (private RC5 follow-up, 8ef45bb5)** Single-file saves retain linked Full Mip metadata and declared filter widths. Missing scale or initialization history and mismatched recorded model, camera or texture hashes stop the save. Restore the matching files before retrying. Existing package format. Linux CPU checks only. Unreleased and uninstalled.

- **Portable project saves (candidate)** Save and Save As now check the active dataset's
  declared photos, camera files, initialization assets and archived originals before replacing a
  `.gsw`. Restore missing or changed files at their recorded paths and retry. Project formats and
  training identities are unchanged. Tested with synthetic Linux CPU projects on [8ef45bb5](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166) + RC1.
  Windows testing, publication and installation are pending.

- **Locked trajectory import (private RC6 increment, 8ef45bb5)** TUM, GSW CSV and JSON imports check source hashes against the bytes parsed. Calibration cannot override a pose or pixel convention. Invalid IDs, numbers with underscores, repeated file references, unreadable frames and managed path conflicts stop import. Both quaternion tolerance limits are inclusive. 3DGS and 2DGS retain their matching rules and saved format. Resume existing batches in their original runtime. Linux CPU checks only. Unreleased and uninstalled.

- **Calibrated photos (RC2 candidate)** 3DGS and 2DGS can display a verified original after a recorded training resize.
  The source lens must agree with the effective training lens and the photo binding. Conflicting calibration or
  declared distortion disables that overlay while the original remains available for inspection. In free orbit,
  the opaque fitted photo respects a nearer model. Explicit selection reuses a verified camera row.
  Based on [8ef45bb5](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166)
  and RC2. Cloud Qt and software GL checks only. Windows and hardware validation pending. Unreleased.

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

- **Loading binary PLY files.** Resident 3DGS, 2DGS and point previews read fixed-width
  vertices up to 64 KiB in one call per row. Truncated vertex data can fail before
  preview allocation, and failed reads release incomplete point and SH arrays.
  Fields, coordinates, sampling and project formats stay unchanged. Cloud CPU tests
  used synthetic data on [8ef45bb](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166). Windows verification, release and installation are pending.

- **Video import (RC4 private patch, 8ef45bb5)** Videos now have independent archive copies. Photos and videos with conflicting frame names keep their separate images. Import checks the 0.2–10 FPS range and decodes each extracted JPEG with Pillow. A partial decode or a mismatch during reconstruction input recovery stops the operation. Both 3DGS and 2DGS benefit. Keep the original runtime for existing queues. Linux CPU tests only. Unreleased and not installed.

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
