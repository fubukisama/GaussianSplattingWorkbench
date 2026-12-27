# 通用已知相机重建：初始化、深度点云与独立评价

本文说明原生桌面工作流对应的实际 worker 接口，不是模型精度、训练效果或安装验收证明。功能实现、CPU 合同测试、真实 CUDA 数学探针、实际训练与完整续训、独立几何评价、原生界面与安装验证是不同的验收层；不能以预览正常替代后几项。

这条链路保持已知相机的 `pose_policy=locked`，不重跑 SfM、不重新求解相机、不把 3DGS 训练替换为 2DGS。当前几何成果是**非融合的深度点云**：`fusion=none`、`appearance_proxy_not_material_boundary`。它不是三角网格，也不保证反光、透明或遮挡区域的物理材料边界。

## 1. 坐标、单位与数据隔离

所有相似变换采用正尺度、正规旋转：`p_out = s * R * p_in + t`。定义：

- `S = source_to_canonical`：来源坐标到规范坐标，保留尺度来源、约束、独立检核和可逆变换。
- `N = canonical_to_training`：规范坐标到训练数值坐标。数值归一化不等于新的物理尺度测量。
- `p_training = N(S(p_source))`；输出规范坐标用 `N^-1`，输出来源坐标用 `S^-1 ∘ N^-1`。每个变换只应用一次，应用状态、逆变换与原链均保留。

| 坐标框架 | 数值与物理单位 | 深度长度换算到该输出框架 |
| --- | --- | --- |
| `source` | 来源单位；已知时 `meters_per_unit` 为来源坐标每单位的米数 | `1 / (S.s * N.s)` |
| `canonical` | 有有效物理尺度时为米；否则仍为未知单位 | `1 / N.s` |
| `training` | 训练数值单位；已知物理尺度时每单位为 `1 / N.s` 米 | `1` |

`meters_per_unit=null` 就是未知，不能默认成 1 米。已声明或约束求得的尺度不等于经过独立验证的模型精度。`scale_status`、证据、数据身份和 `frame_id` 必须随成果保存。世界原点平移不改变相机 Z 的长度单位；深度阈值只按尺度比换算，不把平移加到深度值上。

相机使用完整逐视图内参 `K`、稳定 `view_id`、图像尺寸及 OpenCV 相机坐标约定。像素边界坐标下，反投影使用 `(u + 0.5, v + 0.5)`，而不是用对称 FoV 猜测主点。训练缩放后的 `training_K` 和实际执行的 float32 W2C／投影矩阵与原始双精度位姿分别记录。

`train`、`val`、`test` 划分属于数据身份。优化输入只能来自 `train`；本深度提取实现也只枚举 `train`，不解码源照片像素，不使用留出集或参考几何进行初始化、优化或融合。身份校验可以对所有图像做字节哈希及文件头尺寸检查；这不等于把测试图作为训练输入。另行进行的留出图像评价不能回灌本流程。

## 2. 环境与命令约定

以下为 PowerShell 示例，命令不会因阅读本文自动执行。先将路径、真实 64 字符十六进制身份值和场景参数替换为当前工程的值。所有新报告、版本和输出目录都应放在独立的 D 盘工作区，不能覆盖原照片、原工程、已有模型或检查点。

```powershell
$Repo = "D:/path/to/GSW-source"
$CpuPython = "D:/Apps/GSW/runtime/envs/gsw_native/python.exe"
$Gs3Python = "D:/Apps/GSW/runtime/envs/gaussian_splatting/python.exe"
$Gs2Python = "D:/Apps/GSW/runtime/envs/two_dgs/python.exe"
Set-Location $Repo
```

解释器位置是示例，以原生设置／运行时配置为准。CPU 工具需要 NumPy、Pillow、plyfile 等现有 worker 依赖；提取必须使用相应后端的现有 CUDA 环境，不能用 CPU Python 冒充真实光栅化。不要为运行示例盲目升级 Torch、CUDA 或安装整套第三方工程。

3DGS 使用通过来源／二进制证明校验的 full-K rasterizer；必要时由运行时配置设置 `GSW_CAMERA_RASTERIZER_ROOT`。2DGS 使用配置的官方来源目录 `GSW_TWO_DGS_SOURCE`／`TWO_DGS_DIR`。提取时 Python、Torch、CUDA、rasterizer wrapper／binary 及 3DGS proof 身份必须匹配实际训练合同。

所有 JSON 文件保存为 UTF-8。三个几何／比较 CLI 的机器输出固定为 UTF-8，不依赖 Windows cp932。`cancel` 加换行通过所属子进程 stdin 请求取消；保持输入管道打开不会阻止正常完成。不要用关闭终端或结束其他训练进程替代取消。

## 3. 检查并保存可复用初始化

入口：

```powershell
& $CpuPython -B native/worker/initialization.py `
  --operation inspect --dataset D:/GSW-work/dataset `
  --request D:/GSW-work/init-request.json --report D:/GSW-work/init-inspect.json
```

`init-request.json` 的随机初始化示例：

```json
{
  "schema": "gsw.initialization_request/1",
  "input_data_identity": "<current-dataset-data_identity-64hex>",
  "backend": "3dgs",
  "resolution": 1,
  "initialization": {
    "kind": "random",
    "frame": "source",
    "bounds": [[-1, -1, 1], [1, 1, 3]],
    "count": 10000,
    "seed": 7,
    "priors": []
  }
}
```

这里的包围盒只是字段示例，**不是任意对象的通用有效范围**。必须根据明确的来源坐标与实际可见范围编辑并检查。随机点先在声明的盒中采样，再变换到规范坐标；显示用规范 AABB 不替代原采样体积。输入框架支持 `source`／`canonical`，不把训练归一化坐标伪装为来源坐标。点数范围为 4～10,000,000，随机种子是 uint32。

`inspect` 只运行 CPU 几何诊断。`gsw.initialization_report/1` 包括实际规范 float64 点身份 `point_sha256`、数量、声明／规范／训练包围范围、变换、训练相机覆盖、内核裁剪约定、假设和错误。缺少随机盒时为 `needs_input`；全部点被某训练相机近裁剪或像幅排除时不能当作 `ready`。稀疏的显示预览不替代完整点集覆盖计算，也不证明表面或物体范围正确。

可选 `--operation suggest` 接受显式 `suggestion`：

- `method="optical_axis_convergence"`，可指定训练 `view_ids` 和 `half_extents`。需要充分秩及正向射线支持；平行、退化或交汇在相机后方时不猜物体位置。
- `method="user_depth_interval"` 使用明确的用户深度区间。它是可编辑的假设，不是从照片恢复的真实表面深度。

建议不会自动采用。光轴交汇残差、相机轨迹范围和可见性均不是模型精度。提供的外部点云／SfM 初始点必须保持 `external_point_cloud`／`sfm_sparse` 来源、相对路径、哈希及先验声明；不能将评价／真值几何标成无先验随机初始化。`ground_truth`、`evaluation_geometry`、`test_geometry` 先验不允许进入这条无评价反馈的初始化接口。

检查通过且用户确认后，创建全新数据版本：

```powershell
& $CpuPython -B native/worker/initialization.py `
  --operation create-version --dataset D:/GSW-work/dataset `
  --expected-identity <current-dataset-data_identity-64hex> `
  --request D:/GSW-work/init-request.json --report D:/GSW-work/init-created.json `
  --output-directory D:/GSW-work/dataset-init-v1
```

新版本复制已验证的关联字节，保存原 manifest、请求／报告哈希、谱系及实际规范 float64 NPZ 初始化产物。生成的随机点文件仍是随机配方的物化结果，不因存在 NPZ 就变成“外部几何先验”。保存重用时重放配方和哈希，不只信任 JSON 中的状态。原数据和旧模型不被改写；原生采用新版本是明确操作。

## 4. 使用新版本实际训练

初始化检查不启动训练。下面的显式 worker 配置演示已知相机锁定路径：

```json
{
  "task": "training",
  "repositoryRoot": "D:/path/to/GSW-source",
  "datasetPath": "D:/GSW-work/dataset-init-v1",
  "cameraDatasetPath": "D:/GSW-work/dataset-init-v1/camera_dataset.json",
  "cameraDatasetIdentity": "<new-dataset-data_identity-64hex>",
  "posePolicy": "locked",
  "runColmap": false,
  "resolutionPolicy": "preserve",
  "backend": "3dgs",
  "quality": "quick",
  "trainingSeed": 42,
  "trainOptions": {"iterations": 1000, "resolution": 1},
  "nativeCheckpoint": true,
  "outputRoot": "D:/GSW-work/output",
  "outputScene": "condition-a",
  "jobStore": "D:/GSW-work/jobs",
  "overwrite": false
}
```

```powershell
& $CpuPython -B native/worker/gsw_worker.py --task training --config D:/GSW-work/train-a.json
```

该命令确实会启动对应后端训练；1000 次迭代只是最小配置示例，不代表质量达标。2DGS 使用另一份配置，将 `backend` 改为 `2dgs` 并使用独立 `outputScene`，不能复用同一结果目录或跨后端恢复状态。初始化诊断的后端／分辨率应与实际任务一致。显式锁定与 `runColmap=true` 冲突时拒绝，而不是悄悄重新求解相机。

实际模型目录保存 `training-camera-contract.json`、已执行的相机矩阵、初始化身份以及选定迭代的 `point_cloud.camera-scale.json`。完整续训须有匹配的原生 Adam／随机数／密度控制等状态，并通过数据、相机、尺度、种子和后端身份检查；对应入口为原配置加 `--resume-training`。复制 PLY、显示预览或重新跑一个阶段都不是完整优化器续训。

## 5. 实际 3DGS／2DGS 深度点云提取

`geometry-request.json`：

```json
{
  "schema": "gsw.gs_geometry_request/1",
  "model_directory": "D:/GSW-work/output/condition-a",
  "dataset_path": "D:/GSW-work/dataset-init-v1",
  "iteration": 1000,
  "output_directory": "D:/GSW-work/geometry-a",
  "coordinate_mode": "canonical",
  "alpha_threshold": 0.5,
  "depth_range": {"min": 0.2, "max": 10, "frame": "training"},
  "pixel_stride": 1,
  "max_points": 50000000,
  "memory_budget_mb": 512
}
```

```powershell
# 3DGS 模型：使用其实际训练 Python／内核环境。
& $Gs3Python -B native/worker/gs_geometry.py `
  --config D:/GSW-work/geometry-request.json --report D:/GSW-work/geometry-a-receipt.json
# 2DGS 模型应使用 $Gs2Python 和独立 request/output/report，不转换训练类型。
```

`output_directory` 和 receipt 必须为不存在的新目标，父目录已存在，并位于源模型／数据集之外。`dataset_path` 必须显式给出并与训练合同匹配，不根据附近文件夹猜测数据集。源 PLY、sidecar、prepared dataset、相机／划分／初始化身份和实际后端身份全部重验；不实例化会改写训练目录的上游 `Scene`。

### 两种深度定义

- **3DGS**：直接调用真实 rasterizer，黑背景下用预计算特征 `[1, z_view, 0]` 获得 `A=Σw_i`、`S=Σ(w_i*z_i)`，再求 `Z=S/A`。定义为 `expected_camera_z_gaussian_center_attribute_alpha_compositing`。这是 EWA alpha 合成的中心属性预期 Z，通过每个像素射线反投影成密集点，不是直接把 Gaussian 均值导出当表面。不会误用 stock 的未归一化逆深度矩，也不经过 RGB `[0,1]` clamp。初期提取明确固定 `antialiasing=false`，不是猜测训练设置。
- **2DGS**：真实 surfel rasterizer 的 `allmap[0]/allmap[1]`，定义为 `expected_camera_z_surfel_ray_intersection_alpha_compositing`。不是自动混用 median depth，也不把 3DGS 模型转训成 2DGS。

两者均为 **camera-Z**，不是沿单位射线的欧氏距离。mask 要求有限、正深度、有限有效 alpha、明确 alpha 阈值和深度区间；无效深度值为 0。alpha 是合成不透明度，不是物理正确性的概率。反射／透明／低覆盖处可能缺失或偏移，不自动补洞。

`depth_range.frame` 可为 `source`／`canonical`／`training`；省略时采用并记录实际训练 clipping。显式区间按一次尺度换算后与训练 clipping 相交，超出或不相交不能悄悄改内核近裁剪。stock 3DGS 中心裁剪约为 `z<=0.2` 训练单位；2DGS 有中心／逐像素近裁剪及用于失真项的 near/far 常量。仅修改投影矩阵的 znear 不等于修改实际内核裁剪行为。

`pixel_stride` 是显式质量／资源选择；默认 1。默认 `max_points=50,000,000`、`memory_budget_mb=512`，CPU 预算用于单视图暂存与分块反投影，不是显存预留承诺。预算不足会报错，不自动增大步长、降低分辨率、抬高 alpha 阈值或删已有模型。

### 固定产物根，不把 receipt 当 manifest

```text
geometry-a/
  manifest.json                   # gsw.gs_geometry/1，唯一相对路径根
  point_cloud.ply                 # float64 XYZ；非 Gaussian PLY、无 face
  point_cloud.camera-scale.json   # gsw.coordinate_export/1
  views/v000000/{depth,mask,alpha}.npy
  views/v000001/{depth,mask,alpha}.npy
```

`manifest.json` 记录视图、完整 K、实际执行矩阵、深度定义、mask、NPY 哈希、原始训练 camera-Z 单位及输出比率、数据／模型／配置／源码身份、完整尺度链和原训练合同。`geometry.coordinate_sidecar` 绑定实际坐标 sidecar 路径与 SHA。PLY 已应用 `training_to_output`；sidecar 使原生端按真实框架／单位读取，不能再重复应用变换。

`--report` 和 stdout 是小型 `gsw.gs_geometry_report/1` receipt，包含 `manifestPath`、`geometryPath`、summary；几何相对路径只能相对 **manifest 所在目录** 解析，不能相对 receipt。失败／取消可保留本次已完成视图的深度证据，但 `geometry=null`，不宣称完整点云成功；旧成果始终保留。重试使用新输出目录，不声称阶段重跑是优化器恢复。

原生作业仍使用 `task="mesh"` 容器，但 `mode="gs_depth"` 输出明确为 `kind="depth_point_cloud"`，返回 `geometryPath`／`manifestPath`，不是 `meshPath`。`cameraDatasetPath` 必须显式传入；`meshOptions` 映射为上述 snake_case 提取参数，不接受旧 TSDF／贴图参数。

原生对话框默认 `training`，CLI 默认 `canonical`。任务完成后，主窗口对 `canonical` 和 `source` 深度成果只作登记。另行载入时，已通过原生检查的同源层可由 `sceneDisplayMapping` 组合完整坐标链。显示映射和手工图层变换分开，重复填写旋转、平移或尺度会错位。其他来源的显示单位换算不能证明配准。

### 5.1 可选命令行原型 · 按指定参考层生成对照工程

只接受两份原始 `gsw.gs_geometry/1` 深度点云，均为工作台生成的纯 XYZ 双精度 PLY。两份成果必须具有同一训练合同、输入身份、后端、模型和迭代，且当前框架不同。只开放明确的 `source_declared` 和 `m`、`cm`、`mm`。可以用同一模型不同采样步长的成果。参考层只指定框架，来源层保留自身点序和点数。两个后端各自支持，不能跨训练合同配对。

先按第 2 节设置源码目录和 CPU Python。将两条路径替换成各自的 `manifest.json` 绝对路径。保持原始 PLY、同名坐标 sidecar 和清单在一起。目标须与参考清单的 `frame` 一致。

```powershell
$Pair = @("--layer", "D:/GSW-work/source-depth/manifest.json",
          "--reference", "D:/GSW-work/training-depth/manifest.json",
          "--target-frame", "training")
& $CpuPython -B scripts/compare_depth_frames.py @Pair
```

上一步只读。先核对 `plan.layer` 和 `plan.reference` 的 `frame_id`、单位、每单位米数、点数与哈希，再核对尺度证据、S、N、实际 `transform` 及首点的目标值 `first_mapped_xyz`。两个首点可能来自不同像素。数值约定为列向量 `p' = s R p + t`，平移以目标单位计。令 `F_source=S`、`F_canonical=I`、`F_training=N⁻¹`，本次只执行 `F_target⁻¹ ∘ F_layer`。提取时已经执行的变换不会重放。

确认后将摘要填入以下命令，并指定尚不存在的目录。若计划变化，停止并重新核对。请在有足够内存和空间存放点云副本及导出暂存的工作盘操作。

```powershell
$Reviewed = "<plan_sha256>"
& $CpuPython -B scripts/compare_depth_frames.py @Pair --apply $Reviewed --output-directory "D:/GSW-work/compare-a"
```

用工作台打开新目录内的 `comparison.gsw.json`，与 `comparison.files` 一起保留，或另存为单文件 `.gsw`。参考层排首位且为活动层。显示转换副本 `mapped-*`，原始副本 `original-*` 隐藏。可隐藏转换层、显示原始层，不用反算点坐标。两层的后续编辑独立。记录见 `comparison.files/application.json`。v3 导出器还写入匹配副本的相机文件，原始模型、相机、训练参数和已打开的工程不变。

若需完全不含转换层的工程，保留两份原始成果，在另一新目录重建原始两层。此命令不会撤销或合并其他工程中的后续编辑，也不接管窗口的撤销栈。

```powershell
& $CpuPython -B scripts/compare_depth_frames.py @Pair --restore-original $Reviewed --output-directory "D:/GSW-work/original-a"
```

失败时查看 JSON 的 `code`。例如 `depth_pair_different_data` 表示输入身份不同，`depth_pair_wrong_target` 表示参考框架不符，`depth_pair_plan_changed` 表示预览后输入已变。`camera_scale_export_invalid_geometry_provenance` 也可能由大坐标原点的重复求逆舍入引起，请保留原件。工具只核对现有成果的内容与内部记录，不回访训练目录、不做 ICP、不根据外观推定单位或精度。未知单位、缺证据、非原始成果、高斯模型、网格均不开放。

**English** — Preview two original XYZ depth products from the same training contract. Review the frame IDs, units, transform and digest before using `--apply` in a new directory. Open `comparison.gsw.json`. Hide the mapped layer and show the original, or use `--restore-original` to create a separate unconverted pair. No automatic registration or accuracy certification.

**日本語** — 同じ学習契約に基づく二つの元の XYZ 深度点群をプレビューします。座標系 ID、単位、変換とハッシュを確認してから、新規フォルダーに `--apply` で保存し、`comparison.gsw.json` を開きます。変換後のレイヤーを隠して元のレイヤーに戻すか、`--restore-original` で元の二層を別に保存できます。自動位置合わせや精度認証は行いません。

### 5.2 桌面入口 · 工作流 → 比较深度点云…

桌面对话框复用 5.1 的命令和限制。需要工作台后端包含 `scripts/compare_depth_frames.py`，已配置的 Python 需能导入 NumPy、Pillow 和 plyfile。

1. 在来源和参考栏分别选择原始的 `manifest.json`。手动选择参考层所在的目标框架。打开对话框或切换语言不会启动 Python。
2. 点击**只读预览**。核对两个提取状态、点数、单位、旋转、尺度、平移及来源首点。下方的原始计划包含身份、证据、S、N 和摘要。不同采样的首点无需对应。输入或目标变化会撤销预览与确认。
3. 选择当前工程和两份成果目录以外的保存位置。检查自动生成的全新子目录，勾选确认框，再点击**创建独立比较工程**。程序向同一命令传入预览摘要，写入前再次核对原件。更换位置会取消勾选。读取中可取消，写入时请等待验证、提交或清理完成。
4. 成功后可点击**打开所在文件夹**，按需在工作台打开 `comparison.gsw.json`，保留相邻的 `comparison.files`。不会自动切换当前工程。若结果未获确认，先检查显示的目录。

新工程以参考层为活动层，保留隐藏的原始来源层。切换可见性即可对照原件。视口已有的同源显示映射可能让原件看起来仍重叠，请勿再次套用图层变换。已打开工程的裁剪与撤销记录留在原处。预览和写入均不修改高斯模型、源相机或训练设置。

**English** — Choose **Workflow → Compare depth point clouds…**, select both original manifests and the reference frame, then request a read-only preview. Review the recorded transform, choose a location outside the project and both products, confirm and create a separate project. Open the new file manually. You can cancel a preview. Wait for an approved save to finish.

**日本語** — **ワークフロー → 深度点群の比較…** で元のマニフェストを 2 つ選び、参照座標系を指定して読み取り専用プレビューを実行します。変換を確認し、現在のプロジェクトと両入力の外に保存先を選択してから、確認欄にチェックを入れて独立したプロジェクトを作成します。新しいファイルは手動で開きます。プレビューは中止できます。保存開始後は完了までお待ちください。

## 6. 独立几何评价

`evaluation-request.json` 示例：

```json
{
  "schema": "gsw.geometry_evaluation_request/1",
  "evaluation_frame": {"id": "survey", "unit": "m"},
  "candidate": {
    "manifest_path": "D:/GSW-work/geometry-a/manifest.json",
    "to_evaluation": {
      "s": 1, "R": [[1,0,0],[0,1,0],[0,0,1]], "t": [0,0,0],
      "input_frame": "<exact-geometry.frame_id-from-manifest>", "output_frame": "survey"
    }
  },
  "reference": {
    "path": "D:/GSW-work/independent-reference.ply", "kind": "mesh",
    "sha256": "<actual-reference-file-sha256-64hex>",
    "frame": "survey", "unit": "m",
    "to_evaluation": {
      "s": 1, "R": [[1,0,0],[0,1,0],[0,0,1]], "t": [0,0,0],
      "input_frame": "survey", "output_frame": "survey"
    },
    "provenance": {"role": "independent_reference", "source": "<reference-origin-and-separation-from-model>"}
  },
  "sampling": {"count": 10000, "seed": 19},
  "coverage_threshold": 0.02,
  "quantiles": [0, 0.5, 0.9, 0.95, 0.99, 1],
  "dimensions": [{"id": "known-x-feature", "kind": "axis_extent", "axis": [1,0,0]}]
}
```

```powershell
& $CpuPython -B native/worker/geometry_evaluation.py `
  --config D:/GSW-work/evaluation-request.json --output-directory D:/GSW-work/evaluation-a
```

只有在已知框架确实相同时才能使用示例单位变换。**不自动配准或猜单位**。`to_evaluation.s` 是完整的输入到评价框架数值尺度，必须已经包含单位换算；例如毫米坐标到米框架应明确使用 `s=0.001`，不会再自动乘一次。平移 `t` 用输出评价单位。报告分别保留声明的单位换算比和 `scale_relative_to_unit_conversion`，避免把人为缩放隐藏成原始尺度准确。

候选可用 `manifest_path`、普通 XYZ PLY／三角 PLY，或显式有限 `plane_patch`；描述符类型互斥。raw Gaussian PLY 不被当作表面。面索引必须是整数，显式 `kind` 必须匹配实际数据。候选和参考选同一文件或其文件系统别名时拒绝。`independent_reference` **只是用户来源声明，不等于软件已鉴定参考真实性或完整独立性**；报告记录这一边界，不签发物理精度证书。

评价保留：

- 候选→参考、参考→候选的距离与均值、中位数、RMSE、分位数；距离样本和查询点保存为 `distances.npz` 并绑定 SHA。
- 参考采样中距离有限且小于或等于阈值的覆盖数、缺失数、覆盖率；单向误差很小不能掩盖缺面。空重建、ROI 无查询、非有限距离分别计数，不能写成零误差。
- 显式轴向 feature extent 的原尺度有符号／绝对／相对偏差。此功能量测用户定义的输入点／网格顶点范围，不自动识别物理对象尺寸；分位范围也必须明确保存。

网格按三角面积均匀重心采样；点云为全部点或固定种子的无放回抽样。有限解析平面可指定 `sampling.reference_grid_shape` 进行单元中心采样，其乘积必须等于 count。可选 ROI 是评价框架下的闭合 AABB，只筛选查询样本，**不裁掉目标几何或隐藏 ROI 内缺失面**；ROI 前后计数均保留。

点目标优先用 SciPy `cKDTree` 精确最近点，未安装时用有界 NumPy 实现。点云最近点距离和覆盖率依赖采样密度，不能证明连续表面完整。三角目标计算 float64 点到实际三角表面的无符号距离。默认 `--mesh-search numpy` 保留分块穷举和原报告。每个方向的 NumPy 穷举限制为 `查询数 × 目标数 <= 200,000,000`。输入顶点和请求采样上限仍为 10,000,000 和 1,000,000。

桌面端可从 **工作流 → 质量对照… → 独立几何评价…** 打开。英文入口为 **Workflow → Compare Quality… → Evaluate Geometry…**，日文为 **ワークフロー → 品質を比較… → 形状を独立評価…**。

1. 选择已有的 v1 请求 JSON 和已有的结果父目录。手动输入时请用绝对路径。请求内的相对路径仍由 Worker 相对请求文件解析。此入口沿用质量对照所用的 Python 环境，无需先选两份质量对照报告。
2. 每次打开窗口默认使用 NumPy，命令不附加检索参数。勾选“使用精确的 CPU BVH 三角面检索”才会传入 `--mesh-search bvh`。选择仅在这个窗口中保留，不写入工程或请求。预算与命令行一致。
3. 点击“开始几何评价”。完成后在全新的 `geometry-<UUID>` 子目录保存 `report.json` 和 `distances.npz`。运行中点“取消评价”或关闭窗口会请求 Worker 取消，请等待最终状态。若已完成，以实际回执为准。
4. 用“查看已有报告…”只读查看不超过 16 MiB 的 v1 报告。运行后与重新打开时均显示主结果的覆盖数 / 参考查询数、阈值与评价单位、双向距离类型、RMSE、有效数 / 查询数、缺测、请求数、随机种子、ROI 外数量及已指定的参考网格。文件型输入以 SHA-256 前 12 位区分候选和参考，主结果实际使用索引时给出提示。旧报告缺少详细字段时保留基本摘要。预览不读取 NPZ 或验证文件来源，不导入质量对照，也不更改门限。
5. 要复算已打开的报告，点击“核对输入并复算…”。按候选、参考分别手动选择原始 PLY 或清单，再选择结果父目录。解析平面使用报告内定义。Worker 核对完整 SHA-256 后计算并新建结果子目录。原件不可用可取消并继续回看。缺少请求或完整哈希时保留只读回看，输入身份未知。

参考 → 候选方向中，超过阈值的有限距离和缺测距离都计入未覆盖。RMSE 仅使用有限距离。无有效距离时显示不可用。复算使用报告内的请求和主结果记录的网格检索方式，忽略上方新评价设置。输入改名不影响字节身份。清单关联的 PLY 须保持原相对位置。相同几何以不同字节重新导出时，请另做新评价。参见[覆盖与缺测定义](GEOMETRY_REPORT_QA.zh-CN.md)和[搬移后的复算与限制](GEOMETRY_REPLAY_QA.zh-CN.md)。

命令行示例使用两份已改名的 PLY。将变量指向实际文件和全新的结果目录。有解析平面的一侧无需输入参数。有清单的一侧应选择原清单。可另传 `--report-sha256` 核对打开时的报告字节。复算不接受 `--mesh-search` 覆盖。

```powershell
& $CpuPython -B native/worker/geometry_evaluation.py `
  --replay-report $SavedReport --candidate-input $CandidatePly `
  --reference-input $ReferencePly --output-directory $FreshDirectory
```

**English** — Saved summaries show the coverage threshold, evaluation units, directional RMSE and sample counts. Finite distances above threshold and missing distances are shown separately. After moving files, open the saved report and choose **Verify inputs and rerun…**. Select the original candidate and reference files and a results parent folder. Missing request or hashes leave the report view-only.

**日本語** — 保存したレポートの概要に被覆のしきい値、評価単位、双方向の RMSE とサンプル数を表示します。しきい値を超えた有限距離と欠測を区別します。移動後はレポートを開き、**入力を照合して再計算…** から元の候補、参照ファイルと保存先の親フォルダーを選択します。リクエストや必須ハッシュがない場合は閲覧のみ可能です。

**抽样明细 · Sampling details · 抽出方法** — `report.json` → `sampling.by_role` → `candidate` / `reference`

在新报告中，`method` 记录各侧实际用的抽样方法。点云按行全取或无放回抽取，筛选后每行等权。坐标重复会多计观测次数，不增加物理面积。网格按三角形面积随机选面，再在面内均匀取点。`seed_used` 是该侧抽样的实际种子，`0` 有效，全取或固定网格时为 `null`。旧报告可能没有该区块。各方向看 `statistics.sample_count`（ROI 内查询数）和 `finite_count`（距离统计用的有限数）。覆盖率只用 `completeness.reference_sample_count` 作分母。

**English** — In new reports, `method` identifies the selection on each side. Point clouds use all rows or sample rows without replacement. Each retained row counts equally. Duplicate coordinates add observations without adding physical area. Meshes draw triangles in proportion to area and sample uniformly within each triangle. Each side’s `seed_used` is the actual random seed. Zero is valid. All rows and fixed grids use `null`. Older reports may omit this block. For each direction, `statistics.sample_count` counts queries inside the ROI and `finite_count` counts distances used in statistics. Only `completeness.reference_sample_count` is the coverage denominator.

**日本語** — 新しいレポートの `method` は両側で実際に使った抽出方法を示します。点群は全行を使うか、行を非復元抽出します。絞り込み後の各行は等しい重みを持ちます。同じ座標が複数あれば観測数は増えますが、物理的な面積は増えません。メッシュは面積に比例する確率で三角形を選び、面内で一様に点を抽出します。各側の `seed_used` は実際の乱数シードです。ゼロも有効で、全行を使う場合と固定格子では `null` です。旧レポートにはこの項目がない場合があります。方向ごとに `statistics.sample_count` は ROI 内の照会数、`finite_count` は統計に使う有限距離の数です。被覆率の分母は `completeness.reference_sample_count` のみです。

需要索引时，在原命令上显式加 `--mesh-search bvh`，使用新输出目录。例如

```powershell
& $CpuPython -B native/worker/geometry_evaluation.py `
  --config D:/GSW-work/evaluation-request.json --output-directory D:/GSW-work/evaluation-bvh `
  --mesh-search bvh
```

- 该选项仅作用于三角目标，包括独立诊断中的三角目标。Python API 对应 `evaluate_geometry(..., mesh_search="bvh")`。不要在 v1 请求 JSON 里加字段。实际索引方向的 `definition` 为 `point_to_triangle_surface_unsigned_float64_bvh_v1`。报告与 NPZ 的结构、输入身份、双向采样、ROI 和 `isfinite(distance) & (distance <= threshold)` 判定均保留。
- CPU 索引按面包围盒中心分组，包围盒包含完整三角形。先计算一个叶子的实际距离作为上界，再检查所有可能更近或等距的盒。细长或数值敏感的面强制保留。叶内使用与穷举相同的面内投影和三条边的距离。坐标绝对值超过 `1e70` 时仍用原穷举、原限额和原定义。
- 显式 BVH 模式每份网格最多 1,000,000 面。每方向独立限制 32,000,000 个实际三角计算槽（含末尾重复填充）、64,000,000 个子盒测试和 100,000 批子盒访问。每批最多 1,024 个节点与查询的组合，每叶最多 8 面。上限约束检索，不是整个 PLY 读取过程的内存保证。超限返回 `geometry_distance_resource_limit`，不发布不完整结果，也不自动减少查询。高度重叠、极细长或很小的网格可能更慢或先触发索引预算。原限额内可显式使用 `numpy`。

English · `--mesh-search bvh` enables bounded, exact CPU triangle search for this run. The default `numpy` keeps the original pair limit. Index limits stop evaluation without dropping queries or publishing a partial result.

日本語 · `--mesh-search bvh` で今回の評価に限り、計算量を制限した CPU の厳密な三角形探索を使用します。既定の `numpy` は従来の組数上限を維持します。上限を超えた場合、問い合わせ点を減らしたり部分結果を出力したりせずに停止します。

主结果始终是**原始已知框架结果**。可选 `diagnostic_registration` 只能使用显式索引对应和评价框架 region，求 rigid／similarity 的诊断结果，不是隐藏 ICP：保留 6／7 自由度、拟合尺度、锚点残差、前后结果和选择区域。诊断的 scale-fit 不覆盖主结果，也不能把锚点拟合残差或拟合后尺度改名为模型原始精度。

未知物理单位可在双方明确 `unknown` 的共同数值框架下生成 `measured_unknown_units`，不能报告毫米／米误差；未知与已知物理单位混用时拒绝。

### 6.1 多份报告对照 · Compare saved reports · 保存済みレポートの照合

```sh
python -B scripts/compare_geometry_reports.py --report A A/report.json --report B B/report.json --report C C/report.json --language zh_CN
```

**中文**　从源码根目录运行[只读脚本](../scripts/compare_geometry_reports.py)，只需 Python 3 标准库。把示例路径换成用同一独立参考评价的各份 `report.json`。命令只检查指定报告中的声明，按输入顺序列出双向 RMSE、覆盖和缺测，不排名。条件不一致或旧报告缺少 `sampling.by_role` 时整组隐藏数值，不补填。结果无法证明参考独立性、逐点配对或实际精度。加 `--json` 查看详细条件。另见[字段和退出码说明](GEOMETRY_COMPARISON.zh-CN.md)。

**English**　Run the read-only command from the source root with Python 3’s standard library. Use `--language en_US` and replace the paths with reports evaluated against the same independent reference. It checks only the selected reports’ declarations and lists bidirectional RMSE, coverage and missing samples in input order, without ranking. Conflicting conditions or missing details such as `sampling.by_role` suppress all scores. It never fills gaps or certifies reference independence, point pairing or physical accuracy. Add `--json` for details.

**日本語**　ソースのルートで Python 3 の標準ライブラリだけで実行できます。`--language ja_JP` を指定し、同じ独立参照で評価した各レポートのパスに置き換えます。指定したレポートの記録だけを読み取り、双方向の RMSE、被覆数、欠測数を入力順に表示します。順位付けはしません。条件が異なる場合や `sampling.by_role` などの記録が欠けている場合は、補完せず全件の数値を非表示にします。参照の独立性、点ごとの対応、実際の精度は保証できません。詳細には `--json` を追加してください。

## 7. 导出和核对任意比较 recipe

recipe 记录任意命名条件，而不是预设固定 A/B 实验。每个条件都绑定实际规范初始化点身份、数据／相机／划分、分辨率、种子、训练参数、提取参数及仓库关键源码哈希。

```json
{
  "schema": "gsw.reconstruction_comparison_request/1",
  "datasets": [{"id": "object-1", "path": "D:/GSW-work/dataset-init-v1", "data_identity": "<actual-64hex>"}],
  "conditions": [
    {
      "id": "condition-a", "label": "3DGS comparison", "dataset_id": "object-1",
      "training": {"backend": "3dgs", "quality": "quick", "trainingSeed": 42, "trainOptions": {"iterations": 1000, "resolution": 1}},
      "extraction": {"method": "gs_depth", "coordinate_mode": "canonical", "alpha_threshold": 0.5, "pixel_stride": 1, "max_points": 50000000, "memory_budget_mb": 512}
    },
    {
      "id": "condition-b", "label": "2DGS comparison", "dataset_id": "object-1",
      "training": {"backend": "2dgs", "quality": "quick", "trainingSeed": 42, "trainOptions": {"iterations": 1000, "resolution": 1}},
      "extraction": {"method": "gs_depth", "coordinate_mode": "canonical", "alpha_threshold": 0.5, "pixel_stride": 1, "max_points": 50000000, "memory_budget_mb": 512}
    }
  ]
}
```

```powershell
& $CpuPython -B native/worker/reconstruction_comparison.py --operation export `
  --request D:/GSW-work/comparison-request.json --output-directory D:/GSW-work/recipe-a --repository $Repo
& $CpuPython -B native/worker/reconstruction_comparison.py --operation verify `
  --profile D:/GSW-work/recipe-a/profile.json --repository $Repo
```

`export`／`verify` 都**不执行训练、提取或评价**。这里的“重放”是重新读取实际输入、解析当前有效配置并核对完整 portable record，不是按一个保存的 SHA 就信任配置。`profile.json` 是 `gsw.reconstruction_comparison/1`，包含 `comparison_sha256`；标签、条件数、后端和显式提取参数保留，不接受未知控制项或评价数据输入。

数据迁移时可用 `--dataset-paths D:/GSW-work/dataset-map.json`，其内容为 `{ "object-1": "D:/new-location/dataset-init-v1" }`。只重新绑定声明的定位路径；数据／初始化／参数／源码身份仍严格核对，不因 Save As 猜测新输入。源码仅按声明的 `text-lf-v1` 统一 CRLF/LF，其他字节变化不是可忽略更新。

recipe 的仓库源码 pin 不能认证外部 2DGS 来源或已编译环境；`runtime_validation` 明确标记尚未执行／未认证。真实后端身份必须来自实际结果的训练合同：Python、Torch、CUDA、rasterizer wrapper／binary、3DGS proof 等。recipe 导出成功不代表运行时可用、训练结果相同或科学条件等价，`scientific_equivalence_certified=false`。

## 8. 能力矩阵与发布边界

| 能力 | 原生 3DGS | 原生 2DGS | 当前边界 |
| --- | --- | --- | --- |
| 已知 full-K 相机锁定、初始化检查／独立版本 | 对应接口 | 对应接口 | CPU 可见性不是训练或几何精度证明 |
| 真实 rendered camera-Z→mask→点云 | EWA 中心属性预期 Z | surfel 射线交点预期 Z | 非融合 appearance proxy，深度定义不同 |
| 完整优化器暂停／续训 | 后端自身状态 | 后端自身状态 | 必须实际验证数据／相机／尺度／RNG／优化器身份；不可跨后端 |
| 独立几何评价／比较 recipe | 共用接口 | 共用接口 | reference 隔离；无自动主结果配准／精度认证 |
| canonical 输入下的外部 bounded／unbounded TSDF、SuGaR、GS2Mesh、OpenMVS | 未开放 | 未开放 | 外部相机／深度／单位／划分适配与真实验收仍未完成 |

不因新点云能显示，就放开旧外部网格／纹理读者的 canonical 安全门；把 PLY 坐标恢复成 source 也不能补齐相机、depth 或 split 适配。新增深度路径不提供 TSDF、三角重建、贴图、PBR、透明材料恢复或自动补洞。

第三方训练器／rasterizer 的原许可证仍适用，桌面主程序的 GPL 声明不重新授权这些受限研究组件。不要把外部源码或运行库直接拷入 GPL 桌面程序后宣称许可问题已消失；参见 [GENERATION_PIPELINES.md](GENERATION_PIPELINES.md) 和 [native/LICENSE.md](../native/LICENSE.md)。

### 验收证据与安装状态

本文不宣称本轮真实训练、完整续训、全部 GitHub 检查或本地安装已完成。发布前须由交付记录补齐匹配同一提交／源码的证据：两后端实际增密／裁剪与完整状态续训、训练模型深度提取、已知尺度和独立参考评价、取消与文件保护、三语言原生生命周期、构建／安装包及本地程序／快捷方式核验。CPU 测试和控制几何内核探针单独记录，不能替代上述证据。

维护者验收索引：本轮对应 `.planning/2026-10-20-general-reconstruction/`，正式发布证据链接由交付记录补充；未补充前不要将 `release_accepted` 或安装状态描述为已通过。

English: This is an unfused, rendered-depth appearance proxy, not a certified material surface. Known camera/frame/scale/split contracts stay explicit. Original known-frame measurements remain separate from fitted diagnostics. Recipe export/replay starts no jobs and does not certify external runtimes or physical accuracy.

日本語：本機能は融合を行わない描画深度由来の外観プロキシであり、物理的な材質境界や精度を保証しません。既知カメラ・座標・尺度・データ分割の契約を維持し、元の既知座標での評価と診断用の尺度フィットを分離します。レシピの出力・照合だけでは学習を実行せず、外部実行環境や精度の認証にもなりません。
