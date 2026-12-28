# 2026-12-28 进度 · RC63 源码候选

**优先使用 [RC63 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/76daaa11c4c533ffd4dc6b5d719c22c2621361cd) 复核正常的 RC62 计划及 PLY 导出。** [上日索引与交接记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a5596fa6be86181ba6da79527c2530e83beb4d8d/docs/rc56-progress/README.zh-CN.md)保持原样。这里记录源码和合成验收，未安装、发布或更新快捷方式。

| 用途 | 公开分支 | 固定提交 |
| --- | --- | --- |
| 累计候选 | [cloud/gsw-rc63-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc63-20261228) | [`76daaa11c4c533ffd4dc6b5d719c22c2621361cd`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/76daaa11c4c533ffd4dc6b5d719c22c2621361cd) |
| 法线旋转修复，与累计候选同一提交 | [cloud/gsw-rc63-geometry-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc63-geometry-20261228) | [修复前后对照与单测](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/76daaa11c4c533ffd4dc6b5d719c22c2621361cd/docs/validation/rc63-ply-normal-rotation-2026-12-28.zh-CN.md) |
| 控制点复核并另建批次，**未合入 RC63** | [cloud/gsw-rc63-control-reprepare-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc63-control-reprepare-20261228) | [`59eb0ca9b26a09fc09ad15302066d16420e1a79a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/59eb0ca9b26a09fc09ad15302066d16420e1a79a) |

RC63 的 Git tree 为 `30f9279f75364d82657e3a7af075e40e41e9b0a5`，唯一父提交为 [RC62 `682e83863c9ed8a8ce1d01298c4417940a4faa44`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/682e83863c9ed8a8ce1d01298c4417940a4faa44)。沿用 RC62 的七项累计修复。本次产品改动限于[记录坐标导出](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/76daaa11c4c533ffd4dc6b5d719c22c2621361cd/native/backend/camera_scale_export.py)和[模型定尺度导出](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/76daaa11c4c533ffd4dc6b5d719c22c2621361cd/native/backend/model_scale_version.py)。完整且唯一的大小写混合法线三元组随顶点或面旋转，保留字段原名。旋转遇到同轴重名会停止。

## 旧结果如何处理

- **旋转过的旧 PLY** 若含 `NX/NY/NZ` 等字段，请保留旧版和相应记录，核对原始模型及变换，从原件输出到新目标。定尺度版本可核对归档 `source/original.ply` 的来源摘要。对已漏旋转的文件执行 `preserve` 无法补回法线。
- **控制点对标签冲突仍需独立检查。** RC63 沿用原求解器。即使计划可重开，也不能据此判断检核合格。原例两对控制点生成同一标签，原逻辑只看到 5 对、最大 8 mm，完整 6 对的最大值为 16 mm，超过 10 mm 容差。先保存旧工程、旧程序、观测、计划、结果和检查点。按[独立分支的操作与证据](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)从原始资料重新求解，逐对核对，合格后仅在新工作区创建新数据版本、固定请求和全新计划。用[只读核对命令](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/scripts/check_fresh_scale_batch.py)核对。缺原件、超差或身份不符时停止。不得改写旧指纹、配置或检查点，也不能将新计划当作旧训练的续跑。

## 本轮实测

Linux CPU，Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3。只用微型合成输入。

1. 用 RC62 的 `scale_constraints.py` 执行 `solve` 和 `create-version`。4 张 16 × 12 图片分为训练 2、验证 1、测试 1。四个不同检核点得到 6 对、最大残差 0 mm。按[请求示例](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/76daaa11c4c533ffd4dc6b5d719c22c2621361cd/docs/examples/camera-scale-p1/training-batch-request.json)固定新数据身份，重复编号取 1，用 [training_batch.py](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/76daaa11c4c533ffd4dc6b5d719c22c2621361cd/native/worker/training_batch.py) 执行 `preview` 和 `create-plan`。3DGS 与 2DGS 各取种子 17、23。
2. RC63 执行 `training_batch_connection.py --operation inspect`，并使用 `load_training_batch_plan` 默认来源严格重开，重新预览与重建的计划一致。迁移到新目录的副本也通过严格重开。18/18 来源摘要、4/4 任务 ID、数据身份和计划摘要一致。队列为 `ready`，每个任务尝试次数为 0。原项目 27 个文件的 SHA-256 全部不变。此样本的 `plan_sha256` 为 `b477f6d302e1f556bd03fb2248a0c9c15fff9edd31923a153eca07999671143b`。
3. 两版均拒绝文件摘要与状态不符的计划、配置错配的计划。RC63 还拒绝照片已变的迁移副本、独立控制分支产生的普通新计划（`batch_source_fingerprint_changed`）以及该分支求解明细已变化的计划（`camera_scale_derivation_replay_failed`）。拒绝前后各副本不变。没有切换到旧来源来跳过检查。
4. 两版均通过 `python -B -m native.backend.camera_scale_export` 对小写法线的点云、网格、2DGS、3DGS 做 `metric` 导出，再分别对 RC62 产物执行 `preserve`。同输入、同目标文件名下的 PLY 与两份配套 JSON 在两个阶段各 12/12 逐字节相同。两版均拒绝模型摘要过期和高斯轴数与后端不符。RC63 也拒绝覆盖已有点云与网格输出。首轮高斯探针误把参数 `gaussian` 当作回执类型，按既有 `2dgs_surfel_gaussian` 和 `3dgs_gaussian` 修正测试后复核通过。
5. 同一三角网格经两版模型定尺度命令 `inspect`、`create-version`，版本内 8/8 文件相同。两版检查旧输出得到相同身份。从旧归档原件另建版本，PLY 仍相同，输入描述中的文件名、路径及两处引用的描述摘要随来源变化。
6. 本轮另外选测记录导出 4 项、模型定尺度 2 项，6/6 通过，0 失败、错误或跳过。覆盖大小写旋转、重名拒绝后重试、错误坐标框架和单位、重复导出。几何分支报告中的 25/25 与 29/29、独立控制分支的 15/15 均为各自先前的验证，未重复合计。

未运行真实训练、优化器检查点恢复、Windows、GUI、GPU 或完整构建。未接触实景数据或验证物理精度。旧 Windows 双机回执固定在 RC62，不能用来证明 RC63 已实机验收。
