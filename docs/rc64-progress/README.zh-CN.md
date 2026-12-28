# 2026-12-28 进度 · RC64 源码候选

**[RC64 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/86c26fc0435e49e3efb08aefac1920f5e6191027) 是本轮后续验证的优先版本。** [上一页的 RC63 记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fc420a6573a693189e0e40b6a52b798e8baea410/docs/rc63-progress/README.zh-CN.md)和旧版文件保持原样。本次未安装、发布或更新快捷方式。

| 用途 | 公开分支与提交 | 验证范围 |
| --- | --- | --- |
| RC64 累计源码 | [cloud/gsw-rc64-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc64-20261228) · [`86c26fc0435e49e3efb08aefac1920f5e6191027`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/86c26fc0435e49e3efb08aefac1920f5e6191027) | 旧计划、常规导出、原生无窗口重开 |
| 同一提交的坐标列修复 | [cloud/gsw-rc64-geometry-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc64-geometry-20261228) | [两个 Python 入口的修复前后对照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86c26fc0435e49e3efb08aefac1920f5e6191027/docs/validation/rc64-ply-position-fields-2026-12-28.zh-CN.md) |
| 原生读取器重名保护，**未合入** | [cloud/gsw-rc64-native-ply-axis-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc64-native-ply-axis-20261228) · [`acdde00c46cd67c40346de8bc49df9ba6083faaf`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/acdde00c46cd67c40346de8bc49df9ba6083faaf) | [同一探针从 3/12 到 12/12](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/acdde00c46cd67c40346de8bc49df9ba6083faaf/docs/validation/rc64-native-ply-axes-2026-12-28.zh-CN.md) |
| 控制点求解及重新准备，**未合入** | [cloud/gsw-rc63-control-reprepare-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc63-control-reprepare-20261228) · [`59eb0ca9`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/59eb0ca9b26a09fc09ad15302066d16420e1a79a) | [独立检查与另建批次步骤](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md) |

RC64 的 Git tree 为 `2437f7f7e2e4f7da74a24252d3e9e1e65a7ee3a8`，唯一父提交为 [RC63 `76daaa11c4c533ffd4dc6b5d719c22c2621361cd`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/76daaa11c4c533ffd4dc6b5d719c22c2621361cd)。继承 RC63 的法线旋转修复。记录坐标导出和模型定尺度现在使用唯一的顶点 X、Y、Z 列，保留原字段名和顺序。两条 Python 路径都会拒绝同轴重名。

## 使用前请核对

- **RC64 原生读取器仍取首列。** 只交换 `X` 和 `x` 两列的顺序，原生加载和全源遍历读出的 X 范围从 1000–1200 变为 10–12。Y、Z 同样复现。含冲突的旧文件不能靠改变列序修正。保留原项目、原模型、旧程序及结果，在原始资料中核实正确坐标列和单位后另建每轴唯一的副本。上表的独立保护候选会拒绝有冲突的文件，旧工程内对应图层可能无法加载。尚未验证工程级保存及重开。
- **几何评价对混合大小写坐标的兼容验收仍待另项完成。** 此处的重开只覆盖原生 PLY 数据读取，不证明几何比较入口支持同一文件。
- **控制点标签冲突仍可能漏检。** RC64 沿用旧求解器。旧例漏掉的 16 mm 残差超过 10 mm 容差。计划能打开不代表检核合格。须按上表独立步骤从原始资料重算、逐对核对，合格后另建新版本和批次。不要改写旧解、指纹、计划、结果或检查点。对已漏旋转的旧法线也应从原件重新生成，单纯再次保存无法补回。

## 本轮实测

使用 Linux CPU 合成数据。Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3。原生探针使用 GCC 14.2 与 Qt 6.8.2，调用 [PlyPointCloudLoader](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86c26fc0435e49e3efb08aefac1920f5e6191027/native/src/PlyPointCloudLoader.cpp) 的 `load` 与 `visitSourceGeometry`。只创建 `QCoreApplication`。

- **锁定计划**　RC62 和 RC63 分别用四张合成图片执行 `solve`、`create-version`、`preview`、`create-plan`。RC64 经 `inspect`、严格重开与重新预览，两个原目录及两个迁移副本都通过。每批 18/18 来源摘要、4/4 任务身份、数据及计划摘要均一致，两个旧目录各 27 个文件未变。3DGS 和 2DGS 各取种子 17、23，每项尝试次数为 0。拒绝照片变化、计划与状态摘要不一致、配置错配、独立控制分支来源不符或求解记录无法重放的副本。
- **常规导出**　分别对比 RC62 与 RC64、RC63 与 RC64。每组包含点云、网格、2DGS、3DGS，记录坐标写出与旧结果再次保存两个阶段各有 12/12 个文件逐字节相同。三角网格同源定尺度包每组 8/8 文件一致。从旧归档的原件另建版本，输出 PLY 相同，输入路径、文件名及关联摘要随来源变化。过期模型摘要、后端维数冲突和覆盖旧输出请求均被拒绝。
- **原生重开**　从 ASCII、小端和大端三种编码分别准备 `X/y/Z` 点云及网格，生成裁剪后的毫米导出和三倍定尺度输出。12/12 份在原生读取器中通过坐标、范围、单位比例、RGB、网格面及 UV 检查。三版各五份常规输出共 15/15 通过。六份冲突样本另计，RC64 均读取首列，独立保护候选均拒绝。候选重复读取上述正常文件仍为 12/12、15/15，合成样本目录 115 个文件的 SHA-256 不变。

几何独立分支此前的 28/28、31/31 属于原验证，本轮未重新累计。未做 Windows、完整 GUI、硬件 GPU、完整构建、安装、真实训练或优化器恢复。没有实景精度认证。
