# Gaussian Splatting Workbench · RC39

**2026 年 12 月 27 日 · 02:33 UTC 快照**

[查看 RC39 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/6b3ed4beec97e324dbba761ae81565f969f7d4ed) · [实测报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6b3ed4beec97e324dbba761ae81565f969f7d4ed/docs/validation/rc39-2026-12-27.zh-CN.md) · [JSON 索引](index.json) · [RC34 存档](../rc34-progress/README.zh-CN.md)

**当前累计源码为 RC39。** [`6b3ed4be`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6b3ed4beec97e324dbba761ae81565f969f7d4ed) 已合入普通点云裁剪颜色统计修复，保留高斯属性和网格方向修复。快照时 RC40 仍在进行中。公开 Windows 预览安装器不包含 RC39。

[最新结果](#最新结果) · [未合入](#未合入) · [版本变化](#版本变化) · [历史限制](#历史限制)

## 最新结果

- **裁剪 78/78。** [修复前后对照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/bf336a509212d97ddbc81c6e492480038437ff6e/docs/validation/rc37-point-sampling-2026-12-27.zh-CN.md)中，原版为 57/78。仅有红色字段时曾多计，大小写混用的完整 RGB 曾漏计。修复后核对 174 个非空输出块、618 行记录，12 对重复运行一致。
- **导出 79/79，无跳过。** 高斯坐标 24/24，已有模型定尺度 20/20，记录坐标 20/20，质量模式 Mip 15/15。
- **斜面与点云 8/8 组。** 每组连续导出 4 次，共 32/32。核对方向、几何、纹理、标签和源文件哈希。32 次已包含在这 8 组内。

裁剪实测到 QtCore 数据层和输出 PLY。清单字段只核对源码，未运行完整静态裁剪 CLI、清单传递或桌面界面。各套件和历次复跑会重叠，请按组阅读，勿相加。

## 未合入

### [大坐标写回提示](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4bef89caea96da572cca17004c0f3480fa927af0/docs/validation/rc38-coordinate-storage-2026-12-27.zh-CN.md) · [`4bef89ca`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4bef89caea96da572cca17004c0f3480fa927af0)

独立候选基于 RC38。原有测试 51/51，新增对照在原版 1/2，候选共 52/52，日志与归档 3/3。另测 8 组坐标，16 次导出命令均成功，其中两组绝对坐标 float32 输入已丢失偏移。

合成例中，1、3、10 毫米偏移按几何 PLY 的 float 字段读回均为 0。候选只提示 SuGaR 几何与材质预览坐标有差异，不能恢复丢失的细节。需核对顶点时，请保留 OBJ、配套资源和原始坐标记录。

### [尺度观测与坐标表](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/be54aa335e132f14e77c29017ff10e6d3053041d/docs/validation/rc35-measurement-records-2026-12-27.zh-CN.md) · [`be54aa33`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/be54aa335e132f14e77c29017ff10e6d3053041d)

仅增加测试和记录。Qt 5/5、求解器 26/26、选定工作进程 3/3。重读复算 3/3，一组超差检核按预期保留失败状态。两次跨来源请求均被拒绝。四种区域设置下同组文件字节一致。未验证完整工程重开。

### [训练准备清单](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/788131a57a2f6aafbdb98c6cb36b298043333249/docs/validation/rc36-training-repro-2026-12-27.zh-CN.md) · [`788131a5`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/788131a57a2f6aafbdb98c6cb36b298043333249)

分支只附说明、测试和候选补丁。原版手动测试 4/6，14 个子样本未拒绝分辨率冲突，套用补丁后 6/6。选定的 43 项测试在原版、候选和回滚后分别为 43/43。

**已有计划和检查点请保留原版源码。** 候选会改变来源指纹和锁定相机的训练设置标识，旧计划无法重开，回滚后恢复。请勿自动套用补丁或绕过来源校验。未实测训练或检查点续训。

## 版本变化

### [RC38 · 网格与点云方向](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/156c35f0c34e8315e9373c19d3b1cb5d7b52ea16/docs/validation/rc38-2026-12-27.zh-CN.md) · [`156c35f0`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/156c35f0c34e8315e9373c19d3b1cb5d7b52ea16)

[切向量专项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/f25b9b008238f637bb50509762013c69bd073393/docs/validation/rc37-mesh-export-invariance-2026-12-27.zh-CN.md)让完整浮点切向量、副切向量随几何一起旋转。斜面方向由 0/8 到 8/8，连续导出两版均为 32/32。专项 40/40 与 RC37 的 76 项重叠 37 项，RC38 按方法名去重后 79/79。

### [RC37 · 高斯属性](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6ca68e016bcb9168ab1bb3419faaa094fe4be1e8/docs/validation/rc37-2026-12-27.zh-CN.md) · [`6ca68e01`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6ca68e016bcb9168ab1bb3419faaa094fe4be1e8)

[高斯属性修复](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c13fc6c7724dd816902145ee05e583cd2957394e/docs/validation/rc36-splat-attributes-2026-12-27.zh-CN.md)防止 2DGS 和 3DGS 的整数四元数在烘焙旋转后截断为全零。导出 76/76，浮点旋转手算 12/12 行，无效输入拒绝和重试 6/6。**旧文件若已丢失方向，需要从原始模型重新导出。**

### [RC36 · 几何评价与相机导入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/314226cbf37c06ee0afa67d9a066700928e71ca5/docs/validation/rc36-2026-12-27.zh-CN.md) · [`314226cb`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/314226cbf37c06ee0afa67d9a066700928e71ca5)

- [大坐标几何评价](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a278a0ea206c1edfb47450d030884c04757bedb6/docs/validation/rc34-geometry-invariance-2026-12-27.zh-CN.md)扩展测试由 22/27 到 27/27。旧场景 9/9 对一致。
- [相机导入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/53ca32f7c707db4fb0d642086de26a07b8de00c5/docs/validation/rc35-camera-consistency-2026-12-27.zh-CN.md)修复了所选 JSON 被相邻 Blender 文件替代的问题。专项 36/38，含两项依赖错误。RC36 导入、投影与准备 26/26，合成视图 5/5 对。
- RC36、RC37 的相机身份测试各自在默认环境为 10/12，缺少 `plyfile` 的两项报错。另用已有依赖复跑，各为 12/12。原错误保留。

**比较几何报告时请记录评价版本。** 同一斜面单点在 RC35 算得 0.03125000001862475 m，RC36 复算为 0.03125 m。在 0.03125 m 阈值下，覆盖由 0/1 变为 1/1。判定仍是 `d ≤ threshold`。这是浮点计算变化，原报告和距离文件未改动，无法据此判断现场精度。

### [RC35 · 任务与日志](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0a6dfe4f079d3e524cf349080f4a22877f95e6e5/docs/validation/rc35-2026-12-27.zh-CN.md) · [`0a6dfe4f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0a6dfe4f079d3e524cf349080f4a22877f95e6e5)

[任务日志修复](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/181a3e00f984b1d89d17f5f7f0c95b7302b27d5f/docs/validation/rc33-training-log-2026-12-27.zh-CN.md)已在这一版合入。进程监督共 44 项，29 通过、0 失败、15 项 Windows 专用测试跳过。任务记录 10/10、详情选区 9/9、三语日志片段各 8/8、模拟子进程 5/5。未运行真实训练。

## 历史限制

[RC34 的 14 个应用入口](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787/docs/validation/rc34-2026-12-27.zh-CN.md)跨配置和复跑共 **20/23 通过**。以下三次失败未用后续轻量测试替换。

- 未优化构建 `-O0` 的一次网格完整显示耗时 11,216 毫秒，超过 10,000 毫秒门槛。
- 祖先目录含符号链接时工程保存 0/2，直接路径 3/3。原因未定。

[小屏布局候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/02225085ecd4b7e316d44d298f9c551d94d4a01c/docs/validation/rc32-layout-2026-12-27.zh-CN.md)仍独立，日文手动 150% 的小屏面板检查 0/1。[广泛回归](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/27b112ab7ec9e43e243211d0c4698567be89e3ea/docs/validation/rc29-native-regression-2026-12-27.zh-CN.md)和[取消时序](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0db11dab506dd800152d562d4cc23b67460de464/docs/validation/rc28-scan-cancel-2026-12-27.zh-CN.md)为独立测试。[F11 焦点专项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/18a26a4f55b0e3494f354fec3f5b6084da24d3d5/docs/validation/rc30-lifecycle-2026-12-27.zh-CN.md)仅移植一个源文件。此前结果见 [RC34 原页](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1b5449c26584344be64c87f230189d74b5512756/docs/rc34-progress/README.zh-CN.md)。

## 核对来源

[机器索引](index.json)列出 28 个公开分支的固定提交、树、顺序父提交、报告链接、通过数和限制。其中 21 个提交在 RC39 历史内，含 RC39 本身。另有 1 项只移植文件，6 项未合入。

本页整理已有 Linux 合成验证报告，没有重新运行程序。进度分支保留原有应用文件。请从页首进入 RC39 源码。未验证 Windows、硬件 GPU、真实训练、现场精度或安装状态。
