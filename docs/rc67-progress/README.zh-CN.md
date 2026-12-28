# 2026-12-28 进度 · RC67 米制交付与旧回执

**后续源码验证优先使用 [RC67 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/b6665a3624feb37031e8d644379501b5da755efc)。** [cloud/gsw-rc67-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc67-20261228) 的提交为 [`b6665a3624feb37031e8d644379501b5da755efc`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b6665a3624feb37031e8d644379501b5da755efc)，Git tree 为 `9581d339ea65d01f3a21435b675129bac26670b9`。尚未发布或安装。Full Mip 的原生自动选用仍有限制。

| 来源 | 本轮处理 |
| --- | --- |
| 第一父提交 [`ad4a29e03f172b191f919f152cd3894f219af09a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ad4a29e03f172b191f919f152cd3894f219af09a) | 继承 [RC66 相机原件保护、旧计划与 Windows 待验收步骤](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a77cb27c16fda356f93d9b97aa414190f3acb4ce/docs/rc66-progress/README.zh-CN.md) |
| 第二父提交 [`a351ecbcb7176c47bfb3330106029bd900a6ddff`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a351ecbcb7176c47bfb3330106029bd900a6ddff) | 合入 [cloud/gsw-rc67-data-preservation-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc67-data-preservation-20261228) 的[交付冲突修复及独立报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a351ecbcb7176c47bfb3330106029bd900a6ddff/docs/validation/rc67-metric-delivery-reuse-2026-12-28.zh-CN.md) |
| 累计时补充 | 仅修交付重试仍会自动选中旧错误回执。增加[原生只读选择检查](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b6665a3624feb37031e8d644379501b5da755efc/native/src/ModelExport.cpp)，附[复核报告与恢复说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b6665a3624feb37031e8d644379501b5da755efc/docs/validation/rc67-native-receipt-2026-12-28.zh-CN.md)和[无窗口探针](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b6665a3624feb37031e8d644379501b5da755efc/native/tests/TrainingDeliveryReceiptProbe.cpp)。历史记录不自动改写。 |

## 旧交付冲突如何恢复

1. 若出现 `camera_scale_export_existing_delivery_mismatch`，保留训练输出及整组文件。训练完成和导出失败可以同时出现。停止对输出目录写入，先备份 `model-delivery.json`、原始模型及其记录、完整 `.gsw-deliveries/i<迭代号>/` 和相关引用文件。显式重试会更新工作副本中的状态回执。
2. 核对源模型、坐标和相机记录及 SHA-256。查 `deleted_vertices`、`scene_transform`、`representation`、`gaussian_dimensions` 与原顶点数。手动裁剪、显式变换（包括恒等变换）或按普通点云导出的结果，都不能仅凭旧版 `ready` 当成完整高斯。
3. 确认备份可读后，在单独的工作副本将手动导出整组另存，保留组内相对文件名。向空目标重新交付，再核对点数、位置、对数尺度、相机和可选质量记录。不要只移动一个 PLY，不要改写摘要或训练计划。
4. **Full Mip 需单独复核。** 本次 3 份正常旧交付与 6 份复用或恢复后的结果，原生自动选用均未通过。旧版已有此限制。另查 6 例，单位及相机检查通过，输入摘要绑定融合模型，原生入口比对原始模型。保留两种模型及完整质量记录，先核对原始到融合的绑定、再核对融合到交付的绑定。没有改变原校验，也不能凭 worker 成功推定桌面端已选对结果。

## 本轮合成验收

Linux CPU，Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3、Qt 6.8.2。调用坐标导出 CLI、实际 worker 交付函数及原生无窗口读取模块。未启动训练。

| 范围 | 结果 |
| --- | --- |
| 坐标、Full Mip、worker 成套回归 | 25 + 16 + 1，共 42/42，未跳过。以下工作流另计。 |
| 3DGS、2DGS、Full Mip | 正常旧交付复用 9/9。同名冲突 11/11 拒绝，训练状态保持完成，原文件组不变。整组备份后 11/11 恢复并再次复用。 |
| 历史自动选用 | 普通 2DGS、3DGS 错误成功回执从 8/8 被选中降至 0/8，正常旧回执仍选中 6/6。阻塞、失败、取消回执共 6/6 跳过。Full Mip 见上。 |
| RC62–66 锁定批次 | 五份原计划和五份迁移副本全部严格重开，每份 18 项来源指纹、4 个任务，尝试次数均为零。照片变化、指纹不符和求解记录无法重放仍拒绝。 |
| RC65 保护 | 旧五层、六层工程均可重开和另存，六层中的冲突层拒绝读取且掩码保留。携带实际评价器声明时，RC64 与 RC67 比较退出 4、CSV 仅表头。RC65、RC66 分别与 RC67 比较退出 0。原始高斯中心及重名轴仍拒绝。 |

[控制点重准备分支](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)仍独立。成对标签冲突可能漏检，须从原始资料逐对复核，合格后另建版本与批次。旧计划能打开不证明检核合格。未验证 Windows、完整 GUI、硬件 GPU、真实训练、优化器恢复、完整构建、安装或实景精度。
