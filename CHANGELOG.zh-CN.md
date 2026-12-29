<div lang="zh-CN">

# 更新日志

[English](CHANGELOG.md) · [简体中文](CHANGELOG.zh-CN.md) · [日本語](CHANGELOG.ja.md)

按时间倒序记录 Gaussian Splatting Workbench 面向用户的变化。本次补记覆盖
2026-10-23 至 30 日，是经过整理的摘要，不声称还原全部更早历史。日期采用日本时间。
[完整源码提交记录](https://github.com/fubukisama/GaussianSplattingWorkbench/commits/main/)。

**状态说明：** **已实现**表示链接对应的源码修改已存在，不等于完成全部验证、
公开发布 Release，或已经安装到某台电脑；后三者分别需要对应版本的证据。
公开的 Windows 预览版见[下载指南](README_RELEASE.md)，托管安装见
[更新／回退指南](docs/NATIVE_UPDATES.md)。
CI 附件和本地预览版交付不会自动成为公开 Release。

以后新增、修改或修复面向用户的功能，必须在同一变更中同步更新三语日志，写明影响能力、
限制及验证或交付状态。“已实现、已验证、已发布、已安装”分别记录，不相互替代。

## 2026-12-29

- **Windows 首次安装：** 遇到短暂占用时，安装器仅重试最后的目录重命名，
  并重新核对暂存文件与目标位置。不会覆盖已有目录，也不会重复下载签名包。
  持续失败仍会报错。已有安装和预览更新通道不变。
  [修复提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bd0a087124780e9410d67ae119b40a9c1eb778b1) ·
  [此前的安装实现](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8ef45bb5b224fb339f3739cac0c34e308ebe1166/native/src/NativeFirstInstall.cpp)

## 2026-12-23

- **照片叠加防漏底：** 3DGS 和 2DGS 的「照片贴合与背景延展」在前置且不透明度为
  100% 时，照片范围内不再因深度缺口或透明像素露出高斯。此模式下深度图长边上限
  提高至 2048 像素，局部深度估算从四分之一分辨率提高至二分之一。切换机位时，
  新露出的区域优先取同一张照片中同层可见的邻近颜色，减少前景重影。
  补色复用当前帧已核验的颜色，避免对每个邻点重复投影。修复开始拖动或调整
  视口大小时照片在首帧消失的问题。
  补色仅供查看，不用于测量。严格表面投影、半透明和后置叠加保持原行为，
  不改原图或模型。[之前的显示逻辑](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ed7bb0f6ea7ece0ca172daa78101c7228ad115b8)

## 2026-12-20

- **重建质量诊断：** 3DGS、2DGS 和网格／深度生成设置新增只读风险简报。可查看逐图
  匹配点数、均方根和 P95 像素误差、清晰度与异常提示，定位少于三个视图的区域，
  导出全部结果到 JSON。连接点实测覆盖与指定高斯迭代的估算可见度分开显示。
  缺少有效轨迹时误差保持未知，不改变训练输入、相机位姿和准入阈值。
  [算法与限制](docs/RECONSTRUCTION_DIAGNOSTICS.md) · [此前的质检](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/181382ddec18edda2dc1fd41483cec0bd6dbb4d0)

## 2026-12-17

- **选择和视角旋转（已实现）：** 编辑时从空白处拖动可旋转视角，保留已选模型和点；
  单击空白处才取消选择。深浅主题统一为静止时显示角标，变换时显示完整边线。
  「视图 → 紧致包围盒」默认关闭，开启后记住选择，按保留点中心在各局部轴上的
  中间约 98% 估算选框。点数不足或仅有预览时保留完整框。只改变显示，不裁剪数据，
  不改变拾取范围、变换中心或导出结果。

- **编辑历史：** 删点、移动、旋转和缩放按提交顺序撤销与重做，切换工具不会改变顺序。
  悬停按钮可查看下一步；从“编辑”或“视图”打开历史面板，选择一步回到当时的状态。
  新编辑清除后续记录。历史仅限当前会话，重开后每个可编辑图层的已保存删点显示为合并步骤。
  工程格式和源文件不变。[修复前的版本](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/911bc15fe71e4ed4add16f6004f7aa238bb0fa56)

- **深色视口：** 静止时用角标提示模型边界，留出边线中段，避免遮住稀疏点和高斯轮廓。
  拖动时显示完整边框。模型在画面中较小时，边线变细、角标缩短。
  浅色主题、模型几何、选择范围和工程文件不变。
  [原包围盒实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b4d609b07e93ba645b76a12ba2fae807d03355f9)

## 2026-12-16

- **编辑包围盒跟随剩余模型。** 点云、3DGS 和 2DGS 删点、撤销、重做或重开已裁剪的工程时，
  选框、“查找模型”和变换操作器都会按保留部分更新。近边用细实线、背边用淡虚线，
  角点以短线强调。原始坐标、网格和导出基准不变，无需转换工程。

- **视口和悬停提示（已实现）：** 鼠标停留在模型或初始化预览上时不再弹出操作长条。将鼠标移到“观察轨迹球”可查看快捷键。工具栏、对话框、列表等处的长提示会按屏幕和界面比例换行，超长内容仅在浮窗中省略中段。提示框在深浅主题下沿用原有文字颜色，不影响操作、文件或训练。

- **照片优先与自由环绕（候选）：** 默认左键可上下左右连续旋转 360°，越过
  顶底不停顿。需要保持竖直时可选择“竖直环绕”。3DGS、2DGS 的前置叠加
  在可见表面优先显示标定照片，轨迹球不再给照片蒙上底色。深度估算仅供显示，
  不改变严格投影、定位相机或原文件。[上一版照片轮廓](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/817afaf1905a92cd226f0406187a290facc8c0db)

- **照片轮廓（候选）：** 使用“照片贴合与背景延展”时，暂时隐藏当前 3DGS
  或 2DGS 模型在照片投影边界外的高斯。关闭叠加后完整恢复。仅影响显示，
  不删点、不移动相机，也不改变其他照片模式。[上一版叠加](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aadd14251391681683c9ad45ee2935223e5e4fca)

## 2026-12-15

- **环绕方向一致：** 使用场景相机位姿确定竖直方向。即使任务照片尚未加载或
  已关闭，左键环绕也不会切换旋转方式。[照片叠加改动](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/dc9ba798f36d0adfc256322f4b85f01c79529acf)

- **照片叠加与环绕（候选）：** 默认使用「照片贴合与背景延展」，主体按表面深度对齐，
  周围的照片背景随视角连续变形。延展区域仅供查看，不能用于测量。
  仍可选择「照片贴合表面」、倾斜整图、居中整图和严格表面投影。
  在有标定照片的场景中，无论是否显示照片，左键均保持竖直环绕；
  按住 Alt 拖动彩色弧线才绕轴旋转。「定位相机」切到拍摄机位并显示对应的
  完整标定照片；开始环绕时恢复表面贴合，保持原有镜头视场。
  适用于 3DGS 和 2DGS，仅改变显示，不修改数据或测量精度。

- [场景照片与视口操作的修改](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bcad881f083fa6795344df25b2c4637c970a3e29)

- **场景照片与自由旋转。** 3DGS 和 2DGS 默认在模型附近显示整张照片，随视角倾斜，不再被模型深度切碎。接近侧视时仅限制照片平面的倾角。开关照片默认不改变视口旋转和平移操作。保留照片空间配准、严格表面投影、物体环绕、地形导航和「定位相机」。照片平面仅供查看，不用于测量，无需重训或转换工程。

## 2026-12-14

- **开启照片也能自由旋转。** 3DGS 和 2DGS 的配准照片现在投到当前视角。拖动可看到模型的其他侧面，松手或换照片不会跳回拍摄机位。要进入拍摄视角，请使用「定位相机」。照片背景补齐仅供查看，不修改模型，无需重训。

- [照片配准导航实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0eba8241d64d86f22c5cd5738c6901e8ed7c55b5)

- **照片空间配准的导航。** 3DGS 和 2DGS 在换片之间也能连续拖动照片和模型，远处的场景中心不再导致自由视角选图时照片不显示。「物体环绕」用左键环绕，右键水平拖动才滚转；「地形导航」保持水平，右键转向。中键或 Ctrl+左键平移。整张场景参考照片、严格表面投影、相机标定、模型文件和训练不变。[视口源码](native/src/NativeViewport.cpp)

## 2026-12-13

- 「显示照片」默认使用**照片空间配准**。模型和完整照片共用拍摄机位。旋转时自动选择相近照片，也可锁定当前照片，让照片与模型一起平移、旋转和缩放。照片显示前用蓝框标出范围。定位相机时，即使视口较窄也先显示完整照片。原来的居中预览保留在「整张场景参考照片」，核对深度仍可用「严格表面投影」。适用于 3DGS 和 2DGS，不修改相机位姿或原始数据。[此前的显示方式](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a1a9faae962d1bd321870fac0d1c6c87e421358f)

- **重建质检**：照片列表的六列表头按语言和字号分配宽度，仍可手动调宽或横向滚动。首屏保留原始输入、已注册、未注册和训练照片数；点击「数据集与诊断」或按空格展开完整路径、清单来源和准入原因。窄窗大字号下为照片行预留空间，定位相机后恢复统计摘要。窗口保持只读，不更改 3DGS、2DGS 或其他流程的训练输入和判定阈值。 [此前的布局](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a1a9faae962d1bd321870fac0d1c6c87e421358f)

## 2026-12-12

- **整张场景参考照片**现在按原比例显示完整的已核验照片。旋转视角时自动换片，也可锁定当前照片。整图不再随高斯表面变形或用邻近颜色补洞。自由观察时，相机卡片和轨迹球避开前置照片。默认不透明度从 50% 改为 **100%**；可调低或放到模型后方对照。需要按深度对齐时请选择「严格表面投影」。3DGS 和 2DGS 共用此改动，不修改原图、相机位姿或模型。[此前的显示方式](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01456391ba2bcafc25c228e39490e556efb4dfd5)

- **自适应工作区**：工具栏先收起部分文字，再将放不下的按钮移到“更多操作”，笔刷半径标签和输入框始终成组。默认侧栏按窗口宽度给模型留空间，长路径自动换行。底栏在空闲时保持紧凑，有任务、训练或日志时为正文留出空间。保留手调尺寸，可用“重置工作区布局”恢复自适应。矮视口会重排工具并缩短选中提示，完整快捷键可在视口详情中查看。不改变模型数据、相机位姿和训练参数。[调整前的工作区](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01456391ba2bcafc25c228e39490e556efb4dfd5)
- **渲染工具栏**：「显示相机」旁的「显示照片」会利用整行余量显示文字。窗口变窄时先收起照片文字，再把放不下的完整按钮收进更多选项。照片开关与下拉箭头分开占位，球谐显示箭头垂直居中。照片快捷键 **Ctrl+Shift+I** 和显示模式不变。[调整前的工具栏](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4f15c3390ea6aa6cb31e0c977bd4bb80b7524aad)
- 修复在 3DGS 和 2DGS 场景中缩放、绕转或平移时，整张参考照片可能碎裂或消失的问题。照片放在后方时，前景模型仍然可见。严格表面投影、拍摄相机标定和原始文件不变。另修复 Windows 裁剪验证结束后临时 PLY 文件仍被占用的问题。[此前的参考照片实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e93e3a97ad670f559ef3741586c323f2ded14e32)
- **转动视角时的照片叠加。** 开启“显示照片”后，按住鼠标拖动也会自动换图，照片核验完成后同步更新“相机照片”列表。用“锁定当前照片”可固定照片并自由环绕。整张场景参考照片分开处理实测表面和平面背景，避免前景跨过深度断层拉丝；仅在新露出的边缘使用相邻且颜色一致的低纹理背景作目视补齐，不作为测量依据。核对深度时请用严格表面投影。不会修改原图、位姿或模型。[此前的显示实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4f15c3390ea6aa6cb31e0c977bd4bb80b7524aad)。
- **在场景中对照整张相机照片。** 单击「显示相机」旁的「显示照片」，或按 **Ctrl+Shift+I**。默认整张参考照片随场景缩放、绕转；放到模型后方时，前面的模型仍然可见。只想看有深度支持的区域，可用右侧箭头选「严格表面投影」。没有可靠深度的部分仅供目视对照，不用于测量。两种模式都不会自动移动相机，也不改动或重训 3DGS／2DGS 模型。[视口实现](native/src/NativeViewport.cpp) [此前的严格表面叠加实现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d2fb76acaeee2a317fb636a6aab00375ae3729a)。
- **原始点云分块裁剪。** 在「场景 → 原始点云分块裁剪…」提取一个三维区域或不重叠的网格。分页时仍逐块读取原始 PLY、LAS/LAZ 记录，排除已删除点，保留源坐标和属性。结果可加为可携带的新图层或另存到新目录；取消或失败不修改原件。原有网格及高斯编辑不变。[操作说明、限制与命令行](docs/SOURCE_CLOUD_CROP.md)。 [实现提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9ce18e61a1cbf7369bb9976406860940c3d26414)。 E57 分块保留原扫描站名与位姿，工程树另列分块文件名。

## 2026-12-10

- **标定照片可叠加到多层半透明的 3DGS／2DGS 表面。** 只累计同一表面的可见度，继续核对深度、正反面及遮挡。没有可对齐区域时，在一旁明确标为「仅预览」，不移动视角。模型、「定位相机」、照片透明度和原图不受影响。只改显示，不改变训练或实测精度。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d2fb76acaeee2a317fb636a6aab00375ae3729a)

## 2026-12-09

- **保存工程会保留删点和裁剪结果。** 可编辑的点云、3DGS 和 2DGS 在保存、另存并重开后保持裁剪结果，原模型不会被改写。含裁剪记录的单文件工程需要新版打开；旧工程仍可读取。只想交付保留点时请另行导出裁剪 PLY。后台任务写入时仍只更新恢复工作区，不替换已保存的单文件工程。[工程与兼容说明](docs/PORTABLE_PROJECTS.md)

- **绕转时标定照片与模型保持对位。** 3DGS 和 2DGS 用可见的显示深度把照片重投影到相符区域，不再把平面照片插在场景中。遮挡或缺少深度的区域仍显示模型。前后图层、不透明度、归档原图及「定位相机」处的完整对照仍各自独立。只改显示，不重训、不修改模型，也不用于精度测量。[视口源码](native/src/NativeViewport.cpp)

- **在中文、日文路径下保存训练检查点。** 修复 Windows 旧版 PyTorch 把已存在的目录误判为不存在的问题；3DGS 和 2DGS 均在原路径保存定时检查点。写入失败不会替换上一份完整文件。完整状态仍按原有暂停、续训和兼容性核验流程处理；保留的 PLY 或旧式定时文件不等于完整续训。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/56f2bf4afecf155a213c094d12bfdea5d4024070)。

- **场景照片叠加不再跳视角。** 3DGS 和 2DGS 都在场景参考面上显示核对后的标定照片。旋转、平移、缩放或换照不会自动切到拍摄相机；「定位相机」单独保留。参考面仅供显示，不代表实测表面，也不需要重训或修改模型。 [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14108f8c19f44779939ea6107207a863491bf17e)

## 2026-12-08

- **打开照片位置。** 在「相机照片」侧栏选中照片，点击「查看原图」旁的文件夹图标，即可在资源管理器中选中这台相机绑定的照片。训练任务定位到已核实的原图档案；照片缺失或被替换时，不打开同名文件。预览、模型和照片文件保持不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a9e135d2f22b314592d265826b99fa56f7d1a252)。

- **相机原图适应侧栏。** 点击「查看原图」或双击相机牌时，按原比例显示完整照片；调整侧栏大小也不会把照片裁成局部。仍使用更清晰的图像数据，原图文件和标定照片叠加不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98e6db0eab48dcf133ad706f047a92f624e552b7)。

## 2026-12-03

- **工程重开后可继续导出测量点云。** 另存后立即打开同一图层的新副本时，视口会载入最新的工作文件；可见点云和「导出模型」不再停留在旧会话。[此前实测的源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/176b724e0a2ad7616a57a4b56f6ba86103426e95)。

- **损坏的 LAZ 不再带退出工作台。** 解码前先核对压缩分块表，在独立后台进程中处理外部测量数据；取消或编解码失败时不改变当前图层、工程和既有输出文件。[格式说明](docs/LAS_POINT_CLOUDS.md) · [首次发现问题的源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fea61f03cd96c90986ee9ef3b1b11bb7dad467ce)。 编解码器随软件交付，桌面用户无需安装用于独立验收的 Python 工具。

## 2026-12-02

- **LAS/LAZ 点云读写。** 菜单或拖放导入标准非波形激光雷达数据，按 RGB 或强度显示，从完整源点导出 LAS 或无损压缩的 LAZ。可搬工程保留原始整数坐标、比例、偏移和测量属性；不支持的记录或中断的写入不会静默覆盖数据。[格式与边界](docs/LAS_POINT_CLOUDS.md) · [升级前的读写行为](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2c91e2556ce2029a653db46c12b1f4333078a6d8)。
- **批量高斯 GLB：** 在「所选模型」或「全部可见模型」中可为每个对象导出独立 GLB，保留共同场景位置、变换、裁剪，以及 3DGS 椭球或 2DGS 盘面的外观。显式选中的隐藏对象只计入「所选」。默认格式仍是 PLY；尺度未知或无法保真时整批不写出，不覆盖已有文件。[格式与查看器兼容性](docs/GAUSSIAN_GLB.md) · [文件及画面对照用例](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8d5b1754f81639ccbfc6e4e7e9eb9846557ad25a)。


- **XYZ/CSV 点云导入。** 工作台导出的标准文本可直接导回；外部文件可预览并指定坐标、颜色和强度列。工程保留原始测值与缺测标志；取消或坏行不会追加半个模型。现有六列导出布局不变。[操作及边界](docs/TEXT_POINT_IMPORT.md) · [升级前的导入入口](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2b00eef5d31b1d667d3af32815afd5a1a61d120c)。 模型文件窗口列出六种扩展名时，切换语言或主题仍会保留手动调整的宽度。

- **E57 多站激光扫描：**按站导入并单独显隐，工程保存重开后保留原始位姿、双精度坐标、RGB 及原始强度。可切换「按强度显示扫描站」，区分零值与缺测，不改源文件。取消或出错不留下部分导入。分页预览仍为只读，已有磁盘预览缓存首次使用时重建。[范围与操作](docs/E57_STATIONS.md)。
  [升级前导入入口的对照源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa7df18c79e27a752ef8f77f03fa4c9c49ce60c0)。

- **模型导出：** 高斯 GLB 保留形状、朝向、不透明度和球谐外观，不再只保存中心点。3DGS 使用标准椭球；2DGS 保留真实盘面，两者均可在工作台重新打开。其他查看器读取 2DGS 需支持[盘面扩展](docs/GAUSSIAN_GLB.md)。不猜测未知尺度，不近似不支持的外观。普通网格／点云 GLB 和所选／可见模型的 PLY 批量导出不变。
  [高斯 GLB 实现源码 (939060d)](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/939060d6e7ea221044bfa23b0d245688272c4086).

## 2026-12-01

- **多模型导出的大字号布局。** 窄窗口或放大界面时，范围与输出目录表单自动换行并靠顶部排列；选择父目录的按钮不再挤占路径输入框，缩放窗口不改变已选范围或路径。

- **一次导出所选或可见模型。** 「文件 → 导出模型」（Ctrl+E）可将多个模型写入一个新目录。每个模型保留独立 PLY、共同场景坐标、名称、裁剪、高斯属性与引用的贴图；取消、素材缺失或无法保真转换时不发布部分结果。原来的单模型格式和工程保存方式不变。[原单模型行为对照](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/09e1a430120556e771736c653b024cca29f552a7)。

- **Windows 安装包校验。** 发布前下载校验遇到临时服务错误（HTTP 502、503 或 504）时，会对同一个 ZIP 最多重试三次。文件标识、大小和 SHA-256 仍须全部匹配才能交付。此项只改变构建验收，不改变桌面自动更新器或工程格式。
  [此提交已复现原故障](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa5fb08abe518f8dce3d7bdc4eb2c7278615a2f9)；专项通过不能替代完整安装验收。

## 2026-11-30

- **密集拍摄的相机显示。** 蓝色相机框按机位间距留白，选中照片以暖色轮廓突出。可在「视图 → 相机显示 → 相机大小」输入数值，或用 Shift + 滚轮单独调大小。缩略图和点选范围跟随同一像面；不改原图、标定或训练数据。

- **相机框随场景缩放。** 透视视图中相机框近大远小；正交视图中，同样大小的相机框
  不会仅因前后位置不同而改变大小。放大或缩小时，蓝色相机框、选中轮廓、照片缩略图和
  点击区域同步变化。不改变相机位姿或训练数据。

- **修复旧版 PyTorch 上的 3DGS 和 2DGS 训练启动。** 照片缓存和优化器的存储统计现在兼容
  PyTorch 1.12.1／Python 3.7 和新版环境，避免相机配准成功后因缺少 `untyped_storage`
  而在首轮迭代前退出。共享同一块内存的张量仍只计一次；不改变训练参数、内存预算或用户环境。
  [实现提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ccbcc4b6cdb36623584dd35818599b3d3a461b28)。

- **整个工程保存为一个文件。** 保存或另存为默认生成 `.gsw`，内含托管数据、链接的数据集、
  所有模型及其相机旁文件和纹理。只移动这个文件即可重新打开。旧 JSON 加目录工程仍可打开，
  转换后保留原件；写入不完整时不会覆盖上次保存。[格式与限制](docs/PORTABLE_PROJECTS.md)。
  [实现提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98382c919b444b2087ec0ca06c5c595b0d18e4d2)。
  扩展名已是 `.gsw` 的旧 JSON 工程仍可原地保存并恢复训练；使用“另存为”才转换为单文件包。

## 2026-11-29

- **主菜单键盘操作。** 在工作台主窗口按 F10 可打开首个可用菜单，使用方向键导航，
  按 Esc 返回。打开菜单不会执行命令，也不会改动模型或训练任务。
  模态对话框和带修饰键的快捷键仍按原方式处理。
  [实现源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/18002cedd3dd77d5ea52fbff75e99e328c57f9a4)。

## 2026-11-26

- **修复：已完成检查点的照片关联。** 重新打开保留为内部检查点的 3DGS／2DGS 结果后，
  即使导出失败，也可以查看所属任务的已核实原图并使用标定照片叠加，无需重训。
  任务归属不匹配或有冲突时仍不会借用其他照片。

- **新增：相机标签与标定照片比较。** 可在相机牌显示照片名称和引线；拥挤时优先显示
  选中项。也可从标定相机位姿叠加核实过的照片，选择模型前方／后方、不透明度及锁定
  当前照片。关闭叠加可返回原视图。3DGS、2DGS 和有明确归属的训练预览共用此功能，
  不修改模型或训练。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fc8074a8d0909daecb27ba4c9e5db310ab06fd42)
- **照片兼容性：**仅比较能核对针孔标定的图像。注册／去畸变图与「查看原图」
  分开管理，无法核实或不匹配时不会拿其他照片替代。

## 2026-11-25

- **修复：列表和表格的隔行底色。** 媒体导入列表和任务记录的普通行在深浅主题下
  使用统一底色。选中、悬停、键盘焦点和任务状态的提示保持不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fecf2b5e697c42dccadc59d5fee0194efbd87349)

- **修复：Python 3.8 下无法查看原图。** 3DGS／2DGS 共用的照片核对兼容现有训练环境，
  无需升级 Python 或重新训练。原图与路径仍按原有规则核验。

- **修复：滚动条贴住表单控件。** 原生表单、列表、表格和面板在内容与横向／纵向
  滚动条之间统一留空，100% 界面缩放下为 8 个逻辑像素，随缩放调整。滑块原有
  宽度与操作保留，留白不占用按钮。Windows 验收与本地交付另行记录。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5e56686832be65ae1f655985640c678e77473179)

## 2026-11-24

- **修复：任务预览可查看原图。** 3DGS／2DGS 在训练中，以及暂停、取消后保留的预览，都可从该任务自己的数据集查看对应原图。不能核实原图时不会用同名训练图代替，也不用重训或改动照片。

- **修复：工程栏选择。** 卸载最后一个模型后，单击某一行不会误选整棵工程树；点击空白可取消选择，Ctrl+A 只选模型行。原始模型文件不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/516af6cee79879f61b91b3f422453636bbdd2df2)

## 2026-11-23

- **相机牌与实拍照片。** 视口用小型蓝色相机牌显示位置和朝向。实拍缩略图、
  完整视锥和按记录顺序连线可分别切换；可从相机牌查看对应照片，也可从照片
  定位相机。仅从绑定数据集读取可核实的图像，缺失、变化或无可靠关联时保留
  蓝色相机牌。相机标定、模型变换与训练不变；编译、运行验收、发布和安装分别记录。

- **Windows 托管预览：**新增独立启动包，首次在空目录中从固定启动器启动；开启自动下载后，正常退出时应用已校验的新版。经典向导版只检查预览更新，仍从官方发布页手动运行 Setup，不会在退出时自动启动下载来的安装程序。正式签名通道不变。[更新说明](docs/NATIVE_UPDATES.md#github-preview)

- **修复：** 独立 COLMAP 重建及 3DGS／2DGS 的稀疏准备阶段中，迟到的旧快照不再替换较新的点云预览。新快照允许正常减少点数，验收后的最终点云优先显示。不改变重建和训练输出。
  [修复源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4d5d8196160bdd7c54b0efdd0f7678e25c8e306e)

## 2026-11-20

- **网格设置与视口详情：**勾号、下拉箭头和数值增减箭头改用矢量图标，保留原控件与键盘操作。
  视口详情使用当前语言的界面正文字体，原始任务日志仍为等宽字体。不改变模型坐标或网格数值。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b444467292723a0fe45e7692502ede69cd4c1cc7)。远端验收和桌面交付另行记录。

- **Windows 预览版更新：**向导安装和未接入正式信任源的托管安装均可检查本项目不可变的 GitHub 发布。开启自动下载后，已校验的新版在正常退出时安装；取消退出、包损坏或被 Windows 策略阻止时保留旧版。不要求商业代码签名证书，正式签名通道不变。[更新说明](docs/NATIVE_UPDATES.md#github-preview)

- **稀疏重建预览：**关联数据集时即显示场景工具栏，首张点云快照不会把视口和属性栏向下挤；尚不可用的编辑操作仍禁用。连续稀疏快照沿用第一张有效点云的网格基准，点云真实范围照常更新；仍可导航和切换到世界零平面。本条为源码变更，不代表已发布或安装。
  [修复源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6de4af73b99a8132f31eb333bd8db5e54bd0478c) · [回归诊断源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fbecef12c4cf958a2660c1bf6cc9bd9ff8a918b6)

- **新增（已实现；远端验收待完成）：**3DGS／2DGS 训练和适用网格／深度／贴图流程
  共用只读重建质检。分开核对原始输入、所查分组注册图和已验证训练清单，可筛未注册
  照片、查看原图及切换可核验分组。有有效位姿时只在独立稀疏预览中定位并可返回，
  不跳到无来源关系的主模型。缺失、歧义、过期来源明确提示；不启动生成、不写工程或
  原数据，不改准入门槛、预设、续训及规范相机网格限制。含三语即时切换及有界异步读取。
  逐图误差、未支持的畸变相机定位仍不可用。见[范围与验收](docs/RECONSTRUCTION_QUALITY.md#read-only-image-review-2026-11-20)。
  此变更未公开发布，也未替换本机软件。
  后续保护修正空目录的取消传播，歧义身份不冒报未注册，重查预览根目录链接，并将按需
  解码限制为单图可取消队列；仍需对应源码的远端重验。
  质检相机快捷入口不能以第一个相机代替所选行；异步定位保留点击时的视角。窗口回归
  同时核对原图真实像素、150% 窄窗口和过期上下文隔离。
  独立预览明确标注显示中的稀疏点子集、相机数和只读状态。
  修正真实窗口筛选失败：筛选项和分组项显式保存字符串身份，不依赖有歧义的 Qt 重载。
  关闭或隐藏质检后不再触发延迟初检或轮询；验收夹具使用显式构建临时目录。
  相机回归按 COLMAP 世界到相机约定计算期望，并记录中心、朝向、上方向数值；0.0001 容差不变。
  锁定相机的 SfM 准入标为不适用；旧模型有评估划分或自定义图像目录而缺少可信训练清单时，不推断训练成员。
  [筛选修正源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/68bc3b7a263e6f260f454eb0c1d2a5dc8e7bf0dc)。
  [逐行导航保护](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ae81c54508b7d17f1ae86831c72428805b95df65)。
  [实现源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/87116348a54d719f2556cbddbd1913aa759313b6)。
  [只读保护与所选网格来源修正](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ca6dd21c200c8395bc81b1065845b3ad39f00ebf)。

## 2026-11-18

- **发布：**[11 月 18 日原生预览版](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview.20261118)
  的 Windows 安装包包含实时训练观察和可选的 LichtFeld 投影。[11 月 17 日版](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview)
  仍可下载。两版都只提供手动下载，不开放公共自动更新。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/390847cdc1238db7a1025eb417672e9c4dac95bf)

- **修复：**Windows 原生包补齐了 3DGS／2DGS 实时训练预览所需的后端模块。
  构建前新增来自实际打包目录的独立导入检查，原有安装包验收继续执行。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9c6b00ce898c97761359c48e52a1cb436cfddfb3)

- **修复：**Windows 上重连运行中的批任务，或向它发出暂停、取消请求时，若读取批任务租约
  遇到短暂的文件共享冲突，会有限重读并重新校验进程与会话身份。租约仍不可读或已关闭时，
  不发出命令。原有超时不变；完整 CI 和交付另行记录。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3e230eff66db5d535d1a95da5128e82767f2afde)

- **发布：**[0.3.9 Windows x64 原生预览版](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview)
  提供 Setup 手动下载和 SHA-256 校验文件。这是通过验收的 11 月 17 日构建，不含下方较新的
  训练预览改动。安装包未签名，未开放公共自动更新通道。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/726f32a42ea807e2df32255ce235706e23f4e139)

- **训练预览：**3DGS／2DGS 实时观察绑定任务、输入数据和训练坐标。原生视口校验
  快照哈希，恢复观察时接最新帧；2DGS 保留双尺度。独立 GPU 样本验证了自由导航、
  模型更新、实际增密／删点和完整状态恢复。不代表完整 LS 渲染器、CUDA／OpenGL
  共享缓冲或发布验收通过。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/645872411c0ec7369f9c6c0990665c7fc7730208)

- **实验功能：**[LichtFeld 训练预览投影](docs/LICHTFELD_VISUALIZATION.md)
  为兼容的 3DGS 训练观察提供可选的移植投影与覆盖范围限制。默认关闭，退出不保留。
  不修改训练、原模型或导出；2DGS 和 Full Mip-Splatting 保留原生路线。这是第一段源码
  移植，尚不是完整 LS 渲染器或已通过 GPU 实训验收的安装版。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c0560be52a28187867c9cbbb1602c150ff6e70da)

## 2026-11-17

- **更改：**[原生软件更新](docs/NATIVE_UPDATES.md)在启动约 10 秒后静默检查，
  此后每 4 小时检查。开启自动下载后，运行期间只下载和验签，正常退出才安装。
  不强制重启，不改训练任务的退出保护；固定启动器和签名校验不变。
  本次变更不启用公开更新源。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/726f32a42ea807e2df32255ce235706e23f4e139)

## 2026-11-16

- **已实现：**[受管版首次安装](docs/native_auto_update/FIRST_INSTALL.md)先核验引导包，
  再通过现有签名更新流程安装到新目录。拒绝已有目录，不迁移旧版。本次源码变更
  不发布公开安装器，也不启用生产更新源。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/499e9ae963eb586612ca70af247d81e1e560681e)

- **首装下载：**复用已验证的元数据 HTTPS 客户端，首次安装不再依赖 Schannel 的隐式外发凭据。
  保留签名安装包校验，已有安装的更新路径不变。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d52c290eb3536ace94ebeb1ef5b944b9707a048)

## 2026-11-13

- **修复：**开启「视图 → 显示帧率」后，点云、网格、3DGS 和 2DGS 视口停止操作也继续绘制，
  显示实测 FPS；关闭后恢复按需绘制。隐藏、最小化或暂停预览时不持续刷新，训练预览的刷新
  限制不变。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3f146c26bcbf7864bc02e0605789ee3d849d5239)。已实现，远端验收与安装包校验另行记录。

状态：**已实现**，远端验收另行记录；本次不公开发布或更新本机安装。

- **改进：**原生视口直接采用 SIBR Core 的 60 帧间隔计数核心，活动时显示
  实时帧率与平均呈现帧间隔，例如 `125.00 FPS (8.00 ms)`。窄视口优先
  显示 FPS，详情保留间隔。点云、网格、3DGS 与 2DGS 预览共用统计。
  间隔不是 GPU 执行时间、屏幕刷新率或训练速度。
- **新增：**「视图 → 显示帧率」默认开启并记住选择，只控制显示。保留空闲、
  等待及预览暂停的状态，不启动持续重绘。
- **兼容性：**不更换渲染器，不修改训练、工程格式或更新器。固定版本的
  Apache-2.0 SIBR 源码及声明随对应源码和二进制分发。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/050672c6884ccf74502bb9266546be2b501fa9cf)。

- **修复：**150% 界面缩放下，视口状态区不再给不在同一行的导航控件预留宽度。
  窄视口保留完整 FPS；放不下时只留详情按钮，平均帧间隔仍可查阅。Windows
  构建探针也已补齐 SIBR 头文件依赖。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/92ac8101cf178ba913c9bfe92f40f0fe447b1121)。

## 2026-10-30

状态：**已实现**；此节是源码记录，不是发布或安装回执。

- **调整：**恢复按日期整理的中、英、日更新日志及首页入口；将持续维护日志列为项目共用
  规则，并同步到 Codex 项目分叉聊天。文档校验同时检查三语历史、日期、源码引用和首页入口。
- **修复：**任务栏重新启动信息从正在运行的程序资源读取显示品牌，同时保留固定启动器
  作为启动目标。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e1ec20a69f7a44523bc747fbbb71000984864684)。
- **改进：**自动外观、空闲时的暂停和不可用的继续菜单项，通过可访问性接口提供原因说明，
  避免只显示无法使用的操作。[外观说明](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa09ab26ba637387f3b1049dc11492916cce2b11) · [暂停／继续说明](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d87343fa215389815c6cf037aef85153a5bf6b91)。

## 2026-10-29

状态：**已实现**；验证和交付仍以单独记录的对应源码版本为准。

- **调整：**产品显示名称改为 **Gaussian Splatting Workbench**，保留原有程序文件名、设置键
  和应用标识的兼容性。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b0aacf85bb5e87b82b6bfcde0ce0a6ba5728b93b)。
- **改进：**初始化和批处理表单在受限窗口内更一致地适配；补充字段可访问性和任务状态说明。
  [表单布局](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c170af833aa8b35bed560da0a403d1160b4657c0) · [字段与任务呈现](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c3e667a249e0de1b4384aa3d97d29172e08a474b)。
- **新增：**独立恢复入口及显式重新验证的恢复选项；下载开始前检查可用空间。
  这些更新组件不代表已开放公共签名更新通道，也不证明完整首次安装／更新流程已验收。
  [恢复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3ed5a4857ded622e9c188847494bc4d2c59ed650) · [空间预检](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9db10d37bb0e9d2ce60d38d91c573dab530a6d2e)。
- **文档：**加入真实 3DGS／2DGS 训练阶段与原生界面操作视频，明确说明使用合成输入和
  已保存阶段回放；演示不作为重建画质、精度或性能基准。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7222c1203ebdc791d89d02768baf81cf27275915)。

## 2026-10-28

状态：**已实现**；隔离组件检查不等于整套软件或公共更新通道验收。

- **改进：**初始化内容可在受限窗口内滚动，保留底部操作按钮可达。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa1c39fe2fcf5cacd3bb39e266a2b0bc10dc9b7b)。
- **新增：**默认静默的**帮助 → 软件更新**界面，支持三语即时切换。联网仍需兼容的可信引导
  组件和已配置的签名更新源，不表示已有公开服务。[更新界面](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/55064f8c5c5b26d99f6feab1d063423e20af1e7e) · [主程序接入](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ce3e4e044647dfd59a9508674f77c2ed5db74320)。
- **安全：**加强完整压缩包／源码验证、长 Unicode 更新路径、离线启动检查和显式回退验证。
  这些保护不构成生产签名或公共更新源批准。[路径与回退](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa1c39fe2fcf5cacd3bb39e266a2b0bc10dc9b7b) · [离线启动与源码证明](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ce3e4e044647dfd59a9508674f77c2ed5db74320)。

## 2026-10-27

状态：**已实现**；存在源码提交不代表已有桌面安装完成更新。

- **新增：**随工程保存的自动／固定网格间距、网格／坐标轴可见性、显示单位和只读视口详情。
  用空闲／等待状态替代过期 FPS；显示设置不改变模型尺度，也不代表重建精度。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d9e1d361fa5daee23617852bcacf11cd64156d50)。
- **修复：**隐藏最后一个可见模型时保留画布布局和参考平面，避免改变视口尺寸或重置参考基础。
  [画布布局](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6ea81a50c0f8641c03056d9f5fa0922096ec8d70) · [参考范围](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/17cef1e1222b07c7e4109de59deab5a3e4294d7d)。
- **新增：**固定原生启动器和经校验的版本目录原子发布；后续修复快捷方式选项保留与活动版本
  指针替换。正在运行和用于回退的版本，与新准备的版本目录相互独立。
  [启动器与发布](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8653293e4ce7209ce9396cc597a89e199ead4da4) · [快捷方式保留](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/32f8e8d904ea462d5ace2717211170fb54466045) · [原子替换](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/87a797bd2fe5072df1a72e5587414841f62ee494)。
- **修复：**worker 原子发布状态文件时遇到 Windows 短暂文件共享冲突，采用有界重试，
  不再立即失败。[源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b87448ece4bb5664b713881a00ebd553bebb085e)。

## 2026-10-26

状态：**已实现**；后台渲染检查不替代录屏所示前台异常的实际复测。

- **修复：**静态高斯对象拾取改用只读路径；混合模型选择、叠加层独立处理并恢复 OpenGL
  状态和像素读回，选择操作不应修改模型数据或其他模型的渲染状态。
  [高斯拾取](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c8901e2ff70845d23f97a724da34afe8d6552bb6) · [混合模型状态隔离](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14be3f9aba02d166a5f25db817f67887c5c6cb0f)。
- **修复：**翻译生成统一由共享资源目标负责，避免多个使用方在语言切换时并行读取未完成的目录。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d8df7867e475e4f271eb9c1a505895c6c47b8d90)。

## 2026-10-25

状态：**已实现**；不据此承诺通用加速比例或内存硬上限。

- **改进：**隐藏模型保留坐标身份，视口重绘和资源调度按需进行；隐藏数据推迟不必要的 GPU
  资源申请。[按需调度](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/253b35fec2ebea58822066ce2b280129745f8207) · [隐藏数据资源](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/68186326266ef9cd6abc7a3a0294e4599cc630e9)。
- **修复：**磁盘分页数据导出时保留原始数据来源；包启动检查隔离旧运行残留，不接受过期文件。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bd521628558d62612c8d077df0bd6a655fd70f03)。

## 2026-10-24

状态：**已实现**；这些查看控件不会自动配准或合并独立重建。

- **新增：**工程树逐模型眼睛按钮，显示／隐藏状态随工程保存；名称选择与可见性更新保持分离。
  [可见性控件](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b7c91307813c46b9258d48e2fdb3c9c365cee3a0) · [保留选择](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3552eb20374f321cf19a60dbb352681d05761597)。
- **调整：**采用 Blender 衍生轴向导航：点击轴进入对应正交视图，从轴向视图自由旋转时恢复
  透视；平移和缩放保持当前投影，移除中心投影切换控件。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4627ae3db353f027dbb01e695d0563f3e8ac6ea5)。

## 2026-10-23

状态：**已实现**；实验性方法执行不等于最终画质或独立几何精度验收。

- **新增：**完整源数据的 3DGS／2DGS PLY 变换烘焙，保留属性保真度。不支持的非均匀变换
  与方向球谐组合明确拒绝，不静默近似；双尺度 2DGS 不添加虚构厚度。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0a7116bba76ee83ad53b0567df91e60e5f079dba)。
- **新增：**默认关闭的实验性质量计划及 Mip 感知交付。3DGS／2DGS 共享工作流身份和遮罩／深度监督，
  但不会把体积方法直接当作等效的面元算法；MCMC 仍需独立验收，在桌面选择器中不可用。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bc09c7dbe3b103c7b54617b123bd5a89ee1d4120)。
- **修复：**处理等价 Windows 结果路径和持久元数据共享，避免已记录的成果发布／暂停失败。
  [源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0bbea50994a0dea6431672977887d6fc5b9bc470)。

</div>
