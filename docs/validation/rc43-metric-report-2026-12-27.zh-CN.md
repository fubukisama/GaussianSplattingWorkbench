# RC43 几何报告的分侧抽样记录

2026-12-27 · [基线 `27924b9b8126b5ddb955e29b2691c89dd558a90c`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/27924b9b8126b5ddb955e29b2691c89dd558a90c) · [使用说明](../GENERAL_RECONSTRUCTION.md) · [针对性测试](../../native/backend/tests/test_geometry_evaluation.py)

## 为什么补充

[桌面摘要](../../native/src/GeometryEvaluationDialog.h)已有双向计数和请求种子，[原说明](../GEOMETRY_REPORT_QA.zh-CN.md)也给出了参考种子的算法。旧 JSON 同时列出点云与网格的通用采样规则，未直接标明每侧实际选择的分支。以[固定样本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/55fcc7dc99a547e610ce1ba59672317d25ea7037/docs/validation/rc42-metric-sampling-2026-12-27.zh-CN.md)为例，两个位置各一行时覆盖 1/2。将命中位置写成 19 行时覆盖 19/20。几何位置与物理面积没有增加。

新生成的 v1 `report.json` 在 `sampling.by_role` 下分列 `candidate` 和 `reference`。[评价代码](../../native/backend/geometry_evaluation.py)直接在抽样分支记录 `method` 和 `seed_used`，点云另记逐行等权的 `weighting`。使用全部行、空候选或固定网格时不抽随机数，记录 `null`。旧报告缺此区块表示没有分侧记录。无需写回，复算仍以请求和原始输入身份为准。

## 合成复验

- 3 个新增测试通过 [CLI](../../native/worker/geometry_evaluation.py) 运行 4 组输入。原版 0/3，4 组均缺 `by_role`。更新后 3/3，包含在几何测试 32/32 内。混合大小写的 2DGS、3DGS 原始中心继续被拒绝。
- 正序、逆序各 8 行，限取 3 行后筛选 ROI，候选和参考留下 2 行与 1 行，覆盖为 1/1。两侧实际种子分别为 0 和 1779033703。另用最大 32 位无符号种子核对三角形、随机解析平面与固定网格。
- 重复行、抽样后筛选、双层网格、空候选各用两版 CLI 对相同的含输入哈希请求评价，再用 `--replay-report`、`--report-sha256` 和指定的两份原始 PLY 交叉复算。新版读旧版 4/4，旧版读新版 4/4。每组四份 NPZ 字节一致。将新报告的新增区块仅在内存中移除，按原方式序列化后与旧报告逐字节相同。输入与已保存报告均未改写。
- [外部对照脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/55fcc7dc99a547e610ce1ba59672317d25ea7037/docs/validation/rc42-metric-sampling-2026-12-27.py) 在本版复跑 26/26，另按哈希复算 2/2。逐项 JSONL 的 SHA-256 与基线相同，为 `cf8de647f0c5cbb59781676488d52a3e4ed3b2e2b12ab50a9fd9afef6cae5897`。[历史摘要](../../native/tests/verify_geometry_report.py) 9/9 与原记录一致。三语目录校验通过，语言测试 17/17。

在仓库根目录运行 `python3 -B -m unittest -v native.backend.tests.test_geometry_evaluation`。外部对照脚本取自上方固定提交，未并入产品分支。

仅 Linux CPU 合成测试。未修改桌面摘要、旧报告、采样策略、阈值、训练来源或默认参数。未验证第三方严格 JSON 解析器、GUI、Windows、GPU、真实模型精度、训练或安装。未发布。
