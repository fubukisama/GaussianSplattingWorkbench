# 对照同一参考下的几何评价报告

在工作台中用同一份独立参考分别评价各方法。拿到每份结果目录中的 `report.json` 后，在仓库根目录运行下面的[只读命令](../scripts/compare_geometry_reports.py)。只需 Python 标准库。标签由用户指定，输出按输入顺序排列，不做排名。

```sh
python3 -B scripts/compare_geometry_reports.py --report A A/report.json --report B B/report.json --report C C/report.json
```

每个 `--report` 后写一个不重复的标签和一个文件路径。带空格的路径请加引号。可选 2 至 64 份，每份上限 16 MiB。默认显示中文表格，可加 `--language en_US` 或 `--language ja_JP`。加 `--json` 可在标准输出查看详细条件、摘要和分母。工具不创建文件，不扫描目录，不读取报告指向的原件或距离归档。

| 退出码 | 结果 | 处理 |
|---|---|---|
| 0 | `comparable` | 记录条件一致。按下表读双向结果。 |
| 2 | 参数、文件或 JSON 输入有误 | 检查路径、编码、重复键、标签和文件大小。 |
| 3 | `unknown` | 条件缺失、声明矛盾、尚未测量或无有效距离。查看各行 `reported_status` 和 `unknown`。 |
| 4 | `not_comparable` | 查看 `mismatches` 和各行相对第一份报告的 `differs_from_first`。 |

任一报告无法确认或条件有差异，整组均不显示测量值。保留旧文件，需要时另选同条件的报告，记录排除原因。旧 v1 报告缺少 `sampling.by_role` 时会显示 `missing_by_role`，即使整个组都缺失也不会代填。可从保留的输入另行[核对与复算](GEOMETRY_REPLAY_QA.zh-CN.md)，勿手改摘要。

## 读懂表格

| 列 | 含义 |
|---|---|
| 候选框架/单位 × s | 该候选声明的原坐标框架、单位及到共同评价框架的显式变换尺度。工具不会再次应用变换。 |
| 候选→参考 | 候选查询样本到参考目标的 RMSE、有限数/查询总数和缺测数。 |
| 参考→候选 | 参考查询样本到候选目标的同组统计。双向 RMSE 使用表头的评价单位，仅计有限距离。 |
| 覆盖/参考总数、有限超阈 | 覆盖数是反向有限距离 ≤ 阈值的数量。固定分母含 ROI 内的全部参考查询点。原报告 `missing_count` 包含有限超阈和缺测，两项在表中分开显示。 |

核对报告和内嵌请求的 v1 版本、参考身份与来源声明、参考变换、评价单位与框架、闭合 ROI、阈值、方向距离算法、采样计划、生成器和 NumPy 版本。参考 PLY 依据记录的文件 SHA-256，深度产品另核对清单摘要，解析平面依据完整定义的规范 JSON 摘要。各候选允许不同身份和显式变换，须能映射到同一评价框架。候选侧样本数按各自点数上限和 ROI 核对，逐行列示，不合并分母。

分侧记录还要与[实际采样规则](../native/backend/geometry_evaluation.py)相符。点云的重复坐标仍按行计权，网格依三角形面积抽样。全取点行和解析平面网格中心不用随机种子。随机采样时，候选使用请求种子，参考使用请求种子与 `0x6A09E667` 的按位异或值。相同条件不保证逐点配对。点云覆盖受密度影响，不能推断物理面积。

仅核对主结果的记录。无法仅凭摘要验证外部参考独立性、实际标定、原件、距离归档、训练方法或物理精度。报告未提供的软件构建版本也无法从 v1 模式号推断。详细 JSON 可能含框架名称、ROI 和摘要，分享前请复核。

## 合成验证与来源

基于 [RC48](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bec24667a92107fa0fdb691f66d7b4a5e6656959)，改编自[既有独立预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fdc8deed5fe27ea3ed5fdad6fde96029adc0455e/scripts/compare_geometry_reports.py)。RC48 的[原验证器](../native/tests/verify_geometry_report.py)比较两个版本的合成复算结果。此次入口复用预检逻辑，补充分侧校验、三语表格与标准库支持。旧工具使用 `--output`，本入口只写标准输出，使用 `--json` 查看详情。

在 Linux CPU 上用 [RC48 评价命令](../native/worker/geometry_evaluation.py)生成 6 份合成报告。固定参考是 z = 0 m 的单位方形，阈值 0.125 m，种子 3，每侧请求 4 点，参考为 2 × 2 网格中心，ROI 为 [0, 0, −1] 至 [1, 1, 1] m。三个候选与参考采用相同坐标轴和单位变换。

| 候选 | 候选→参考 RMSE（m） | 参考→候选 RMSE（m） | 覆盖 | 有限超阈 | 反向缺测 |
|---|---:|---:|---:|---:|---:|
| A，平移到 z = 0.125 | 0.125 | 0.125 | 4/4 | 0 | 0 |
| B，平移到 z = 0.25 | 0.25 | 0.25 | 0/4 | 4 | 0 |
| C，同面，仅保留 x ∈ [0, 0.5] | 0 | 0.1767766952966369 | 2/4 | 2 | 0 |

同组 3/3 行符合手算。另把参考移至 z = 0.125 m、单独把 B 的阈值改为 0.25 m，分别得到 `reference` 和 `threshold` 差异。将候选移至 z = 2 m 后，ROI 内没有候选样本，结果为 `unknown`。3/3 对照均隐藏整组数值，6/6 原报告文件摘要未变。

运行 `python3 -ISB scripts/test_compare_geometry_reports.py -v` 可复验[标准库测试](../scripts/test_compare_geometry_reports.py)。7/7 通过，含手制点云摘要、部分缺测、种子、条件差异、旧记录和三语输出。实际评价器用已有 NumPy 生成解析平面报告，对照命令与单测均在禁用第三方包的环境执行。未实测真实点云、网格、深度产品、桌面 UI、Windows、GPU 或训练。没有改动既有报告、指标、训练或安装设置，未发布。
