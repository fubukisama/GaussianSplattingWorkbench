# 仅定尺度时，控制点编号的拼接结果可能重名

基于 [RC61 `01c99a64`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01c99a646861bb0da2f11acefc7a77347c847558) · 2026-12-27 · Linux CPU 独立候选，未发布或安装。

**旧版可能把超差记录为通过。** 如果使用了带冒号的控制点编号，请保留原始观测和旧报告，按每条 `control_ids` 核对两端编号。四个检核点应有六组不同的无序点对。单看 `id` 字符串无法区分下例中的两对。请勿改写旧摘要或将独立检核结果解释为模型测量精度。

## 手算与实际入口

[定尺度请求](../CAMERA_SCALE_P1.md)使用 `scale_only`，一条 4 源单位对应 1 米的拟合距离给出每源单位 0.25 米。四个独立检核点的源坐标为 `(4i, 1, 0)`，参考坐标为 `(x, 0, 0)` 毫米。每点来源和测量编号均已提供，容差为 0.010 米。

| i | 点编号 | x（毫米） |
| --- | --- | --- |
| 0 | A | 0 |
| 1 | A:1 | 1008 |
| 2 | 1:B | 2000 |
| 3 | B | 2992 |

`A` 与 `1:B` 的残差为 0。另一组 `A:1` 与 `B` 的预测距离为 2000 毫米，参考距离为 1984 毫米，差 **16 毫米**。两组的标签均为 `pair:A:1:B`。原版按标签取第一条，重复计入 0 并漏掉 16。[修复](../../native/backend/scale_constraints.py)在不需要按原观测汇总时直接按计算顺序使用残差，保留原编号、阈值、权重、拟合算法和报告格式。

用 [worker 合成相机样本](../../native/worker/test_scale_constraints.py)和同一组请求执行 [实际命令行](../../native/worker/scale_constraints.py) 的 `solve` 和 `create-version`。每个场景均核对源文件和请求字节。

| 场景 | RC61 | 候选 |
| --- | --- | --- |
| 表中编号和参考值 | 6 条中仅 5 对不同，最大 8 毫米，误报通过，创建成功且重开为 `independently_checked` | 6 对完整，最大 16 毫米，检核失败，创建返回 2 和 `camera_scale_independent_checks_failed`，无新目录 |
| 将编号改为 P0 至 P3，数值不变 | 检核失败，拒绝创建 | 相同，完整求解报告字节一致 |
| P0 至 P3 对应 0、1000、2000、3000 毫米 | 通过，可创建并重开 | 相同，完整求解报告字节一致 |

三组的比例均为 0.25。新增[定向测试](../../native/backend/tests/test_scale_constraints.py)在 RC61 正序失败，逆序通过。修复后正逆序均通过。定向回归 20/20（求解器 17，worker 3）。另对表中编号按 24 种顺序、米／厘米／毫米和合格／超差两组数据调用公开求解器，144/144 的判定和点对均符合手算。未运行训练或实景测量。

```sh
python3 -B -m unittest -v native.backend.tests.test_scale_constraints.ScaleConstraintsTests.test_scale_only_checks_keep_distinct_control_pairs_with_the_same_label
```

## 旧数据与批次边界

- 候选读取 RC61 生成的正常合格样本成功。旧误判样本重放返回 `camera_scale_derivation_replay_failed`。两个旧目录的文件摘要均未变。遇到受影响的旧记录，请保留原件和旧版环境，在独立副本上从原始观测重新检核。
- [批计划](../../native/backend/training_batch_plan.py)对本求解器计算 `text-lf-v1` 来源摘要，实测由 `9c02e237b4efeaeeec7cbdb3a9b0482d646ab2bd0cde053d576686256c23d3b1` 变为 `8be8b389411cba9248a560e4970e0b520849f2ba4a235e9b353487a8bace2385`。[旧批次校验](../../native/worker/training_batch.py)会检查来源变化。此为代码核对，未实际恢复批次。未修改来源清单、批次、检查点或校验规则。**保留独立候选，旧锁定批次不能视为兼容。**
- 仅验证合成数据上的尺度检核，未做 Windows、桌面界面、GPU、完整构建或安装验证。
