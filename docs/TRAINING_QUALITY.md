# Controllable quality / 可控质量 / 調整可能な品質

## What is controlled

Quality is the default priority, not a promise that one preset fits every scene.
The existing preset, image resolution, iteration count, density settings and
explicit backend choices are controls. They are not a percentage of guaranteed
model quality. A faster experiment may deliberately choose a different setting;
its effective settings and measured differences must remain visible.

For 3DGS and 2DGS canonical cameras, `resolutionPolicy: preserve` accepts
the original size only. A manual scale or target width in the job or in a
direct call is rejected before creating or reusing a prepared dataset.

Native trainers save `quality-profile.json` alongside their own output. It
records dataset/optimization/pipeline settings, the performance policy, loaded
image dimensions and the observed renderer/loss. It is an execution record, not
an independent quality evaluation. Native full-state checkpoints also retain
this record. No original images or saved experiments are overwritten.

Training PSNR measures fit to a sampled training image. It is not a certificate
for unseen views, 2DGS surface accuracy or a mesh. A completed training task is
therefore not labelled quality-validated merely because its progress is100%.
The desktop monitor explicitly retains this distinction after completion.

### Training PSNR protocol

Both native trainers record `validation.psnr_protocol=pooled_channel_mse_peak_1`.
A progress sample uses the current training pair. At evaluation time each split
pools squared errors across all its evaluated channel samples before converting
to dB. L1 retains its per-view mean. Earlier channel or view averages in dB can
differ. The training subset keeps the original stride-five indices when unique
and fills repeated slots in input order, up to five distinct indices. Validation
and test keep their own views. Empty splits emit no score.

Spatial sizes must agree before the existing exposure crop. Finite values are
required before evaluation clamping. Grayscale targets can be shared across RGB.
For an exact match the sampled event carries `psnr=null` and
`psnr_reason=zero_mse`. The monitor clears the previous finite value. The
evaluation log can show positive infinity for a wholly exact split.

The paired-file tool verifies PNG chunk checksums through IEND on its owned
snapshot. Evidence naming `gsw-image-quality-v1` remains ineligible for an
independent pass even if its split and verification flag are edited. The tool
cannot authenticate arbitrary external provenance.

The training resource guard rejects empty Gaussian layouts, malformed Adam
moment pairs and gradient statistics that could broadcast to a square array.
Conflicting allocator counters receive zero cache credit. The desktop mesh
budget is independent. Source-bound batch plans and quality checkpoints may
require their original trainer version. Keep that version available for resume.

## Compare supplied measurements

`scripts/compare_training_quality.py` compares real baseline/candidate measurement
reports against an explicit user contract. It does not render, train, invent
measurements, or independently verify that a supplied view really was held out.
The measurement producer remains responsible for correct provenance and units.

Each report has version1, an explicit `identity` with `dataset_id`, `viewset_id`,
`resolution_id`, `mask_id` and `metric_protocol_id`, a `split` of `held_out`,
`training_fit` or `unverified`, and `metrics`. Optional `settings` records the effective choices.
All five identities and the split must match to compare numerical differences.
Use `none` for an explicit no-mask policy, not a missing field. The metric
protocol must specify units, cropping, color processing and aggregation.

The contract contains `version:1`, `required_domains` (`image`/`geometry`) and
`metrics`. Each requested metric can set `absolute_min`, `absolute_max` and/or
`max_regression`. PSNR and SSIM are higher-is-better; LPIPS, depth RMSE, normal
MAE and mesh distance are lower-is-better. Regression tolerance is user-defined;
there is no silent zero-tolerance rule or automatic reduction of quality.

Illustrative contract only—not a recommended universal threshold:

```json
{"version":1,"required_domains":["image"],"metrics":{"psnr":{"max_regression":0.1}}}
```

```text
python scripts/compare_training_quality.py --baseline baseline.json --candidate candidate.json --contract contract.json --output new-comparison.json
```

The output reports every metric's delta, thresholds, image/geometry status and
changed settings. Exit codes are0(pass),1(regressed),2(invalid),3(unverified),
4(not comparable). Existing report files are never overwritten. A pass applies
only to the selected measured domains and thresholds, not to all model quality.
Missing evidence/thresholds or training-only evidence cannot produce an overall
independent-validation pass. Image results alone cannot establish geometry.
Explicit zero-MSE PSNR uses a JSON object for positive infinity; NaN, bare
Infinity and booleans in numeric fields are rejected.

## Exact-semantics performance controls

Cross-step image prefetch, FP32 capacity storage and on-demand surfel normals
have separate desktop switches under the overall bounded-runtime switch.
They do not silently change resolution, SH degree, the clone/split/prune
algorithm or an active geometric loss. A local RNG copy predicts the next
camera; actual training sampling and checkpoint RNG remain authoritative.
Single-slot/budget/optional-prefetch allocation limits keep the ordinary upload
path. Capacity storage keeps bounded, zero-initialized spare backing; checkpoints
may include that bounded spare rather than attempting a full CUDA clone while
memory is constrained. Unsupported layouts retain the original storage path.

The pinned2DGS adapter skips only unrequested Python depth-derived surface
normal processing before the normal loss is active. It does not remove the
CUDA auxiliary maps or alter active distortion/depth/normal formulas. Unknown
external-renderer versions keep their original behavior. Optional FastGS and
low-precision algorithms have separate compatibility/quality gates; they are
not made default simply to win a timing comparison.

## Measure existing image pairs

The comparison window now has an explicit image-measurement entry. Choose
reference/render folders to pair exact filenames (including extension and case),
or use an advanced JSON manifest for different names and optional masks. Folder
pairing is nonrecursive, excludes hidden files and rejects links/missing pairs;
every reference must match. Refresh the pairs after changing folder contents.
The preview table shows at most512pairs, but the measurement processes all pairs.

This CPU-only producer accepts PNG/JPEG RGB8 images and optional grayscale8 masks.
It never starts a model renderer or trainer, resizes, registers, crops, removes
Gaussians or silently skips a failed view. Nonidentity EXIF orientation, alpha,
palette/16-bit PNG and mismatched sizes are rejected. Encoded RGB values are
divided by255 without ICC conversion or a claim that they are linear/sRGB
colorimetry. Mask values greater than zero select pixels; SSIM accepts only
complete11×11valid mask windows. At least one such window is required.

PSNR is computed from pooled valid-channel MSE, not an average of per-view dB.
SSIM uses normalized11×11Gaussian weights, sigma1.5, population covariance,
K1=.01/K2=.03, valid windows and a channel mean; the aggregate is weighted by
valid-window counts. This is a fixed evaluation protocol, not the training-loss
SSIM boundary convention. It is an independent implementation of the formulas in
[Wang et al.(2004)](https://ece.uwaterloo.ca/~z70wang/publications/ssim.pdf).

Example manifest; paths resolve against the original manifest's directory:

```json
{"version":1,"split":"unverified","views":[{"id":"view-001","reference":"reference/001.png","render":"renders/001.png","mask":"masks/001.png"}],"settings":{"backend":"2dgs","iteration":30000}}
```

Omit `mask` when not used. `split` may be `unverified` or explicitly
`training_fit`; paired images alone cannot prove `held_out`, which this producer
rejects. Existing externally produced held-out measurement reports remain
supported by the comparison tool, subject to their producer's provenance.

```text
python scripts/measure_image_quality.py --manifest pairs.json --output new-measurement.json
```

The report records every view's PSNR/SSIM/MSE, dimensions, effective counts and
source/render/mask hashes. Reference content, ordered view IDs, dimensions,
masks and the protocol define comparison identity; candidate pixels do not.
The protocol includes NumPy/Pillow and reported codec build versions. Use the
same CPU measurement runtime for comparable3DGS/2DGS/mesh-render experiments;
it need not be the training runtime. Decoder-version changes are not silently
treated as equivalent. The CLI's optional `--base-dir` preserves original path
resolution when a GUI snapshots the manifest.

Only explicit **Use as Baseline/Candidate** publishes a fresh application-owned
JSON and fills the comparison window. Closing the measurement window afterward
does not remove an adopted report. Reports live in the stable application
workspace base, outside disposable untitled-project children; they are not
automatically associated with an experiment or included in its backup. The
saved path is shown explicitly. Every adoption revalidates the original bytes;
an externally deleted/edited report is freshly republished without overwriting
the external change. Input hashing and decoding use the same bounded, owned
temporary snapshot, including during concurrent path replacement.
Cancel/close stops only its owned CPU helper;
no training or original file is modified. Independent validation remains
unverified, and no LPIPS/depth/normal/mesh accuracy is fabricated.

Resource limits are4096explicit pairs,64MiPixels per image,512MiB per file and
16MiB manifest/report. Tile computations bound additional numerical arrays;
the image decoder may still hold the decoded images. Exceeding a limit is an
explicit error, never automatic downsampling. The native helper has a10minute
timeout. CLI progress is JSONL on stderr; exit0=success,2=invalid/error,
3=cancelled. Existing output files are refused.

With `--output`, the measurement, manifest preparation and comparison commands
finish writing and syncing a temporary file in the destination directory before
publishing the JSON. A write or sync failure leaves the requested name free for
a retry. Cancellation observed before publication also discards the staged
measurement or manifest. A competing file is never replaced. Windows uses a
no-replace rename. On POSIX, choose a filesystem that supports hard links;
publication fails if a new link cannot be created. A later stdout error does
not remove an already published file.

### Review the measured set

Starting a folder measurement rechecks the full list of view IDs and paths,
including rows past the preview limit. If the list changes, use **Refresh Pairs**
and review it before starting again. This check covers membership and paths.
It cannot detect new bytes at an unchanged path before measurement. Ordinary
folder and version 1 JSON pairs keep their original identities and scores.
Their camera and pre-existing crop remain unverified.

Folder progress starts at zero with the confirmed pair count. Advanced JSON
shows a placeholder until the worker reports a total. Every valid pixel still
counts towards PSNR. A tile skips SSIM filtering only if it has no complete
valid 11×11 window, including windows crossing a tile boundary.

### Optional camera and crop declarations

Use **Advanced: JSON Pair Manifest** to check records from both sides of each
pair. Supply a `pairing` object on every view or omit it throughout. The
following example shows the extra field of a view with `id` equal to `front`.
Replace the hash placeholders with lowercase SHA-256 of the original file
bytes. Omit `mask_sha256` exactly when the view has no `mask`.

```json
{
  "pairing": {
    "reference": {
      "view_id": "front", "sha256": "<reference file digest>",
      "coordinate_frame": "canonical", "projection_model": "PINHOLE", "pixel_coordinates": "pixel_border",
      "width": 32, "height": 24, "crop_xywh": [8, 4, 16, 16],
      "K": [[20,0,16],[0,20,12],[0,0,1]],
      "c2w_opencv": [[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]]
    },
    "render": {
      "view_id": "front", "sha256": "<render file digest>",
      "coordinate_frame": "canonical", "projection_model": "PINHOLE", "pixel_coordinates": "pixel_border",
      "width": 32, "height": 24, "crop_xywh": [8, 4, 16, 16],
      "K": [[20,0,16],[0,20,12],[0,0,1]],
      "c2w_opencv": [[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]]
    },
    "mask_sha256": "<mask file digest>"
  }
}
```

Take the reference camera from the input record and the render camera from the
renderer's record. Use the same named coordinate frame and units. Supply the
full image dimensions and full-frame pixel-border intrinsics before cropping,
and row-major OpenCV camera-to-world poses. The integer crop gives left, top,
width and height in that image. Use `[0,0,width,height]` for full images. The
two crops must agree and fit inside their source images. Both decoded files
and any mask must already have the crop dimensions. No pixels are transformed.

The tool checks declared view IDs, poses, intrinsics, frame, dimensions and
crop for equality and checks file digests against the measured snapshots.
A mismatch fails the entire run. The shared declaration is saved under
`evidence.views[].frame`. This check cannot authenticate the renderer, infer
camera pose from pixels or certify a held-out split. Use `training_fit` for
training images and `unverified` for unknown provenance. The same CPU path
accepts paired images from 3DGS, 2DGS and other renderers.

#### Prepare an advanced manifest offline

Use a v1 draft with both independent camera records above. **Delete** the
digest fields you want computed. Empty strings and placeholders count as
supplied values and will fail validation. A missing split becomes
`unverified`. Record the source of an explicit `training_fit` declaration
in `settings.split_source` (a user note, never verified as proof). If either
camera is unknown, omit all `pairing` fields and use ordinary measurement.

This reproducible synthetic control uses the same known camera on purpose.
Run the Python example from the repository root. It creates a new directory
and stops if that directory already exists.

```python
import json
from pathlib import Path
from PIL import Image

root = Path("pair-control")
root.mkdir()
Image.new("RGB", (16, 16), (40, 60, 80)).save(root / "one.png")
Image.new("RGB", (16, 16), (42, 62, 82)).save(root / "out.png")
mask = Image.new("L", (16, 16), 255)
mask.paste(0, (0, 0, 16, 2))
mask.save(root / "mask.png")
camera = dict(view_id="sample", coordinate_frame="canonical", projection_model="PINHOLE",
              pixel_coordinates="pixel_border", width=32, height=24, crop_xywh=[8, 4, 16, 16],
              K=[[20,0,16],[0,20,12],[0,0,1]],
              c2w_opencv=[[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]])
view = dict(id="sample", reference="one.png", render="out.png", mask="mask.png",
            pairing=dict(reference=camera, render=camera))
draft = dict(version=1, settings=dict(split_source="synthetic control, no training log"), views=[view])
(root / "draft.json").write_text(json.dumps(draft), encoding="utf-8")
```

```text
python scripts/measure_image_quality.py --prepare-manifest --manifest pair-control/draft.json --output pair-control/pairs.json
python scripts/measure_image_quality.py --manifest pair-control/pairs.json --output pair-control/report.json
```

Preparation reads each missing digest from the entire named file, then
runs the full CPU evaluator before writing a new manifest. It never refreshes
a supplied hash. Relative paths are rebased if the output directory changes.
On Windows, a different drive or UNC share cannot use a relative path to the
source. In that case the prepared manifest records the absolute source paths
for the reference, render and mask. It does not copy the images. Check those
paths before sharing the file or moving it to another computer.
The second command rechecks the files and writes the report. Expect 224 valid
pixels, 24 SSIM windows, PSNR about 42.1102 dB and `held_out_verified: false`.
You can also open `pairs.json` with **Advanced: JSON Pair Manifest**.
A newly computed hash binds the selected bytes. It cannot identify a wrongly
chosen same-size image without prior evidence. Check each file and its own
camera record at the source. Never copy an input camera to fill a missing
renderer record.

The comparison uses `viewset_id` for cameras and `resolution_id` for crop and
dimensions. Changing a camera, crop, mask file or split, or comparing declared
and undeclared pairs, yields `not_comparable`. Rendered pixels may differ.
For complete Workbench image reports, the comparer rechecks the five identities,
sample counts and pooled scores against per-view evidence without opening the
original files. A 1e-10 absolute tolerance covers score reconstruction roundoff
only. User thresholds are unchanged. The comparison JSON includes
`baseline_image` and `candidate_image` with the sample counts, `camera_crop`
status and ordered `render_set_id` digest for each available image report.
These summaries omit local image paths and cannot authenticate edited reports.

## Numerical and recovery boundary

Execution optimizations preserve the data, objective and state semantics; they
do not promise bitwise CUDA trajectories or identical final quality. Aggressive
3DGS growth remains an open repeatability gate on both the older and current
runtime. A bounded frozen-cotangent investigation found a gradient divergence
in observed training, but four replays were stable; opaque saved context and
observer effects remain unresolved. This is not a proven atomic-reduction cause
or a completed stability fix. No density threshold, random sequence or quality
assertion was changed to make that gate pass.

Opt-in CUDA acceptance now retains failed synthetic fixtures, child commands,
logs and `acceptance-status.json` under `.planning/checkpoint-test-evidence`.
`GSW_CHECKPOINT_TEST_EVIDENCE_ROOT` selects a writable evidence location and
also retains successful fixtures. It does not resume an original experiment.

## 中文

使用 `--output` 时，画质实测、清单准备和质量对比命令先在目标目录完成临时文件的写入与同步，再生成最终 JSON。
写入或同步失败时可用原文件名重试。实测或准备清单时，如果在发布前检测到取消，也会放弃本次输出。
不会覆盖其他程序抢先创建的同名文件。Windows 使用不覆盖的重命名，POSIX 需要目标文件系统支持硬链接。
文件生成后，标准输出失败不会删除已生成的文件。

使用标准相机数据时，3DGS 和 2DGS 的 `resolutionPolicy: preserve` 都要求保留原始分辨率。
任务或调用参数中另外指定缩放倍数或目标宽度时，会在生成或复用数据集之前报错。
在 Windows 上跨盘或跨共享目录生成画质清单会记录绝对路径，不复制图像。对外分享前请检查路径。

两个训练后端按通道样本的均方误差计算 PSNR，进度使用当前训练图，分组评估先汇总
整组误差再转为 dB。训练子集最多取五个不同的索引，空组不报分。新旧 dB 口径可能不同。
零误差时清除旧数字。损坏分块或校验失败的 PNG 会被拒绝。仅更改配对图的来源标记
不能取得独立验证通过。训练增密检查异常布局，计数矛盾时取消缓存折抵。桌面网格预算
独立。固定源码版本的批次和质量计划续训可能需要原来的训练器。

默认质量优先，但允许显式调整速度与质量的取舍。预设、分辨率、迭代数、增密参数和
后端选择是控制项，不是可保证的“质量百分比”。每个实验保存生效配置与图像尺寸；
训练完成、训练PSNR上升，都不等于独立验证或网格几何精度已经达标。

质量对照按相同数据、视图、分辨率、遮罩和指标协议比较，显示逐指标变化与配置差异。
容差由用户明确设定；缺少指标、阈值或独立验证时标为未验证，条件不一致时不可比较。
图像质量与几何质量分开判定；没有几何参考或测量，不能声称2DGS/网格精度合格。
本工具只比较输入的实测报告，不自动生成测量，也不自动证明留出集来源。

三个执行优化开关可分别关闭，不擅自降低照片分辨率、SH阶数或改变增密算法；活跃的
几何损失保持不变。不支持的优化器/外部光栅化版本保留原路径。低精度等可能改变结果
的方案必须是明确选择，并另做质量对照，不冒充无损优化。

图像实测入口在 CPU 上直接计算已有参考图／渲染图的逐视图与汇总 PSNR、SSIM。
可以按同名文件夹完整配对，也可使用高级 JSON 清单；不会自动缩图、配准、裁边或
过滤模型。参考图必须全部匹配，目录变化后可刷新配对；表格仅展示前512项，实测
仍处理全部。只支持 PNG/JPEG RGB8 与可选灰度8位遮罩，拒绝尺寸不符、alpha、
16位／调色板 PNG 和非正向 EXIF。编码 RGB 值直接除以255，不转换 ICC 色彩。
遮罩非零像素有效；SSIM 只使用完整有效的11×11窗口。
文件夹实测从零开始显示已确认的配对总数，高级清单等待辅助进程回报总数。
仅在计入跨块窗口后仍无完整有效窗口时，才跳过该块的 SSIM 滤波。

PSNR 来自全部有效通道的池化 MSE；SSIM 使用11×11、sigma1.5的归一高斯权重、
总体协方差与有效窗口加权汇总，不等同于训练损失的边界约定。报告保留每幅图的
指标、尺寸、有效数量与输入哈希。协议含测量依赖与编解码构建版本，跨3DGS、2DGS
和网格渲染图对照时应使用同一 CPU 测量环境，不要求训练环境相同。

没有留出集证明时明确保持“未验证”，不能仅勾选选项就变成独立验证。只有主动
选择“用作基准／候选”才保存全新报告并填入对照，关闭子窗口后已采用的报告仍在。
取消不影响训练或原图；不会补造 LPIPS 或几何精度。资源超限会明确报错，不自动降级。
已采用报告放在应用长期工作区基目录，独立于未命名工程的临时子目录；不自动绑定
实验或纳入工程备份，界面显示实际路径。重复采用会核验原始字节，外部修改或删除后
另存全新报告，不覆盖外部更改。输入哈希与解码来自同一份有界只读快照，避免并发
路径替换导致测量内容与哈希不一致。
这些执行优化不保证 CUDA 逐步位级一致；极端3DGS增密的重复一致性仍未通过，
已保留诊断证据，没有改变原增密算法或放宽断言。续训验收失败的合成样本与子进程
日志现在自动保留，原工程、照片和优化器检查点不受影响。

## 日本語

`--output` を指定した画質測定、マニフェスト作成、品質比較では、出力先で一時ファイルの書き込みと同期を終えてから JSON を確定します。
書き込みや同期の失敗後は同じ名前で再試行できます。測定とマニフェスト作成では確定前にキャンセルを検出すると出力を破棄します。
他の処理が先に作成したファイルは上書きしません。Windows では上書きしない名前変更を使い、POSIX ではハードリンクに対応する出力先が必要です。
確定後に標準出力が失敗してもファイルは削除しません。

標準カメラデータを使う場合、3DGS と 2DGS の `resolutionPolicy: preserve` は元の解像度を維持します。
ジョブまたは呼び出し側で倍率や目標幅も指定すると、データセットの作成・再利用前にエラーになります。
Windows で別ドライブや別の共有先に画質評価リストを作ると、画像は複製せず絶対パスを記録します。共有前にパスを確認してください。

両方式ともチャネル全体の平均二乗誤差から PSNR を計算します。進捗は現在の学習画像を
用い、分割別の評価では全サンプルの誤差を集計してから dB に変換します。学習側は最大
5 件の異なるインデックスを選び、空の集合には点数を付けません。従来の dB 値と差が生じる
場合があります。誤差ゼロで前の数値を消去します。チャンク欠損や検査エラーのある PNG を
拒否し、ペア画像のフラグ変更だけでは独立検証になりません。高密度化前に形状を確認し、
不整合なメモリ統計にはキャッシュ分を加算しません。メッシュ予算とは独立しています。
固定済みバッチや品質プランの再開には元の学習プログラムが必要な場合があります。

既定では品質を優先しますが、速度と品質のトレードオフは明示的に調整できます。
プリセット、解像度、反復回数、高密度化設定、バックエンドは制御項目であり、
保証された「品質の百分率」ではありません。実験ごとに有効な設定と画像寸法を
保存します。学習完了や学習PSNRの上昇だけでは、独立検証や幾何精度を保証しません。

品質比較はデータ、ビュー、解像度、マスク、指標プロトコルが一致する場合に行い、
各指標の差と設定変更を示します。許容差はユーザーが設定します。証拠・しきい値・
独立検証が不足すれば未検証、比較条件が異なれば比較不能です。画像品質と幾何品質は
別に判定し、幾何参照や測定がない場合はメッシュ精度の合格を示しません。
このツールは入力された実測レポートを比較するだけで、測定や検証分割の証明は行いません。

3つの実行最適化は個別に無効化できます。解像度、SH次数、高密度化アルゴリズムや
有効な幾何損失を無断で変更しません。未対応の最適化器や外部描画版は元の処理を
保持します。低精度など結果を変え得る方式は明示的に選び、別の品質比較を必要とします。

画像測定は既存の参照画像／描画画像について、各ビューと集計のPSNR・SSIMをCPUで
計算します。同名ファイルのフォルダー、または詳細JSONリストで対応を指定します。
全参照画像の対応を要求し、内容変更後は更新できます。表の表示は512件までですが、
測定は全件が対象です。リサイズ、位置合わせ、切り抜き、モデルの間引きはしません。
PNG/JPEGのRGB8と任意のグレースケール8ビットマスクのみを扱い、寸法不一致、alpha、
16ビット／パレットPNG、非正方向EXIFは拒否します。符号化RGBを255で割り、ICC変換は
しません。マスクは非ゼロが有効で、SSIMは11×11全域が有効な窓のみを使用します。
フォルダー測定では開始時から確認済みの総ペア数を表示します。詳細 JSON の総数は
補助プロセスの通知を待って表示します。タイル境界をまたぐ窓も含めて全域が有効な
窓がない場合のみ、そのタイルの SSIM フィルタ処理を省きます。

PSNRは有効チャンネルのプールMSE、SSIMは11×11・sigma1.5の正規化ガウス重み、
母共分散と有効窓数による集計です。学習損失の境界処理と同一ではありません。
報告にはビュー別指標、寸法、有効数、入力ハッシュを保存します。測定依存関係と
コーデックのビルド版もプロトコルに含めます。3DGS・2DGS・メッシュ描画の比較には
同じCPU測定環境を使い、学習環境を統一する必要はありません。

ホールドアウトの根拠がなければ未検証のままです。明示的に基準／候補として採用
した時だけ新しい報告を保存し、子ウィンドウ終了後も保持します。キャンセルは
学習や元画像に影響せず、LPIPSや幾何精度を生成したことにはしません。資源上限は
エラーとして示し、自動で品質を下げません。
採用した報告はアプリの永続作業領域の基底に保存し、未保存プロジェクトの一時
サブフォルダーとは分離します。実験やプロジェクトバックアップへの自動登録は
せず、保存先を表示します。再採用前に元バイト列を確認し、外部編集・削除後は
新しい報告を作り、外部変更を上書きしません。ハッシュと復号は同じ上限付きの
読み取り専用スナップショットを使い、同時パス置換による内容の食い違いを防ぎます。
実行最適化はCUDAのビット単位の軌跡
一致を保証せず、極端な3DGS高密度化の再現性は未合格です。密度アルゴリズムや
合格条件は変更せず、失敗した合成再開テストの入力・子プロセスログを保持します。
