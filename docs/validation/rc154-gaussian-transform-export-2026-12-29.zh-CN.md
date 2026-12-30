# RC154　工程重开后导出 2DGS 与 3DGS 场景坐标

**16/16 个合成工程通过，失败 0，跳过 0。** 共核对 60 条导出记录。未发现需要修改产品的数值偏差。[RC152 固定源](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/c0ef189a3c04e10eb2cefe1f5e280eaec7aa7c37) · [导出约定](../GAUSSIAN_PLY_BAKING.md) · [逐例实测与 SHA-256](rc154-gaussian-transform-export-2026-12-29.json)

## 选择导出方式

**中文**　普通 Gaussian PLY 没有相机定尺度旁文件时，用「导出模型 → PLY → 场景坐标」另存新文件。需要保留非零方向球谐时使用等比缩放。非等比缩放会被拒绝，可保留原坐标或调整变换。2DGS 仍只有两个尺度。保留原件和工程。带来源记录的模型仍须使用记录路线，SPZ 不支持烘焙场景变换。本次仅做 Linux CPU 合成文件验证，未测实际渲染、Windows、GPU 或训练。

**日本語**　カメラのスケール記録が付かない通常の Gaussian PLY は「モデルのエクスポート → PLY → シーン座標」で別名保存します。方向依存の球面調和係数がゼロでない点を残す場合は均等スケールを使ってください。不均等スケールでは出力が拒否されるため、元の座標で出力するか、変換を見直してください。2DGS のスケールは 2 軸のままです。原本とプロジェクトを保存してください。記録付きモデルは専用の経路を使います。SPZ はシーン変換のベイクに対応しません。Linux CPU 上の合成ファイルのみを検証し、描画、Windows、GPU、学習は未検証です。

**English**　For ordinary Gaussian PLYs without camera-scale records, use **Export Model → PLY → Scene Coordinates** and a new filename. Keep uniform scale when retaining nonzero directional SH. Nonuniform baking then fails explicitly. Export original coordinates or revise the transform. A 2DGS surfel retains two scales. Keep the original model and project. Recorded models require their existing route. SPZ cannot bake scene transforms. Synthetic Linux CPU file checks only. Rendering, Windows, GPU and training remain untested.

## 覆盖的真实路径

本轮对 [RC104 的 SPZ 往返](rc104-gaussian-spz-roundtrip-2026-12-28.zh-CN.md) 和 [原生既有测试](../../native/tests/ModelExportTests.cpp) 之外的组合做验证。用 [C++ 探针](rc154-gaussian-transform-export-2026-12-29.cpp) 调用 `WorkspaceDocument` 创建工程、加载普通 PLY、设置场景变换、保存、复制并重开 `.gsw`。按已加载模型完整中心构造导出选项，直接调用 `exportModelFile`。通过 `PlyPointCloudLoader::load` 和 `visitSourceGaussians` 重读，核对原始记录、维度及 CPU 端预览系数的通道映射。未启动桌面窗口或执行屏幕交互。

每项以四个非对称中心、各向异性半径、不同的 wxyz 四元数和透明度生成新文件。XYZ 为 double，显式声明 cm，场景换算倍率为 1。交叉组合为两轴和三轴、二进制小端 float 属性和大端 double 属性，以及下表四种情形。存储位宽与字节序是配对测试，未枚举所有组合。

| 情形 | 每轴缩放 | 实测 |
|---|---|---|
| 相似变换 | (1.75, 1.75, 1.75) | 4/4，旋转后核对主轴、对数半径及 1 至 4 阶方向球谐 |
| 等比镜像 | (−1.75, 1.75, 1.75) | 4/4，验证反射方向、协方差和 2DGS 有向法线 |
| 仅 DC | (1.5, 0.75, 2.25) | 4/4，按变换后的协方差校验，不要求非等比后的轴排序固定 |
| 保留或删除唯一非零方向项 | (1.5, 0.75, 2.25) | 4/4 保留时明确拒绝，已有文件未变且新路径无产物。按原始索引 2 删除该点后，验证掩码绑定、重开和原路径重试，输出 3 条 |

全部使用同一斜轴旋转，四元数与 (1,2,2,0) 成比例，平移 (0.75, −5.25, 3.5) cm。原始包围盒中点 (4.9375, 1.6875, 1.25) cm 是枢轴。即使删除决定边界的点，计算仍使用完整模型的枢轴。

## 独立数值对照

[Python 标准库脚本](rc154-gaussian-transform-export-2026-12-29.py) 直接解码二进制属性。以独立的有理数旋转矩阵和对角缩放构造 A，中心按 `p + t + A(x − p)` 计算。用四元数的 Hamilton 乘积旋转单位基向量，按各轴 `exp(2 × logScale)` 加权外积得到 C，再比较 `A C Aᵀ` 和输出文件重建的协方差。2DGS 只用切面两轴，另核对变换后两切向量的叉积及法向残差。

球谐用勒让德多项式显式求导和横向复数幂计算实基。对 38 个方向分别比较输入方向 d 与输出方向 `normalize(A d)` 的逐频带、逐颜色通道值，检查每组方向上的基矩阵满列秩及逐带范数。32 条有方向项的记录共 14,592 次标量对照。未使用渲染像素或拟合颜色。

| 最大绝对差 | float 属性，XYZ double | double 属性，XYZ double |
|---|---:|---:|
| 中心单轴，cm | 3.553 × 10⁻¹⁵ | 3.553 × 10⁻¹⁵ |
| 协方差单项，cm² | 3.539 × 10⁻⁷ | 3.553 × 10⁻¹⁵ |
| 2DGS 单位法向分量 | 3.500 × 10⁻⁸ | 3.331 × 10⁻¹⁶ |
| 方向球谐单带单通道 | 7.405 × 10⁻⁹ | 3.470 × 10⁻¹⁶ |

均为本次闭式样本的数值差，表中向上取整。具体判断阈值见脚本。未推断实测精度、视觉等效性或任意模型大小的稳定性。

16/16 直接导出与重开后的文件逐字节一致。原坐标对照保持源文件字节，变换后字段顺序、类型、DC 和 opacity 原始字节保留。16/16 拒绝覆盖源文件，16/16 在写入进度 99 时取消并保留已有目标，8/8 三轴模型明确拒绝 SPZ 烘焙。未自动删除任何模型点，掩码仅用于独立的合成对照。没有修改产品、实际工程、训练或原有工具。

## 复跑

Linux x86_64，GCC 14.2.0，C++20，Qt 6.8.2 Core 和 Gui 数学类型，Python 3.12.16。使用已核验的本地 SDK、libE57Format 3.5.0、Xerces-C 3.2.4、项目 LASzip 3.5.0、zlib 和 zstd 以链接原生文档与导出模块。无需下载模型。

```bash
bash docs/validation/rc154-gaussian-transform-export-2026-12-29.sh \
  "$RC154_ROOT" "$SDK_USR" "$E57_SOURCE" "$E57_BUILD" "$GSW_LASZIP_ARCHIVE"
```

[构建脚本](rc154-gaussian-transform-export-2026-12-29.sh) 默认在新临时目录编译列明的对象。可选第六参数只供同一原生源码、工具链和配置的可信对象目录。本轮核对同一个 native 树 `37afb77f24bea91b44079bbfa5ad34675d311c4f`，复用了 RC152 编译的 31 个对象，重新编译并链接验证入口，未重建整套桌面软件。交付脚本实跑生成的探针 SHA-256 为 `95eaf34ead07664cf914a4c81fb9a4f1c116af2755c850e64fba6a97bebc8772`。两次执行的 JSON 及其中全部输入输出摘要一致，原始 JSON SHA-256 为 `95839fb07d37c9633c18131733576ee987cce8f393038b5f7557eaee085f8df0`，通过数按不同用例计一次。
