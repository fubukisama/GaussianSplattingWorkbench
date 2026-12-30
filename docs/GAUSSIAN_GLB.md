# Gaussian GLB / 高斯 GLB / ガウシアン GLB

**简体中文。** 在「文件 → 导出模型」选择「当前模型 → GLB（保留高斯外观）」。3DGS 写为标准高斯椭球；2DGS 写为带方向、无厚度的盘面。通过「文件 → 导入模型」或拖放，可以在工作台重新打开这两类导出文件。原始 GLB 不改写。普通仅支持网格的 GLB 查看器不能正确显示高斯；2DGS 的查看器还需要支持本页说明的专用扩展。需要普通中心点时单独选择 XYZ/CSV。批量导出时选择「所选模型」或「全部可见模型」，再选 GLB；每个对象保存为独立文件，使用同一场景位置，不会逐个归零。详见[集合导出](MULTI_SCENE_IMPORT.md)。

**English.** In File → Export Model, choose Current Model → GLB (Gaussian appearance). Reopen either output with Import Model or drag and drop. A mesh-only GLB viewer is insufficient. 3DGS requires the Khronos extension; 2DGS also requires the oriented-disc extension below. For a collection, choose **Selected Models** or **All Visible Models**, then GLB. Each object writes its own self-contained file in the same physical scene frame; do not reapply a transform from the manifest. See [collection export](MULTI_SCENE_IMPORT.md). XYZ/CSV remain explicit point exports. The GLB contains the cropped full source, not a viewport sample, project or resumable training checkpoint.

**日本語。** 「ファイル → モデルをエクスポート」で「現在のモデル → GLB（ガウシアンの外観を保持）」を選びます。3DGS は標準の楕円体、2DGS は厚みのない有向円盤として保存します。両形式とも本ソフトの「モデルをインポート」またはドラッグ＆ドロップで再表示できます。一般のメッシュ用 GLB ビューアーでは表示できず、2DGS には以下の拡張も必要です。一括出力では「選択したモデル」または「表示中のすべてのモデル」を選び、形式を GLB にします。各ファイルは共通のシーン配置を保持し、個別に原点に戻しません。[一括出力](MULTI_SCENE_IMPORT.md)も参照してください。中心点のみ必要な場合は XYZ/CSV を選んでください。

## 原件与工作副本 / Original and working copy / 元ファイルと作業コピー

**简体中文。** 请单独保存原始 GLB。桌面导入将其解码为工程使用的 PLY，图层不嵌入 GLB。新导入图层的方括号显示图层 ID 前八位。将指针停在工程树图层或当前模型的文件值上，可查看原文件名、导入时的原件 SHA-256（如有）、完整图层 ID 和 PLY 路径。图层 ID 标识对象槽位，替换模型时可能复用。核对原件请按完整摘要比较。计算摘要会在后台顺序多读一遍原件。来源记录不保存外部目录，重开时也不查找或验证原件。无来源记录的旧工程保持原显示，不从目录名推定格式。旧版 RC15 可打开这些图层，但用它另存会丢失当前场景的来源标注。

**English.** Keep the original GLB separately. Desktop import decodes a PLY working copy. The layer does not embed the GLB. The brackets show the first eight characters of the layer ID. Hover over the project tree item or the active model’s file value for the original filename, its SHA-256 at import when available, the full layer ID and the working PLY path. A replacement may reuse the layer ID. Compare the full digest to identify the original. Hashing adds one sequential read in the background. The record omits the external directory and reopening does not locate or verify the original. Older projects without a record keep their previous display. RC15 can open these layers but saving in RC15 drops their current-scene annotations.

**日本語。** 元の GLB は別途保管してください。デスクトップでの読み込み時に PLY 作業コピーを作成します。レイヤーには元の GLB が含まれません。角括弧内はレイヤー ID の先頭 8 文字です。ツリーのレイヤーまたは現在のモデルのファイル欄にポインターを合わせると、元ファイル名、取得できた場合は読み込み時の SHA-256、レイヤー ID 全体、PLY のパスが表示されます。モデルの置換時にレイヤー ID を再利用することがあります。元ファイルの照合にはハッシュ値全体を使用してください。ハッシュ計算のため、バックグラウンドで元ファイルをもう一度順次読み取ります。外部ディレクトリは記録せず、再度開く際に元ファイルを検索・確認しません。記録のない旧プロジェクトでは従来の表示を維持します。旧版 RC15 でも開けますが、RC15 で保存すると現在のシーンの由来情報は失われます。

## Interchange contract, version 1

Both files are single-buffer GLB 2.0, one scene/node/mesh and one unindexed POINTS primitive. POINTS addresses splat **records**, not the displayed shape. The requisite extensions appear in both extensionsUsed and extensionsRequired. There is no fallback COLOR_0 primitive. An unsupported conforming reader must decline the file. Neither this profile nor the file extension is a guarantee that a particular external product implements splat rendering.

| Source | Required extension / primitive kernel | Geometry |
| --- | --- | --- |
| 3DGS | [KHR_gaussian_splatting](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_gaussian_splatting/README.md), ellipse / perspective | Linear VEC3 scales, normalized XYZW rotation, linear opacity, RGB real SH coefficients |
| 2DGS | KHR_gaussian_splatting **and** GSW_gaussian_surfels, surfel / rayPlane | Linear VEC2 tangent scales, normalized XYZW rotation, linear opacity and the same SH representation. No normal-axis scale |

GSW_gaussian_surfels is a Workbench-defined extension, **not** a Khronos standard. Its object is nested under the KHR_gaussian_splatting object's extensions and contains version: 1. The two positive float32 components of GSW_gaussian_surfels:TANGENT_SCALE are the standard deviations in the disc's local X and Y directions. Its local normal is +Z. For each viewing ray, intersect the oriented plane, transform the hit to its tangent coordinates, divide by the tangent scales and evaluate exp(−(u²+v²)/2). Discard parallel and behind-camera intersections. This represents the [2DGS ray–splat formulation](https://surfsplatting.github.io/), not the ellipse kernel with a fabricated thickness. Required KHR-prefixed attributes are ROTATION, OPACITY and each SH_DEGREE_l_COEF_n, in addition to POSITION. Depth ordering is cameraDistance and reconstructed colors are display-referred sRGB/Rec.709, blended before color conversion.

The writer converts Y-up/metres and rotates the shape **and directional SH** once. A double-precision node translation carries the origin; local attributes are uncompressed float32. The working-copy reader reverses the basis into Z-up metres and restores native log scales, WXYZ rotations, opacity logits, and channel-major SH. It reads this single-primitive, translation-only, uncompressed profile; it is not a general glTF mesh/material/animation loader. Crop masks refer to original source records. Both directions stream; writing is atomic. No URI, image, sidecar, server or original PLY is needed to reopen either exported file.

### Working-copy checks

**简体中文。** 读取时先检查场景、扩展和属性布局。在写入工作副本的过程中，按 float32 核对 POSITION 每个分量的实际极值。比较发生在叠加节点平移和转换坐标轴之前。布局不受支持或位置范围不符时保留已有目标。集合发布前，在最后一次进度回调之后再次核对源文件大小和修改时间。

**English.** The reader checks the scene, extension declarations and referenced attribute layouts. It compares the streamed POSITION extrema with the declared min and max after float32 rounding, before node translation and axis conversion. Inconsistent bounds or unsupported layouts leave the existing destination intact. Collection export checks source sizes and modification times after the final progress callback, just before the directory rename.

**日本語。** シーン、拡張宣言、参照属性の配置を確認します。ノードの平行移動と座標軸変換の前に、POSITION の各成分の最小値と最大値を float32 に丸めた宣言値と照合します。範囲が一致しない場合や未対応の配置の場合、既存の出力先は変更されません。一括出力では、最後の進捗通知後、公開直前に元ファイルのサイズと更新時刻を確認します。

The [glTF buffer view rules](https://github.com/KhronosGroup/glTF/blob/main/specification/2.0/Specification.adoc#buffer-views) require an explicit stride for shared attribute views. Separate tightly packed views are supported. [Accessor bounds](https://github.com/KhronosGroup/glTF/blob/main/specification/2.0/Specification.adoc#accessor-bounds) are local to the accessor. Matching extrema cannot establish every point's identity. The source revision check cannot detect every same-size, same-timestamp change or guarantee a filesystem snapshot.

The writer's required-extension lists are unchanged. For compatibility, an incoming ellipse may omit extensionsRequired entirely. A supplementary COLOR_0 accessor is checked for layout and does not replace SH. A Workbench disc must still require both extensions. Application extras remain opaque. This is a focused working-copy reader, with no support for external resources or additional shape and filter contracts.

Core limits: traced metric scale required (arbitrary SfM units are not silently metres); SH degree 0–3, complete bands only; file length below 4 GiB. Directional SH combined with nonuniform scene scaling, extra antialiasing/quality filter contracts, unsupported bands and invalid numeric records are rejected rather than silently approximated. Use source-attribute PLY when this delivery format cannot represent the source.

Remote appearance checks render the source PLY, the actual GLB accessors, and the native reopened working copy from front, oblique and reverse cameras. The controls use centre points, DC-only color, and, separately for 2DGS, an incorrectly flattened 3D kernel. Synthetic inputs include cropped, overlapping, anisotropic rotated splats and third-degree SH. The reference images are numerical regression evidence, not product screenshots or promises of identical antialiasing in other renderers.
