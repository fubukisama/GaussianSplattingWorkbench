# RC153 · 大坐标下的三角面采样与闭阈值覆盖率

[RC151 固定基线](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/ccf43353825a725d81d51be7ef65f432ebe86922) · [真实工作进程](../../native/worker/geometry_evaluation.py) · [采样修正](../../native/backend/geometry_evaluation.py#L363-L373) · [回归](../../native/backend/tests/test_geometry_evaluation.py#L447) · [成对复跑](rc153-geometry-offset-2026-12-29.py) · [逐例数值和 SHA-256](rc153-geometry-offset-2026-12-29.json)

## 使用建议 / 使い方 / Guidance

**中文**　只有三角形三个顶点在评价坐标系下某个分量完全一致时，采样才直接保留该值。例如，等高三角面的样本现在保持原高程。覆盖数仍按参考样本到候选的原始距离 `d ≤ 阈值` 统计。保留旧报告，按同一版评价器、相同输入、变换、种子和阈值在新目录复算双方。存储精度不足时，请回到原始双精度数据。点云到点云（C2C）受点密度影响，点云到网格（C2M）量到有限三角面。两者均不能证明现场绝对精度。

**日本語**　評価座標系で三角形の全頂点に共通する座標成分だけをサンプルにそのまま保持します。被覆数は参照サンプルから候補までの距離がしきい値以下の件数です。旧レポートを保存し、同一の評価器、入力、変換、乱数シード、しきい値で両方を新しい出力先に再計算してください。保存時に失われた桁は元の倍精度データから確認します。C2C は点密度に依存し、C2M は有限の三角形までの距離を測ります。現場の絶対精度は保証しません。

**English**　A sampled point now retains a component shared exactly by all three vertices in the evaluation frame. Coverage still counts reference samples whose distance to the candidate is at or below the threshold. Keep old reports. Recompute both sides in fresh directories with the same evaluator, inputs, transforms, seed and threshold. Return to the double-precision originals if storage lost detail. C2C depends on point density. C2M measures distance to bounded triangles. Neither certifies site accuracy.

## 复现与修正

[桌面对话框](../../native/src/GeometryEvaluationDialog.h)调用上述 Python 入口，显示报告中的覆盖数和参考分母。本次直接运行该入口。历史 [RC34](rc34-geometry-invariance-2026-12-27.zh-CN.md) 测过有限解析面片，[RC65](rc65-evaluation-ply-xyz-2026-12-28.zh-CN.md) 测过 PLY 列名和单位，[RC71](rc71-mesh-evaluation-2026-12-28.zh-CN.md) 测过大量面读取。这里检查离散三角网格**生成查询样本**时的取值，两个搜索后端可同时遇到这一问题。

外三角形 XY 为 `(-8,-8), (18,-8), (-8,20)`，内三角形为 `(0,0), (6,0), (1,4)`。外面是候选，内面是参考。Z 分别为 0 和 1/512 m，双方共同平移 `(o,−o,o)`。内三角面所有垂足均落在外面内，64 个参考样本的精确距离均为 1.953125 mm。高度、间距及相等阈值都能精确表示。无 ROI，种子 42。

| o（m） | 阈值 | 修前偏离平面 | 修前覆盖 | 修后覆盖 | 应有覆盖 |
|---:|---|---:|---:|---:|---:|
| 0 | 等于间距 | 3/64 | 64/64 | 64/64 | 64/64 |
| 6,123,456.25 | 等于间距 | 6/64 | 60/64 | 64/64 | 64/64 |
| −4,310,987.75 | 等于间距 | 1/64 | 63/64 | 64/64 | 64/64 |
| 6,123,456.25 | 下一档较小的 float64 | 6/64 | 2/64 | 0/64 | 0/64 |
| 6,123,456.25 | 下一档较大的 float64 | 6/64 | 60/64 | 64/64 | 64/64 |

正平移的等阈值例，修前参考到候选 RMSE 为 0.001953125029103851 m、P95 为 0.0019531257916241885 m。采样时将三个大坐标分别乘权重再相加，6 个样本出现一个浮点间距的偏差（约 9.31 × 10⁻¹⁰ m），其中 4 个越过闭阈值。修后两项均为 0.001953125 m。正平移用 BVH 搜索、输入改为 cm 或 mm 且显式设置 `s=0.01` 或 `s=0.001` 的另三例也从 60/64 恢复到 64/64。

修正保留原来的面选择、权重、样本次序和所有变化的分量，仅对三个顶点完全相同的分量取公共值。没有容差放宽、坐标吸附、自动配准、尺度拟合或分母调整。不会自动更新历史档案。对于其他网格，浮点坐标与闭边界的关系仍需结合实际存储值检查，尤其是旋转后的斜面和 ROI 边界。

## 量化对照与报告

- 斜三角形顶点为 `(0,0,0), (6,0,0), (1,4,3)`。6 个固定点含名义 1、2、3 mm 法向距离，面内零值、最近边 5 mm、最近顶点 6 mm。另测 6 对点云。每组双向报告的分母均为 6。脚本以标准库重新读取实际 PLY，分别用有理数换算声明单位、按用户声明的双精度变换计算，然后用有理数解投影和线段最小值，或穷举最近点。逐项核对归档顺序、RMSE、线性 P95、参考覆盖掩码和来源摘要。
- 正平移、米制双精度例，固定参考点到网格的 RMSE 为约 3.535534 mm、P95 为约 5.750000 mm，点到点也约为这两个值。阈值 2 mm 时，两组覆盖数均由原点的 3/6 变为 2/6。第二个点平移后的实际距离约 2.000000328 mm，已超阈值。保留此差异。源文件为单精度时，此量级的坐标间隔可达 0.5 m，点对点样例中四个距离已经为零。不能把这种重合解释为精度提升。
- **21 组配对**，包括 8 组平行面及 13 组斜面、角色互换和点对点对照。13 组对照的 `distances.npz` 新旧逐字节相同。按实际变换坐标独立计算，固定点距离的最大绝对差为 2.23 × 10⁻¹⁶ m 以内。记录中的 `reportedCovered` 始终对应参考到候选，`queryWithinLimit` 对应指定查询方向。反转方向时两者含义不同。记录脚本补存双向报告后重复执行，42 个归档与首轮一致，未重复计入分母。
- 新增一项回归先在旧评价器上失败（退出 1，四个子例失败），修后几何模块 **40/40** 通过，退出 0，含取消、重试和回放。用 [运行记录脚本](../../scripts/run_geometry_with_record.py) 分别生成两份记录，[比较工具](../../scripts/compare_geometry_reports.py) 带记录时识别源摘要不同，返回 `not_comparable`、退出 4。仅凭旧报告或回放的输入匹配无法确认评价器相同。保留原始记录和声明，按[对照说明](../GEOMETRY_COMPARISON.zh-CN.md)重新生成同版本结果。

## 复跑

在本候选根目录使用已验证的 Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0 和 plyfile 1.0.3。`RC151` 指向可信的基线源码根目录。脚本只在临时目录生成合成文件并将数值写到标准输出。

```sh
python3 -B -m unittest -v native.backend.tests.test_geometry_evaluation
python3 -B docs/validation/rc153-geometry-offset-2026-12-29.py "$RC151"
```

仅 Linux CPU。未执行实际 GUI、Windows、GPU、训练或实地扫描。未重编完整桌面程序，未安装或发布。此项不评价大数据性能。
