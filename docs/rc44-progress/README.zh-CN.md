# Gaussian Splatting Workbench · RC44 进度

**2026 年 12 月 27 日 · 03:38 UTC 快照**

[查看 RC44 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/5f717649c58dab04e250d3a36e327dedfe3bd840) · [验证报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5f717649c58dab04e250d3a36e327dedfe3bd840/docs/validation/rc44-2026-12-27.zh-CN.md) · [机器清单](index.json) · [RC39 存档](../rc39-progress/README.zh-CN.md) · [RC34 存档](../rc34-progress/README.zh-CN.md)

**当前累计源码为 RC44，未发布、未安装。** [`5f717649`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5f717649c58dab04e250d3a36e327dedfe3bd840) 已合入固定相机照片位深提示。进度分支保留原有应用文件。要复查产品，请使用上方固定提交的源码链接。

[照片与像素](#照片与像素) · [版本变化](#版本变化) · [独立采样证据](#独立采样证据) · [尚未合入](#尚未合入) · [历史限制](#历史限制)

## 照片与像素

[位深专项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4708daabd37927c371e14fcd98d269662e73ac4e/docs/validation/rc42-image-channel-2026-12-27.zh-CN.md) · [`4708daab`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4708daabd37927c371e14fcd98d269662e73ac4e)。导入时读取 PNG 或 TIFF 文件头，位深和 EXIF 方向可各提示一次。请保留原图，核对训练实际解码的像素。

- **需要提示的 6 组**，RC43 提示 0/6，RC44 提示 6/6。另有 11 组普通输入，误报 0/11。
- **17 组均通过导入、CPU 准备与重读。** 4 组高位深彩色或带透明度的样本在解码时只剩高八位，2 组 16 位灰度仍在像素合成时被拒绝。提示不会自动转色、恢复低位或提供 HDR、ICC 变换。
- **RC44 导入选测 14/14。** 同一张带方向的高位深照片跨划分重复时，三项提示并存，测试集仍判为不独立。独立照片分支的 34/34 另计。两次选测均未包含单独填充 1 MiB 清单的用例。
- 方向提示 12/12，误报 0/5，冲突拒绝 3/3，投影 30/30。没有自动旋转、重标定或改写旧任务。无标签的方向错位仍可能发生，大批量额外读取成本未测。

## 版本变化

### [RC43 · 材质完整性与定尺度](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/27924b9b8126b5ddb955e29b2691c89dd558a90c/docs/validation/rc43-2026-12-27.zh-CN.md) · [`27924b9b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/27924b9b8126b5ddb955e29b2691c89dd558a90c)

第一父提交为[材质检查](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6797068345a2498ba7b3055dd17978051e14d920/docs/validation/rc42-material-mapping-2026-12-27.zh-CN.md) · [`67970683`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6797068345a2498ba7b3055dd17978051e14d920)，它直接接在 RC42 之后。第二父提交为[定尺度写出](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d16eb105cbae2ad5b79a3585c356451890a6e0f2/docs/validation/rc41-scale-export-2026-12-27.zh-CN.md) · [`d16eb105`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d16eb105cbae2ad5b79a3585c356451890a6e0f2)，包含[轴数摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/158cb1ea0d328f492fac6804abe1e520f6008c1a/docs/validation/rc41-scale-summary-2026-12-27.zh-CN.md) · [`158cb1ea`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/158cb1ea0d328f492fac6804abe1e520f6008c1a)。两项定尺度修复从 RC41 分出。

- SuGaR 几何与材质对照 7/7，含正常样本 24/24 个面角。漏面和漏顶点 3 组在预览前停止，缺少贴图或 UV 的 2 组保留已验证几何。关联测试 30/30。旧转换器未改，数量相同仍无法排除错序。
- 定尺度及导出 85/85。12 份 PLY 中 5 份修正了漏算的对数尺度，其余 7 份字节不变。6 次无效输入拒绝后均可重试成功。**只更新摘要不会修正输出。** 旧版漏算尺度或已截为全零的四元数，需要从保留的原模型重新导出。
- RC44 复查了 12 份导出、6 次拒绝及 6 次重试和 7 组材质记录，结果与 RC43 相同。85 项和 30 项是 RC43 的记录。

### [RC42 · 固定相机方向](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6c2e2c21cda28f3a5edefc0df8677025304ae13a/docs/validation/rc42-2026-12-27.zh-CN.md) · [`6c2e2c21`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6c2e2c21cda28f3a5edefc0df8677025304ae13a)

合入[EXIF 专项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ea13995a414c06309e2e2552ca7634fb0e8668a6/docs/validation/rc40-photo-orientation-2026-12-27.zh-CN.md) · [`ea13995a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ea13995a414c06309e2e2552ca7634fb0e8668a6)。固定相机接受 17 组，冲突拒绝 3 组。方向提示只进入日志和导入摘要。手算投影符合预期仍可能与实际解码方向错位。选测 33/33，模型分类 26/26，几何报告对照 9/9。

### [RC41 · 几何评价输入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0558a85de6cfca732ce45d28b4215fbda249404a/docs/validation/rc41-2026-12-27.zh-CN.md) · [`0558a85d`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0558a85de6cfca732ce45d28b4215fbda249404a)

直接继承[类型判断修复](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/69e42795ccb1c423c7c8515225e65355e28517bd/docs/validation/rc40-model-kind-2026-12-27.zh-CN.md) · [`69e42795`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/69e42795ccb1c423c7c8515225e65355e28517bd)，累计提交本身只增加报告。12 份 PLY 的候选和参考侧检查从 18/26 到 26/26。原始高斯中心不能当作表面。旧报告不自动重算，训练候选的发现规则也没有收紧。

### [RC40 · 坐标存储与裁剪](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/abad06100e05a98b3b78b0d4d10a7797bf0f823a/docs/validation/rc40-2026-12-27.zh-CN.md) · [`abad0610`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/abad06100e05a98b3b78b0d4d10a7797bf0f823a)

RC39 存档中尚未合入的[坐标存储提示](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4bef89caea96da572cca17004c0f3480fa927af0/docs/validation/rc38-coordinate-storage-2026-12-27.zh-CN.md) · [`4bef89ca`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4bef89caea96da572cca17004c0f3480fa927af0)已进入 RC40。旧 OBJ 三组预览一致，QtCore 裁剪 78/78。依赖齐备的 Python 套件 196/196，默认依赖路径的相机身份另跑 10/12，两项缺少 plyfile。大坐标示例中 float PLY 已经丢失的 1、3、10 mm 偏移无法靠提示恢复，完整裁剪 CLI 未验。

## 独立采样证据

[RC42 几何采样、覆盖与 P95](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/55fcc7dc99a547e610ce1ba59672317d25ea7037/docs/validation/rc42-metric-sampling-2026-12-27.zh-CN.md) · [`55fcc7dc`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/55fcc7dc99a547e610ce1ba59672317d25ea7037) · [26 条原始记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/55fcc7dc99a547e610ce1ba59672317d25ea7037/docs/validation/rc42-metric-sampling-2026-12-27.jsonl) · [复跑脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/55fcc7dc99a547e610ce1ba59672317d25ea7037/docs/validation/rc42-metric-sampling-2026-12-27.py)

**独立分支仅新增说明、脚本和结果，未进入 RC44，评价算法与阈值均未改变。** 报告记录工作进程评价 26/26、复算 2/2、几何单测 29/29、旧报告对照 9/9。下面是阈值 0.25 m 的不同合成样本，每行分母只计参考侧查询。

| 候选表面 | 参考覆盖 | 候选到参考 P95 | 参考到候选 P95 |
| --- | --- | --- | --- |
| 缺少占面积四分之一的上层，种子 2 | 4/4 | 0 m | 0 m |
| 同样缺层和种子，增加查询 | 200/256 | 0 m | 2 m |
| 候选多出上层，种子 0 | 20/20 | 2 m | 0 m |

少量查询可能漏掉空缺。参考侧全覆盖也可能伴随多余几何。点云按输入行计数，重复坐标会影响结果。比较时请固定输入、方向、采样数、种子、阈值和 ROI，分别查看两侧距离。覆盖比例不能计作测试通过率。

## 尚未合入

- [训练准备清单候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/788131a57a2f6aafbdb98c6cb36b298043333249/docs/validation/rc36-training-repro-2026-12-27.zh-CN.md) · [`788131a5`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/788131a57a2f6aafbdb98c6cb36b298043333249)仅提供说明与补丁。旧来源指纹不匹配，锁定相机的训练设置标识会变化。请勿自动套用或绕过校验。RC44 的 18 份训练来源保持不变。
- [RC32 独立布局](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/02225085ecd4b7e316d44d298f9c551d94d4a01c/docs/validation/rc32-layout-2026-12-27.zh-CN.md) · [`02225085`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/02225085ecd4b7e316d44d298f9c551d94d4a01c)在 800 × 500 逻辑屏幕、日文手动缩放 150% 时面板检查 0/1，任务表仅 4 像素，工程树为 0。额外 GUI 验证未完成。
- [测量记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/be54aa335e132f14e77c29017ff10e6d3053041d/docs/validation/rc35-measurement-records-2026-12-27.zh-CN.md)、[广泛回归](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/27b112ab7ec9e43e243211d0c4698567be89e3ea/docs/validation/rc29-native-regression-2026-12-27.zh-CN.md)、[扫描取消时序](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0db11dab506dd800152d562d4cc23b67460de464/docs/validation/rc28-scan-cancel-2026-12-27.zh-CN.md)及上方采样证据均为独立测试或记录。[F11 焦点专项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/18a26a4f55b0e3494f354fec3f5b6084da24d3d5/docs/validation/rc30-lifecycle-2026-12-27.zh-CN.md)仅移植 WindowUi.cpp，专项提交和测试探针未合入。

## 历史限制

- [RC34](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787/docs/validation/rc34-2026-12-27.zh-CN.md) 的 14 个应用入口跨配置与复跑共 **20/23**。未优化网格一次完整显示耗时 11,216 ms，超过 10,000 ms。祖先目录含符号链接时保存 **0/2**，直接路径 3/3。后续轻量测试未消除这些失败。
- [RC35](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0a6dfe4f079d3e524cf349080f4a22877f95e6e5/docs/validation/rc35-2026-12-27.zh-CN.md) 进程监督 29/44，0 失败，15 个 Windows 专项跳过。[RC36](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/314226cbf37c06ee0afa67d9a066700928e71ca5/docs/validation/rc36-2026-12-27.zh-CN.md) 在 0.03125 m 阈值附近的覆盖变化属于浮点数值修正。不同版本的评价记录应分开看。
- 本页只复核公开提交、树、分支、报告和索引链接，未另跑程序。既有结果限于各报告列出的环境，方法与复跑可能重叠，不能相加。Windows、硬件 GPU、真实训练、实景色彩及物理精度均未验证。

[完整清单](index.json)含 40 个分支快照。RC44 及 32 个祖先共 33 个，另有 1 个仅移植文件、6 个未合入。清单按原顺序列出父提交、报告文件标识和各组限制。旧索引保留在 [RC39](../rc39-progress/index.json) 和 [RC34](../rc34-progress/index.json)。
