# 已知相机的四参数去畸变准备工具

此命令独立运行，原有“导入已知相机数据集”准入规则保持不变。它使用给定标定和位姿，按像素生成新版本。不会修改原文件、重估内参、自动裁剪、运行 SfM 或开始训练。需要源码中的原生翻译目录、Python、NumPy 和 Pillow。无需联网安装。桌面入口和 CLI 共用同一准备工具。此处提供源码增量，未制作安装包。

## 桌面操作

先分清照片来源。OpenCV 四参数原始畸变照片使用本工具。Metashape 已经转成 `PINHOLE` 的 COLMAP 模型，应与**同一次导出的配套照片**一起走“导入已知相机数据集…”中的 COLMAP 入口。不要拿原始畸变照片替换配套照片，也不要再次去畸变。[COLMAP 相机模型](https://colmap.github.io/cameras.html)

Metashape 原生 XML 不能直接填入本合同。以普通框幅相机为例，横向公式里乘 `r²+2x²` 的切向项在 Metashape 中记为 P1，在 OpenCV 中是 p2。主点参照、其他径向项、仿射和斜切也须逐项核实。只交换两项不能证明兼容。这里没有转换原生系数、比例尺或稀疏点的操作。[Metashape Professional 2.3 附录 D](https://www.agisoft.com/pdf/metashape-pro_2_3_en.pdf#page=238) 和 [OpenCV 标定模型](https://docs.opencv.org/4.x/d9/d0c/group__calib3d.html)

1. 在“工作流 → 准备已知相机去畸变…”中选择下述 `gsw.opencv_brown4/1` JSON，再明确选择包含它的原片根目录。工具只读取所列相对路径。合同和所选目录必须匹配。请先自行确认标定与原片来源，同名同尺寸或当前文件哈希无法证明它们原本就是一组。
2. 在原片和当前工程之外选择已有的父目录，填写新子目录名。明选保留 K 或逐帧 `output_K`。点击“核对原片”，查看逐帧路径、分组、输出尺寸、像素约定、K 的四个可变值和有效像素数。K 的斜切为零，末行为 `[0,0,1]`。核对期间不创建输出。
3. 逐一核对后点击“确认并准备”，确认框默认选择否。后台读取、采样、写入和复核时可点“取消任务”。关闭窗口或按 Esc 也会请求取消，请等待后台返回。若最后一步已经发布，以实际回执为准。新选择会清空上一次核对信息。改过原片、标定或目录时重新核对。
4. 完成后复制保留输出路径和版本。仅点击“打开准备结果”才会再次核对版本，随后可逐张查看校正图与有效掩码。白色 255 有效，黑色 0 无效。缩略图只供浏览，精确计数以表格和原尺寸掩码为准。重读失败时不要使用该目录，请核查回执和原始输入。
5. 仅全组有效且验证成功的结果可另行通过“导入已知相机数据集… → GSW 通用相机 JSON”选择 `camera_dataset.json`。保留来源单位和默认归一化 `auto`，才可按原准备回执核对数据身份。手动改为 `none` 等不同语义会生成另一身份，即使这个例子的相机数值未变。准备窗口不会导入、替换当前工程或开始训练。

桌面使用同一 Python 工具的 `--inspect JSON --photo-root DIR --policy keep-k --output-directory OUT` 执行预检。确认后将返回的 `plan` 原样传给 `--source JSON --photo-root DIR --expected-plan PLAN --policy keep-k --output-directory OUT`。该一次核对值绑定合同路径和内容、目标、策略及按顺序读取的原片字节。预检与准备需分别读取一次原片，请留出时间。直接使用下方原有 CLI 仍然可行。

## 先用合成夹具试跑

在已应用增量的仓库根目录运行以下命令。请为每次运行选择新的输出目录。父目录须已存在，输出必须在标定文件所在目录之外。

```sh
python -B -c "from pathlib import Path; from native.worker.test_camera_undistort import fixture,GROUPS; fixture(Path('synthetic-in'), GROUPS[0])"
python -B -m native.worker.camera_undistort --source synthetic-in/known.json --policy keep-k --output-directory synthetic-out
```

保留终端 JSON 的 `version`，使用该 64 位十六进制字符串替换下方的 `SAVED_VERSION`。可搬动整个输出目录再核对。

```sh
python -B -m native.worker.camera_undistort --verify synthetic-out --expected-version SAVED_VERSION
```

`--verify` 在本地读取输出文件，核对版本、标定副本、图像与掩码 SHA-256，逐像素重算有效范围。若有规范清单，还会调用既有锁定准入并核对相机身份。它不需要访问原照片。独立保留初次回执可防止误用另一个版本。文件哈希无法证明标定正确。

| 终端字段 | 后续操作 |
|---|---|
| `scope=locked_import` | 所有视图均为全幅有效。仅此时选择“导入已知相机数据集”中的通用 JSON 和该目录的 `camera_dataset.json`，保持 `locked`。复核 `data_identity`、各分组、单位、内参和位姿。 |
| `scope=masked_export_only` | 至少有一处采样越界。整组只供能显式使用有效掩码的下游工具使用，不生成规范清单，`data_identity` 为空。请勿以普通照片目录导入、删除无效照片或改写分组绕过限制。 |
| `success=false` | 查看 `code` 和 `detail`，纠正输入后用新目录再试。传入非法参数时显示命令用法并以 2 退出。 |

不论 3DGS 还是 2DGS，默认锁定流程都没有自动接入这里的有效掩码。实验性监督配置另有合同。全幅有效只说明坐标与图像范围吻合，不能替代初始化、训练、网格或实物精度验收。

## 显式输入协议

UTF-8 JSON 使用 `gsw.opencv_brown4/1`。下面是最小单视图示意，数值仅用于合成图。实际输入须逐视图填写并包含至少一个训练视图。一次转换内的所有视图共享来源单位和右手局部世界坐标系。

```json
{
  "schema": "gsw.opencv_brown4/1",
  "pose_policy": "locked",
  "world_frame": "local_right_handed",
  "source_unit": "unknown",
  "views": [{
    "view_id": "视图/0",
    "split": "train",
    "image_path": "相机0/same.png",
    "width": 192,
    "height": 144,
    "projection_model": "OPENCV",
    "pixel_coordinates": "opencv_integer",
    "K": [[180.48,0,90],[0,162.72,76.32],[0,0,1]],
    "distortion": {"k1":-0.18,"k2":0.036,"p1":0.002,"p2":-0.0015},
    "c2w_opencv": [[0,-1,0,0],[1,0,0,-0.3],[0,0,1,-2],[0,0,0,1]]
  }]
}
```

- 本工具只接受已经核实为 OpenCV 标准针孔四参数 Brown–Conrady 的标定转录。必须显式给出全部四项，包括确认为零的项。禁止丢弃高阶项、将其他软件同名参数直接抄入、从照片猜测 K 或把鱼眼标为针孔。没有直接读取厂商工程、YAML、EXIF 焦距或 CRS 的适配器。
- `K` 以像素为单位，焦距为正，斜切及非对角项严格为零，末行为 `[0,0,1]`。左上像素中心在 `opencv_integer` 为 `(0,0)`，在 `pixel_border` 为 `(0.5,0.5)`。源 K 和输出 K 均按当张声明的约定填写。规范数据集始终用 `pixel_border`，整数中心约定的主点在规范化时加 0.5 一次。
- `c2w_opencv` 是行优先 4×4 相机到世界的刚性变换，局部轴为右、下、前。原始位姿逐项保留。来源单位可选 `unknown`、`m`、`cm`、`mm`。未知尺度保留任意单位，已声明单位由现有规范读取器统一换算为米，规范清单同时保留 `source_c2w_opencv`。CRS 始终为空。
- `split` 限于 `train`、`val`、`test`。不重排、不重选、不给缺失项补分组。重复视图 ID、同一文件的别名、跨分组原图或输出文件哈希相同都会拒绝。重新编码后的近重复内容仍需要外部核查。
- `image_path` 是相对标定目录的正斜杠路径。拒绝上跳、链接、重解析点、尺寸不符、非 RGB8、透明、动画、非正向 EXIF 和嵌入 ICC 的输入。只解码 PNG 或 JPEG。先在标定前处理方向和颜色，保持标定对应同一像素网格。转换使用编码 RGB 数值，无线性光或色彩配置转换。
- 上限为 16 MiB 标定文件、10,000 个视图、单文件 128 MiB，宽高分别在 2 到 16,384 之间，每张最多 3,200 万像素。每次处理一个视图的完整 RGB 图和掩码，采样网格按最多 65,536 像素分块。请为原图解码、输出及暂存留足内存和磁盘。

## 两种策略都必须明选

- `--policy keep-k` 保留每张 K，禁止出现 `output_K`。
- `--policy explicit-k` 要求每个视图额外提供完整的 `output_K`，结构、尺寸与像素约定同上。改变焦距或主点会改变视场。只有在已明确目标标定时使用。工具不搜索所谓最优参数。

例如，以下仅用预设的新 K 测试第二组合成畸变。省略 `--policy` 会失败。

```sh
python -B -c "from pathlib import Path; from native.worker.test_camera_undistort import fixture,GROUPS; fixture(Path('synthetic-b'), GROUPS[1], explicit=True, unit='cm')"
python -B -m native.worker.camera_undistort --source synthetic-b/known.json --policy explicit-k --output-directory synthetic-b-out
```

## 采样方法及适用边界

采用 [OpenCV 针孔标定与去畸变映射公式](https://docs.opencv.org/4.13.0/d9/d0c/group__calib3d.html) 和[目标像素反查源图的约定](https://docs.opencv.org/4.13.0/da/d54/group__imgproc__transform.html)。本实现以 NumPy 双精度计算，Pillow 读写。没有调用 cv2，也没有验证与其查表插值逐字节一致。

先把 K 换算到整数像素中心约定。对输出像素取新 K 对应的归一化射线 `(x,y)`。设 `t=x²+y²` 和 `a=1+k1*t+k2*t²`。原图归一化坐标为

```text
xd = x*a + 2*p1*x*y + p2*(t + 2*x²)
yd = y*a + p1*(t + 2*y²) + 2*p2*x*y
```

用源 K 投影至 `(u,v)`。当且仅当 `0≤u≤宽−1` 且 `0≤v≤高−1` 时，所有非零权重的双线性采样点都在原图内。RGB 逐通道双线性后用 `floor(value+0.5)` 取整。有效掩码为 255，其余为 0 并填黑。合法黑像素的掩码仍为 255。精确落在末行或末列中心的零权重邻点不会导致误判。

本版保守限制焦距为 1 至 10⁷ 像素，主点在首末像素中心之间。源和目标归一化范围的外接圆半径 R 均不超过 3，径向系数绝对值不超过 1，切向不超过 0.1。在 `0≤t≤R²` 上求 `a` 和 `1+3*k1*t+5*k2*t²` 的极值，以 `6*R*hypot(p1,p2)` 界定切向雅可比矩阵的谱范数。两个特征值的保守界必须大于 0.05 且不超过 4，无法排除折叠或剧烈放大就拒绝。该范围只限定本实现支持的映射，不是镜头质量判定。

## 输出、回退及取消

`rectified/` 保存新 RGB PNG，`validity/` 保存同尺寸单通道掩码，文件按视图顺序编号。`calibration.json` 是输入标定的逐字节副本。`undistortion.json` 保存原图路径与 SHA-256、完整输入和输出标定、尺寸、位姿、分组、采样方式、图像和掩码的 SHA-256 与逐图统计。版本绑定这些内容，独立于目录位置。不同编码库可能产生不同文件字节和版本。

全有效输出通过既有 Worker 导入后，标定、转换记录和掩码归档到托管目录的 `source/camera_input/`。本工具的 `--verify` 面向原始导出目录。保留完整导出目录和独立回执，不要对托管目录套用同一路径结构。

使用同卷临时目录，复读验证并再次核对来源哈希后才更名发布。不要并发修改源或目标目录。发送标准输入行 `cancel` 或在命令行按 Ctrl+C 可正常取消，返回码为 130。已有目标一律拒绝。断电、强杀和敌对并发替换不在正常回滚保障内。

**回退时重新选择原标定和原照片。** 旧项目及原图未被覆盖。双线性重采样无法逐像素逆转，不能从输出恢复遗失的源图或视场。请独立保存原数据。

## English / 日本語

**English.** Open Workflow → Prepare undistorted photos… for original distorted photos. Select JSON, photo root and a fresh destination. Check coverage, confirm, then open the result to inspect its masks. Metashape COLMAP PINHOLE exports belong in Import Known-Camera Dataset with their matching exported photos. Never transcribe native XML coefficients directly. You can also run the preparation CLI with an explicit policy, full K, named Brown4 coefficients, pixel convention and locked OpenCV poses. Keep the originals and the version receipt. Only `locked_import` produces a generic camera manifest. Any invalid sample in any split limits the whole export to mask-aware consumers. No automatic crop, SfM, training or real-world accuracy claim.

**日本語。** 歪みのある元画像には「ワークフロー → 既知カメラの歪み補正を準備…」を使用します。JSON、元画像のルート、新規出力先を選び、有効範囲を確認してください。準備後に結果を開くとマスクを確認できます。Metashape から PINHOLE で書き出した COLMAP データは、同時に出力した写真と共に「既知カメラのデータセットを取り込む」で扱います。XML の係数を転記しないでください。独立した準備 CLI で方針、内部行列、4 個の歪み係数、画素座標規約、固定した OpenCV の姿勢を明示します。元データとバージョンの記録を保存してください。`locked_import` の場合のみ汎用 JSON を出力します。いずれかの分割に無効画素があれば全体がマスク対応ツール向けの書き出し専用になります。自動切り抜き、SfM、学習は実行しません。実測精度は未検証です。
