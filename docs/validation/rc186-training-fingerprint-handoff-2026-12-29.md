# RC186 · 旧批次还能续跑吗？

**保存旧结果无需重训。** 先核对旧批次自己的 `plan.json` 和原运行环境。跨版本比较 PSNR 时先统一视图和算法，切勿把旧日志里的 dB 直接并表。

[RC185](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b8be6f25912bbdf812ce8de0755f3a5450aab8f6) 与 [main 快照](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/483c7cceffaa87a08112198d95be408fc20141b6) 的 18 个批次锁定源中，8 个相同、10 个不同。按 `text-lf-v1` 仅把 CRLF 换为 LF，再算 SHA-256，结论相同。[逐文件证据](./rc186-training-fingerprint-handoff-2026-12-29.json)

这 10 项在公开候选历史中都首次见于 [RC19 累计提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4703c9b1aabfce691993e098d3571dece0e783f3)，其父为 [共同基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166)。main 在这 18 个路径上仍等于基线，RC19、RC135、RC153、RC185 的 18 项彼此一致。[当时的变更说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/CHANGELOG.zh-CN.md) 将训练指标和内存检查列于 RC3、视频和定尺度列于 RC4、相机选择列于 RC5、旧初始化列于 RC7。这些标签说明改动来源，公开提交无法再拆分每项最早的内部版本。

| 文件（链接指向 RC19） | 类别 | 与基线相比的实际变化 |
|---|---|---|
| [`train.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/gaussian-splatting/train.py#L343) | 3DGS 指标 | 进度使用统一拟合指标。评估按通道样本汇总平方误差后转 dB，旧版平均各视图的 dB。 |
| [`two_dgs_train.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/native/worker/two_dgs_train.py#L256) | 2DGS 指标 | 同步切换 PSNR 和评估视图选择，进度读取已有 `total_loss`。 |
| [`training_runtime.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/native/worker/training_runtime.py#L113) | 指标、资源 | 训练集抽查最多五个不同索引，验证和测试组保持各自视图。检查尺寸和有限值，采样零误差标记 `zero_mse`。收紧显存复用估计。 |
| [`training_resource_policy.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/native/worker/training_resource_policy.py#L185) | 优化器状态、资源 | 检查 Adam 两个矩的形状、非空点集和增密统计列宽，异常时拒绝。 |
| [`training_checkpoint.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/native/worker/training_checkpoint.py#L281) | 检查点兼容 | 新保存的 NumPy 随机状态键转为整数列表，保留游标和缓存值。旧档没有自动转换。 |
| [`camera_dataset.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/native/backend/camera_dataset.py#L970) | 相机、输入 | 明选 COLMAP 文件时锁定目录与格式，检查姿态策略。文本观测分块计数，支持取消。 |
| [`camera_admission.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/native/backend/camera_admission.py#L198) | 输入校验、资源 | 求解图像改为可取消的分块散列，仍逐文件核对内容。 |
| [`compute.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/native/backend/compute.py#L207) | 数据准备、环境 | 检查旧稀疏初始化来源、视频帧序列和重名、运行时探测完成标记。另有网格缓存与遮挡检查。 |
| [`gsw_worker.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/native/worker/gsw_worker.py#L343) | 诊断、输入保护 | 透传零误差原因，拒绝会覆盖所选来源的导入。 |
| [`scale_constraints.py`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/native/backend/scale_constraints.py#L334) | 定尺度、复核 | 拒绝单位转换下溢，资料不全的点不再遮蔽合格点对超差，收紧来源和纯尺度回放检查。 |

这 10 份差异中未见直接改写反向传播损失公式、Adam 更新公式或训练取样器。输入、运行条件和指标均可能不同，**训练轨迹及最终模型等价性未知**。18 项相同也不证明依赖、数据或设备相同。

## 如何处理旧实验

1. **保留或续跑**　保留原始文件、计划、模型、环境和报告。原版本且所有校验通过才续跑。批次来源不符时回到可核验的原环境，无法恢复且必须完成实验时另建新计划从头运行。禁止改摘要、重签或拼接续跑结果。
2. **只比较指标**　若有同一协议所需的逐视图预测与真值，可重算双方指标。也可用保留的模型按同一渲染和预处理流程重评。统一视图、分组、通道、裁切及峰值，采用 [汇总 MSE 协议](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4703c9b1aabfce691993e098d3571dece0e783f3/docs/TRAINING_QUALITY.md#training-psnr-protocol)。只有旧平均 dB 无法还原该值，证据不足时标为不可比。仅定尺度检核变更可先复核原始控制资料。
3. **需要新训练**　确认训练实际使用的图像、相机、初始点或训练条件已变，且要报告新条件下结果时，另建独立批次重跑受影响组。要求统一源码重现实验时，对无该版本有效记录的组同样处理。新结果单列，保留旧记录。

[批次计划](../../native/backend/training_batch_plan.py#L66) 将 18 项纳入计划身份。[批次加载](../../native/worker/training_batch.py#L236) 与[恢复入口](../../native/worker/training_batch_connection.py#L199) 核查来源。[单个检查点](../../native/worker/training_checkpoint.py#L240) 按配置另核数据、参数及相机或质量计划相关源码，不能套用批次结论。

Linux CPU、Python 3.12.16。用两份真实摘要表分别构造最小元数据，RC185 的 `_matching_sources` 对自身返回真，对上述 main 返回假。[现有合成恢复测试](../../native/worker/test_training_connection_recovery.py#L82) 1/1 通过，模拟一个摘要变化或来源不可读均报告 `batch_source_fingerprint_changed`，未启动续跑子进程，临时批次快照不变。仅文档和核对，未加载真实检查点或执行训练。
