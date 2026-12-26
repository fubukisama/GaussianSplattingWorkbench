# 同条件审阅多份独立几何报告

已有不同方法的 `report.json` 时，可以用 `scripts/compare_geometry_reports.py` 审阅它们的**主结果**。只读用户逐项指定的报告，不读取报告中保存的路径，不启动训练、渲染或几何复算。适用于用户提供的不同重建方法。方法标签由用户填写，工具无法从点云识别训练方法。

## 使用

在仓库根目录，用安装了 NumPy 的现有 Python 运行。每份报告给一个不同的标签和一个显式路径。可传 2 至 64 份，每份最多 16 MiB。输出必须是新文件。

```bash
python scripts/compare_geometry_reports.py --report A A/report.json --report B B/report.json --report C C/report.json --output review.json
```

| 退出码 | 结果 | 怎样处理 |
|---|---|---|
| 0 | `comparable` | 读取 `conditions` 及各项 `reports[].measurements`，顺序与输入相同。 |
| 2 | 输入或输出错误 | 检查路径、重复键、重复标签、非有限 JSON 数值或已存在的输出。 |
| 3 | `unknown` | 查各项 `reported_status` 和 `unknown`。可能缺元数据、无有效距离、单位未知，或同份报告内部矛盾。 |
| 4 | `not_comparable` | 查 `mismatches` 及各项 `conditions`，例如参考、单位、ROI、阈值或抽样方式不同。 |

任一输入未知或条件不同，整组均不输出测量值。需要缩小比较范围时，请明确选择同条件的报告重新运行，并注明剔除原因。不要手改旧摘要以强行通过。

## 怎样读结果

- 输入采用 `gsw.geometry_evaluation/1` 及其内嵌 `gsw.geometry_evaluation_request/1`。报告文件逐字节计算 SHA-256。原始 PLY、深度产品清单及其 PLY 的 SHA-256 取自报告。解析平面用完整定义的规范 JSON 摘要。候选身份单列，不要求不同方法有相同点数、变换或文件哈希。
- 核对参考身份、来源声明、参考变换、评价坐标系及单位、闭合 ROI、阈值、抽样数与种子、网格、NumPy 版本和两个方向的距离算法。点云、网格或解析平面的目标距离定义不同会阻止比较。同一评价单位下，原始坐标按各自报告中的显式变换解释。参考侧的声明或版本差异也可能触发保守拒绝。
- `candidate_to_reference` 和 `reference_to_candidate` 分别列出有限距离的 RMSE、有限数、缺测数和查询总数。单位见 `evaluation_frame.unit`。仅对主结果生效，不使用拟合诊断、尺寸或分位数。
- 完整率 `completeness.fraction` 的固定分母是 ROI 内所有参考查询点。检查每个方向的 ROI 外计数及采样前后数量。点云的实际抽样数最多为其顶点数。覆盖数为有限距离小于等于阈值的点数。原报告 `missing_count` 包括超阈和缺测，输出拆为 `finite_above_threshold` 与 `missing`。任一方向无有效距离则整组为未知。
- `paired_queries_verified`、`source_files_verified` 和 `reference_independence_verified` 均为 false。工具只比较记录的条件，没有读取 NPZ 中的查询坐标、复核原始资产或审计外部独立性。相同种子、摘要声明和分母不能证明逐点配对。报告可能存在未被发现的错误。可另行[选择原件核对与复算](GEOMETRY_REPLAY_QA.zh-CN.md)。

## 四点合成对照

取单位正方形四个角点，参考 z 为 0 m，阈值 0.125 m，每侧请求 4 点，种子 3，ROI 保留全部查询。A 整体偏移 0.125 m，B 偏移 0.25 m，C 与参考重合但少一个角点。

| 候选 | 候选 → 参考 RMSE（m） | 参考 → 候选 RMSE（m） | 覆盖 | 有限超阈 | 参考侧缺测 |
|---|---:|---:|---:|---:|---:|
| A | 0.125 | 0.125 | 4/4 | 0 | 0 |
| B | 0.25 | 0.25 | 0/4 | 4 | 0 |
| C | 0 | 0.5 | 3/4 | 1 | 0 |

C 的三个点都在参考上，第四个参考点到最近候选点仍有 1 m。B 如果单独改用 0.25 m 阈值就变为 4/4，与 A 的旧阈值不兼容。空重建的两个方向无有效距离，不能据 0/4 将它与 B 等同。点云最近点覆盖受点密度影响，不能认证连续表面或真实物理精度。

复验命令需要现有评价器的依赖（含 plyfile）。测试生成临时合成数据，无需真实场景。

```bash
python -B -m unittest -v scripts.test_compare_geometry_reports native.backend.tests.test_geometry_evaluation
```
