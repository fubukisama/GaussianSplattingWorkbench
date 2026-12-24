# 从 Metashape 导出相机，按已知位姿导入 GSW

私有试验版，2026-12-24。推荐先走 **COLMAP 交换文件 + 配套去畸变图像**。如需保留内部坐标或显式应用一次块变换，可选下述严格 XML 子集。两条路径都只导入用户已有的导出文件，使用锁定位姿。无需在 GSW 端安装 Metashape 或运行 SfM。

## 先核对导出内容

1. 在来源软件中导出已对齐相机。选择 COLMAP 格式时，让同一次导出同时产生配套针孔图像。对应的公开 API 参数为 `save_images=True`、`convert_to_pinhole=True`、`use_initial_calibration=False`、`image_orientation=0`。保存到单独目录，保留原图。具体界面以所用版本为准，检查导出结果中的相机模型、尺寸、路径和内参。[Metashape Professional 2.3 导出说明](https://www.agisoft.com/pdf/metashape-pro_2_3_en.pdf#page=81)、[Python API 2.2.3 exportCameras](https://www.agisoft.com/pdf/metashape_python_api_2_2_3.pdf#page=50)。
2. 确保 `sparse/0/cameras.txt`、`sparse/0/images.txt` 与相邻的项目根目录 `images/` 匹配，也可用成对的二进制文件。只用支持的 `PINHOLE` 或 `SIMPLE_PINHOLE`，保留层级。不要混放不同版本的文本和二进制模型。进入已知相机导入，选 **COLMAP text / bin 相机**，选择含模型文件的目录或项目根目录。GSW 直接读取导出结果。[COLMAP 格式和位姿](https://colmap.github.io/format.html)。
3. 只有完整满足下表且**已知照片与对应的零畸变标定配套**时，才选 XML。API 将照片随相机一起导出的选项限定在 COLMAP，不能据此假定任意 XML 和同尺寸照片配套。读取器会检查声明、尺寸、方向、解码和哈希。仅凭像素不能反证原图是否做过畸变校正。来源不清时应停下，重新取得配套导出，不可手填缺项为零或直接删掉畸变系数。

## XML 的实际边界

选“导入已知相机数据集”中的 **Metashape XML · 内部坐标（试验）** 或 **Metashape XML · 局部坐标（试验）**，再选单个相机 XML。保留默认来源单位，或明确选任意单位。不会自动识别 XML、搜索工程或读取许可。文件名可自定，图像目录名固定为 `images/`。

| 核对项 | 接受条件 |
|---|---|
| 导出结构 | UTF-8 的 `document version="2.0.0"`，一个启用的 `chunk`，直接子节点限 `sensors`、`cameras` 和可选的 `transform`。这里的版本号只描述 XML 结构。16 MiB、20 万元素、8 层以内，禁用 DTD。 |
| 传感器 | 唯一整数 ID，`type="frame"`，且仅一份 `calibration type="frame" class="adjusted"`。两处 `resolution` 一致。显式给出 `f,cx,cy,b1`。逐项显式给出 `k1,k2,k3,k4,p1,p2,b2` 且其值全为零。缺项、非零、极小非零、额外模型和初始标定一律拒绝。 |
| 相机 | 启用，唯一整数 ID，引用存在的 `sensor_id`，一个刚体 `transform`。行优先 4×4，最后一行为 0 0 0 1，旋转正交且保向。仅允许正常方向。 |
| 照片 | `<XML 所在目录>/images/<camera label>`。标签必须是带扩展名、使用正斜杠的准确相对路径，最长 4096 字符、最多 128 段。允许不同子目录同名。只读单帧 PNG、JPEG、TIFF。尺寸等于相应传感器，EXIF 方向缺省或为 1。拒绝路径逃逸、链接、重名冲突和缺图。 |
| 块变换 | 仅可有一个直接 `transform`，包含完整 `rotation`、`translation` 和正的 `scale`。拒绝 CRS、地理参考、参考相机坐标、组件、多块、相机组、rig、滚动快门、照片单独覆写和其他未知结构。 |
| 不在范围内 | 原生 `.psx/.psz` 工程、无位姿的标定 XML、扫描仪配准、控制点、CRS 投影、图像处理、生成缺失照片或几何精度鉴定。 |

公开资料能确定投影公式和坐标方向。XML 层级取自公开讨论中的[示例结构](https://www.agisoft.com/forum/index.php?topic=15797.0)及[含两套标定的例子](https://github.com/nerfstudio-project/nerfstudio/issues/3324)。未找到覆盖所有版本和默认省略值的厂商 XSD。本子集刻意拒绝包括上述双标定在内的一些常见导出。已通过合成输入验证，尚未用任何厂商实导文件验收。

## 坐标与单位

- 相机局部轴向右、下、前。第一像素中心为 `(0.5,0.5)`。取 `fx=f+b1`、`fy=f`、`px=width/2+cx`、`py=height/2+cy`，单位均为像素，直接进入 GSW 的 `pixel_border`。不使用 EXIF 毫米焦距，不再加半像素。[厂商相机模型附录 D](https://www.agisoft.com/pdf/metashape-pro_2_3_en.pdf#page=237)。
- `metashape_xml` 取相机到块内部坐标的矩阵 `[Rc | C]`，末列是中心。若有块变换，只校验、保留。投影前的相机点为 `Rcᵀ(P−C)`。[Agisoft 对 XML 内部坐标的说明](https://www.agisoft.com/forum/index.php?topic=11118.0)。
- `metashape_xml_local` 仅限已知无地理参考的局部笛卡尔坐标，须有块变换。对点和中心仅应用一次 `P'=sRP+t`，方向仅应用 `Rc'=R Rc`。原始矩阵仍在 `source_c2w_opencv`，正逆变换在 `transforms.source_to_canonical`。大平移若让不同相机中心合并，将拒绝导入。不要把地心或投影坐标改称为局部坐标。[厂商对局部变换顺序的说明](https://www.agisoft.com/forum/index.php?topic=13679.0)、[地理参考时的不同处理](https://www.agisoft.com/forum/index.php?topic=6176.0)。
- 两种 XML 模式都保留 `crs=null`、`scale.status=arbitrary`、`source_unit=unknown`、`meters_per_unit=null`。块变换中的比例只说明两个坐标系之间的关系。与 FARO 等独立数据比较前，需另行取得单位、共同坐标和配准依据。

## 命令行与划分

下面给出与测试夹具路径一致的最小示例。把绝对路径替换为实际的仓库、独立项目目录和导出文件。项目根目录需已经存在，`datasetRoot` 位于其中。

```json
{
  "task": "import",
  "repositoryRoot": "/work/GSW",
  "projectRoot": "/work/project",
  "datasetRoot": "/work/project/datasets",
  "scene": "capture",
  "cameraInput": {
    "adapter": "metashape_xml_local",
    "sourcePath": "/work/export/cameras.xml",
    "posePolicy": "locked",
    "splitByPath": {
      "images/left/same.png": "train",
      "images/右/same.png": "val",
      "images/third/view 3.png": "test"
    }
  }
}
```

```sh
python3 -B native/worker/gsw_worker.py --task import --config job.json &&
python3 -B native/worker/gsw_worker.py --task import-recovery --config job.json
```

- 与主窗口一致，第二步收尾并检查事务。确认 `[worker-recovery]` 中 `committed=true` 后再打包项目。原始 XML 归档在 `datasets/capture/source/camera_input/`。导入时校验源文件与图像字节，托管数据用 `camera_dataset.json` 重开。若要重导托管版本，选通用 JSON 和该清单。源相对路径不存在时才使用经哈希核对的归档，内容冲突会拒绝。
- 只有显式 `colmap` 和两种 XML 导入接受 `splitByPath`。提供时必须正好覆盖所有规范相对路径，且至少有一个训练视图。省略时这三种交换输入均按全部训练处理。当前对话框没有划分编辑器，已有验证集或测试集时应使用上述命令行配置或保留已有完整划分的规范 JSON。不要在既有数据上改划分并沿用旧身份。
- 始终保留 `locked`。导入失败不会转入求解。原始输入在导入后可移走。初始点和训练范围需另行核对。训练数据准备与相机导入是分开的步骤。

## 可复现的几何检查

运行 `python3 -B -m unittest -v native.worker.test_metashape_xml`。构建小型 Qt 测试目标后使用 `ctest --test-dir <build> -R '^native_metashape_import$' --output-on-failure`，可同时验证三语对话框、真实配置和 Worker 事务。未指定 Qt 目标时，单独的 Python 运行跳过界面用例。

内置合成夹具有两组尺寸、三台相机、同名异目录和中文路径。内部点 `(1.5,3,7)` 经绕 Y 轴 90°、比例 2.5 和平移 `(100,-20,5)` 得 `(117.5,-12.5,1.25)`。三幅图按顺序应投到 `(73.3125,28.25)`、`(41.875,40.625)`、`(52.25,38.25)`。内部深度分别为 4、6、6，局部深度为 10、15、15。另用独立给定的 COLMAP 世界到相机四元数和平移，以及整数像素中心的通用 JSON 交叉核对。这些结果只检验坐标计算。
