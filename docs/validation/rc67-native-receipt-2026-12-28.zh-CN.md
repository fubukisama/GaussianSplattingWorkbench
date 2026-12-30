# RC67 · 手动导出与旧交付回执的只读核查

2026-12-28 · Linux CPU 合成数据 · [RC66 累计基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ad4a29e03f172b191f919f152cd3894f219af09a) · [交付重试独立验证](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a351ecbcb7176c47bfb3330106029bd900a6ddff/docs/validation/rc67-metric-delivery-reuse-2026-12-28.zh-CN.md)

**旧版写入的 `ready` 可能指向手动编辑的模型。** 当源模型摘要、单位和文件组都正确时，裁剪、场景平移或仅按点云写出的结果仍有可能被误认成完整高斯。原生选择和交付重试是两个独立入口。

- [交付函数](../../native/backend/camera_scale_export.py)在重试复用文件前核对删除数、场景变换和高斯表示。遇到冲突会返回 `camera_scale_export_existing_delivery_mismatch`，原始训练完成状态保留。[worker](../../native/worker/gsw_worker.py) 显式重试会更新 `model-delivery.json`。
- [桌面打开路径](../../native/src/MainWindow.cpp)调用 [verifiedTrainingDeliveryPath](../../native/src/ModelExport.cpp) 后还会检查 PLY 头。仅修重试逻辑时，旧的错误成功回执仍可被自动选中。累计候选在原有检查之外，要求坐标记录给出零删除数量、无显式 `scene_transform`，且 `representation` 与 `gaussian_dimensions` 配对为 `2dgs_surfel_gaussian` 和 2，或 `3dgs_gaussian` 和 3。显式恒等变换也视作手动操作。记录不足时跳过自动选用。该读取路径不重写回执，不改训练状态，也未修改手动打开文件的入口。

## 旧结果的独立复核与恢复

1. 暂停对该输出进行写入，保留原始训练输出、原 `model-delivery.json` 及整个 `.gsw-deliveries/i<迭代号>` 文件夹。保留配套的 PLY、坐标、相机和质量记录、引用数据与原文件名，核对备份摘要。
2. 在独立副本里，按回执的迭代号和相对路径定位源模型和交付模型。核对输入 PLY 及坐标记录的 SHA-256 是否对应 `input_sha256` 和 `input_metadata_sha256`，再检查导出 PLY、相机和可选质量记录的绑定。Full Mip 要区分原始与融合模型。检查顶点数、`deleted_vertices`、`scene_transform`、表示和维度。旧记录缺失或不一致时保留疑点，切勿手改字段、摘要或回执。
3. 有疑问时，从保留的源模型重新导出到空目录，对照坐标、对数尺度、顶点数和相机。手动结果若占用了默认交付名，确认没有活动任务且备份可读后，只在工作副本中将原交付整组移到独立位置，保留组内相对路径。显式重试到空出的目标，再检查成功回执及文件组。不要单独重命名一个 PLY 或覆盖原始模型。

## 实际核查

用已核验的 RC66 源码、同一组两点合成数据分别生成 3DGS、2DGS 和 Full Mip 记录。手动导出通过 `python3 -B -m native.backend.camera_scale_export`，采用 `--coordinates metric --unit m` 或正常 `canonical` 米制对照。自动交付调用真实 `publish_training_delivery(output, 64)`，未执行优化器。所有历史原件保留，显式重试仅在副本内执行。

| 组合 | 观察结果 |
| --- | --- |
| 首次自动、已有完整 metric、已有完整 canonical，共 9 组 | 9/9 旧正常交付可由新 worker 复用，输出文件和既有报告内容一致。canonical 记录继续保留原有模式。 |
| 裁掉第二点、平移 1 m、显式恒等变换各 3 组，加普通高斯按点云写出 2 组 | RC66 误用 11/11。RC67 重试拒绝 11/11，均为训练完成、导出失败、不可复用。已有文件组和源数据未变。 |
| 整组另存，空目标重试，再次请求复用 | 11/11 均恢复两点和预期尺度，再次复用成功。对照全新输出核对内容。 |
| 普通高斯的旧回执 | 旧原生入口选中 8/8 份错误成功回执，现为 0/8。两版均选中 6/6 份合法旧交付，新版另选中 14/14 份复用或恢复后的正常结果。 |
| 真实生成的旧 blocked、failed、cancelled | 2DGS、3DGS 各 3 份，6/6 均不自动选用。主动重试副本时，未知尺度仍阻塞，非米制占位仍失败，两次取消均能重新交付。 |
| Full Mip 的原生自动选用 | 原版与候选均未选中 3 份合法旧交付，均跳过 3 份冲突旧交付。新 worker 复用或恢复后的 6 份正常结果也未被原生自动选中。原生路径比较原始模型摘要，而本组坐标记录绑定融合模型。另取 3 份正常旧结果及 3 份恢复结果，6/6 的单位和相机元数据均通过，输入摘要仅匹配融合模型。保持原校验，须独立核对完整质量链。 |

[无窗口复核探针](../../native/tests/TrainingDeliveryReceiptProbe.cpp) 调用实际原生读取函数，参数为迭代号、`select` 或 `skip` 及明确指定的合成输出目录。退出 0 表示选用状态符合预期。用 64 核对上述组，并用 63 核对迭代不匹配应跳过。另用 `WorkspaceDocument::inspectPly` 核对曾被选中的错误 PLY 仍被识别为高斯。对照目录内 578 份文件在只读检查前后摘要相同。

本次使用 Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3、GCC 14.2、Qt 6.8.2。未执行完整窗口交互、Windows、GPU、真实训练、优化器恢复、完整构建、安装或发布。合成数据不提供实景精度证明。
