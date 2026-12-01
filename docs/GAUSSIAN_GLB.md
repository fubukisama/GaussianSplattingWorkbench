# Gaussian GLB / 高斯 GLB / ガウシアン GLB

**简体中文。** 在「文件 → 导出模型」选择「当前模型 → GLB（保留高斯外观）」。3DGS 写为标准高斯椭球；2DGS 写为带方向、无厚度的盘面。通过「文件 → 导入模型」或拖放，可以在工作台重新打开这两类导出文件。原始 GLB 不改写。普通仅支持网格的 GLB 查看器不能正确显示高斯；2DGS 的查看器还需要支持本页说明的专用扩展。需要普通中心点时单独选择 XYZ/CSV。工程、训练状态和多模型 PLY 集合与此无关。

**English.** In File → Export Model, choose Current Model → GLB (Gaussian appearance). Reopen either output with Import Model or drag and drop. A mesh-only GLB viewer is insufficient. 3DGS requires the Khronos extension; 2DGS also requires the oriented-disc extension below. XYZ/CSV remain explicit point exports. The GLB contains the cropped full source, not a viewport sample, project or resumable training checkpoint.

**日本語。** 「ファイル → モデルをエクスポート」で「現在のモデル → GLB（ガウシアンの外観を保持）」を選びます。3DGS は標準の楕円体、2DGS は厚みのない有向円盤として保存します。両形式とも本ソフトの「モデルをインポート」またはドラッグ＆ドロップで再表示できます。一般のメッシュ用 GLB ビューアーでは表示できず、2DGS には以下の拡張も必要です。中心点のみ必要な場合は XYZ/CSV を選んでください。

## Interchange contract, version 1

Both files are single-buffer GLB 2.0, one scene/node/mesh and one unindexed POINTS primitive. POINTS addresses splat **records**, not the displayed shape. The requisite extensions appear in both extensionsUsed and extensionsRequired. There is no fallback COLOR_0 primitive. An unsupported conforming reader must decline the file. Neither this profile nor the file extension is a guarantee that a particular external product implements splat rendering.

| Source | Required extension / primitive kernel | Geometry |
| --- | --- | --- |
| 3DGS | [KHR_gaussian_splatting](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_gaussian_splatting/README.md), ellipse / perspective | Linear VEC3 scales, normalized XYZW rotation, linear opacity, RGB real SH coefficients |
| 2DGS | KHR_gaussian_splatting **and** GSW_gaussian_surfels, surfel / rayPlane | Linear VEC2 tangent scales, normalized XYZW rotation, linear opacity and the same SH representation. No normal-axis scale |

GSW_gaussian_surfels is a Workbench-defined extension, **not** a Khronos standard. Its object is nested under the KHR_gaussian_splatting object's extensions and contains version: 1. The two positive float32 components of GSW_gaussian_surfels:TANGENT_SCALE are the standard deviations in the disc's local X and Y directions. Its local normal is +Z. For each viewing ray, intersect the oriented plane, transform the hit to its tangent coordinates, divide by the tangent scales and evaluate exp(−(u²+v²)/2). Discard parallel and behind-camera intersections. This represents the [2DGS ray–splat formulation](https://surfsplatting.github.io/), not the ellipse kernel with a fabricated thickness. Required KHR-prefixed attributes are ROTATION, OPACITY and each SH_DEGREE_l_COEF_n, in addition to POSITION. Depth ordering is cameraDistance and reconstructed colors are display-referred sRGB/Rec.709, blended before color conversion.

The writer converts Y-up/metres and rotates the shape **and directional SH** once. A double-precision node translation carries the origin; local attributes are uncompressed float32. The working-copy reader reverses the basis into Z-up metres and restores native log scales, WXYZ rotations, opacity logits, and channel-major SH. It reads this single-primitive, translation-only, uncompressed profile; it is not a general glTF mesh/material/animation loader. Crop masks refer to original source records. Both directions stream; writing is atomic. No URI, image, sidecar, server or original PLY is needed to reopen either exported file.

Core limits: traced metric scale required (arbitrary SfM units are not silently metres); SH degree 0–3, complete bands only; file length below 4 GiB. Directional SH combined with nonuniform scene scaling, extra antialiasing/quality filter contracts, unsupported bands and invalid numeric records are rejected rather than silently approximated. Use source-attribute PLY when this delivery format cannot represent the source.

Remote appearance checks render the source PLY, the actual GLB accessors, and the native reopened working copy from front, oblique and reverse cameras. The controls use centre points, DC-only color, and, separately for 2DGS, an incorrectly flattened 3D kernel. Synthetic inputs include cropped, overlapping, anisotropic rotated splats and third-degree SH. The reference images are numerical regression evidence, not product screenshots or promises of identical antialiasing in other renderers.
