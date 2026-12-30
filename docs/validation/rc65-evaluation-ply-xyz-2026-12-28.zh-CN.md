# RC65 候选验证 · PLY 几何评价的坐标列

2026-12-28 · 基于 [RC64 `86c26fc0`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/86c26fc0435e49e3efb08aefac1920f5e6191027) · Linux CPU 合成输入

**旧报告中的零误差可能来自选错列。** 如果原始 PLY 同时含有 `X` 和 `x` 等重名坐标，先从生成软件核对各列含义。保留旧模型和报告，使用每轴唯一的独立副本，在新目录重新评价。仅看旧报告无法确定原来用了哪一列。评价器源码摘要已变，比较同一组结果时应使用同一版评价器和一致环境重算全组，保留每份报告的真实声明。

## 复现与修改

[独立评价命令](../../native/worker/geometry_evaluation.py)通过 [评价器](../../native/backend/geometry_evaluation.py)调用 `plyfile.PlyData.read`。原版固定取小写列。[原生读取器](../../native/src/PlyPointCloudLoader.cpp)的 `findProperty` 忽略大小写并选第一个匹配字段。

在合成点云中，`X` 在前，值为 −4499999125 mm，`x` 在后，值为 −4500000125 mm。用显式变换 `x′ = x × 0.001 + 4500000.125` 后两列分别是 1 m 和 0 m。参考点横坐标为 0 m，其余两轴相同。原版使用后列，双向 RMSE 均为 0 m，覆盖为 1/1。互换两侧后仍然如此。现版拒绝歧义，不自行认定哪一列正确。

改动仅在读入顶点的位置。沿用 [RC64 导出规则](rc64-ply-position-fields-2026-12-28.zh-CN.md)，按 XYZ 顺序取每轴唯一数值标量，保留原列名，转换到 float64。解析逻辑留在评价器文件内，使[运行声明脚本](../../scripts/run_geometry_with_record.py)生成的源码摘要覆盖该逻辑。高斯中心拒绝、索引与三角形检查、单位和变换、采样、ROI、分母、阈值及报告结构均未改。

## 实际 CLI 对照

使用 `--config` 与新建的 `--output-directory`。输入为带颜色、32 位标签和额外属性的毫米点云或三角网格，网格还带材质索引和逐角 UV。轴顺序为 `Z/X/y`，类型分别为 int32、float64、float32。X 取 −4500000125 mm，显式变换到局部 0 m。另一个文件的查询点距目标分别为 0.125 m 和 0.25 m。目标作为候选时，阈值为 0.125 m，覆盖 1/2，超出阈值 1/2，参考到候选 RMSE 约为 0.1976423538 m。边界点计入覆盖。

| 对照 | RC64 | 本候选 |
| --- | --- | --- |
| 混合大小写，ASCII、小端、大端，候选与参考互换 | 0/18 成功 | 18/18 成功，逐组比较同版小写输入，双向统计、覆盖、采样及距离归档均一致 |
| 同一批小写输入，路径与摘要固定 | 18/18 成功 | 18/18 的 `report.json` 和 `distances.npz` 分别与旧版逐字节相同 |
| 全大写点云，两个角色 | 0/2 成功 | 2/2 正确 |
| 重名标量、标量与列表重名、单值列表作坐标，两个角色 | 6/6 误收 | 6/6 拒绝，未生成目录 |
| 缺轴、非有限坐标，两个角色 | 6/6 拒绝 | 6/6 拒绝，混合拼写的 NaN 现在定位为非有限值 |
| 直接读入 RC64 记录坐标命令导出的毫米点云及网格 | 0/2 成功 | 2/2 成功，同一目标名重试，覆盖均为 1/2 |

18 组包括点云 6 组和网格 12 组。点目标使用 SciPy 精确近邻，网格分别使用 `--mesh-search numpy` 和 `bvh`。检查输入摘要、输出归档摘要及源文件字节。离散合成对照不代表实测精度。

## 历史记录与版本

| 评价器 | 本次运行的源码 SHA-256 |
| --- | --- |
| RC64 | `a65ce3fe179a4e1bc5887d579c4af265119b3b255aba546146dbaf971fe7db2c` |
| 本候选 | `be0b6ea128cca6065a0778c3021900226e4a17f290006804f8736630417159d5` |

- 使用 `--replay-report`、`--report-sha256`、`--candidate-input` 和 `--reference-input` 锁定报告和输入。旧版正常小写点云与新版混合网格各复算一次，均核验身份并保持距离归档一致。三个旧版歧义或列表坐标报告即使输入摘要匹配也被拒绝。另换用数值相同但字节不同的文件，触发 `geometry_replay_input_mismatch`。四次失败后，同一目标名仍能合法复算。
- 对同一小写网格，报告字节一致，运行脚本给出的源码摘要不同。[比较工具](../../scripts/compare_geometry_reports.py)带 `--evaluator-records` 返回 `not_comparable`，退出码 4，唯一差异为 `evaluator_declaration`，未给出分数。同版重算的小写和混合大小写候选在同一参考及协议下返回 `comparable`，退出码 0。两次均为 `verified=false`，声明不构成独立认证。未提供声明的旧报告不能据此认定评价器一致。

## 复跑

```sh
python3 -B -m unittest -v native.backend.tests.test_geometry_evaluation scripts.test_run_geometry_with_record scripts.test_compare_geometry_reports
```

Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0、plyfile 1.0.3。[评价回归](../../native/backend/tests/test_geometry_evaluation.py) 37/37，运行声明 3/3，报告比较 14/14。新增两项在 RC64 上均未通过，在本候选上均通过，已计入 37 项。上表命令对照另计。

仅验证 Linux CPU。未运行 GUI、Windows、GPU、训练、完整构建或实景测量，未安装或发布。旧报告和输入文件不会自动改写。
