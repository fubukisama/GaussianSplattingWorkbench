# 2026-12-28 进度 · RC65 旧工程与评价兼容性

**后续验证优先使用 [RC65 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/e81ccf229ba8d2db78c230c385828bbca4d4b779)。** [cloud/gsw-rc65-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc65-20261228) 的提交为 [`e81ccf229ba8d2db78c230c385828bbca4d4b779`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e81ccf229ba8d2db78c230c385828bbca4d4b779)，Git tree 为 `39e57b371c3e0b6f7a007e4792de5d706f8b7e17`。[RC64 记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/22239de2f20d2b0d880ce449bcfa674352dc9c66/docs/rc64-progress/README.zh-CN.md)与独立报告保留原验证时的结论。本次合入下列两个 RC64 子提交，仅三语更新日志有共同改动。

| 顺序 | 来源 | 对用户文件的影响 |
| --- | --- | --- |
| 第一父提交 | [PLY 几何评价](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5fdb13ad5b4eb7cab1b0c930e73424c40d82efa2/docs/validation/rc65-evaluation-ply-xyz-2026-12-28.zh-CN.md) · [`5fdb13ad5b4eb7cab1b0c930e73424c40d82efa2`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5fdb13ad5b4eb7cab1b0c930e73424c40d82efa2) | 支持每轴唯一的混合大小写坐标，拒绝重名或列表坐标。 |
| 第二父提交 | [原生 PLY 读取](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/acdde00c46cd67c40346de8bc49df9ba6083faaf/docs/validation/rc64-native-ply-axes-2026-12-28.zh-CN.md) · [`acdde00c46cd67c40346de8bc49df9ba6083faaf`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/acdde00c46cd67c40346de8bc49df9ba6083faaf) | 同一轴出现两列时停止加载、遍历和裁剪。工程清单仍可保留该层。 |

## 旧工程先保留原件

当 `X` 与 `x` 同时存在，RC64 原生读取器取第一列，旧评价器取小写列。二者可能记录不同位置。**不要沿用这类旧结果，也不要靠调整列序猜测。** 先为原工程、旧程序、原始模型、配套记录和历史报告分别保留独立备份。只在副本中排查，先向上游核实列义和单位，再另建每轴唯一的文件，重新导入并复核变换、删点和对应关系。依据不足时停用该层。RC65 不会修复已经算错的结果。

本轮用 Linux CPU、Qt 6.8.2 和 GCC 14.2，在 `QCoreApplication` 下调用 [WorkspaceDocument](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e81ccf229ba8d2db78c230c385828bbca4d4b779/native/src/WorkspaceDocument.cpp)、[PlyPointCloudLoader](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e81ccf229ba8d2db78c230c385828bbca4d4b779/native/src/PlyPointCloudLoader.cpp) 和恢复存储模块。RC64 实际创建并保存两份带快照的合成 `.gsw`，随后由 RC65 重开。

- **原包 2/2 重开。** 五层包中，普通点云、网格、2DGS、3DGS 和毫米制 `X/y/Z` 网格均可读取和遍历。六层包把冲突层设为活动层，RC64 读到 1000–1200，另一列为 10–12。RC65 在首个顶点回调前拒绝该层，其余 5/5 正常。两次冲突层裁剪均拒绝，未生成目标。
- **另存 2/2，再次打开成功。** 仅传入可读普通层的删点快照。五层包保留 1 份删点掩码，六层包保留 2 份，含不可读层。场景清单、图层 ID、变换、显隐、历史快照及两包各 16、18 项数据文件内容与原包一致。另存会变更工程名、修订与时间记录。两份原包的 SHA-256 均未变。
- **恢复与失败保护。** 在原包及副本的工作会话中恢复快照 4/4，重新打开磁盘文件仍为恢复前状态。源大小不符的删点提交 4/4 在写入前被拒绝。只对测试副本操作，取消写入 2/2、过期修订提交 2/2 均未覆盖目标。当前修订仍可主动保存，未增加全局只读锁。不要将原件选作保存目标。

## 重新评价及锁定批次

- 从重开的六层包中取出普通点云和毫米网格，用 [运行记录入口](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e81ccf229ba8d2db78c230c385828bbca4d4b779/scripts/run_geometry_with_record.py) 各评价一次，2/2 报告与源码摘要相符。另用 RC64 生成冲突层旧报告，提供匹配的原报告摘要和输入后，RC65 仍以 `geometry_invalid_ply_coordinates` 拒绝回放，未生成输出。该轮 21 份工作文件、旧报告和距离归档未变。普通小写旧报告可回放，距离归档一致。直接评价 2DGS、3DGS 中心均被拒绝。
- 对同一小写样本，RC64 和 RC65 的报告、距离归档逐字节相同，评价器源码摘要不同。[比较器](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e81ccf229ba8d2db78c230c385828bbca4d4b779/scripts/compare_geometry_reports.py) 提供两份实际 `--evaluator-records` 时，仅 `evaluator_declaration` 不一致，返回 `not_comparable`、退出 4，JSON 隐藏测量值，CSV 只有表头。同版小写与混合大小写对照返回 `comparable`、退出 0，CSV 有两行数据。声明为 `verified=false`，缺声明不能推断版本相同。应在同一版本、环境、参考和协议下将全组重新评价到新目录，保留每份真实运行记录。
- RC64 用四张合成照片执行 `solve`、`create-version`、`preview`、`create-plan`。RC65 通过 `inspect`、重新预览、严格重开与迁移副本复核。另严格重开 RC62 和 RC63 的既有合成计划。三批 18 项来源指纹及计划摘要一致，RC64 的四个任务 ID 保留，三批均无训练尝试。更换照片、来源指纹变化及求解记录无法重放均被拒绝。
- **[控制点重新准备候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)仍独立，未合入。** RC65 旧求解器仍可能漏检成对标签冲突，已有合成例中 16 mm 超出 10 mm 容差。旧计划可打开不能证明检核合格。须从原始资料逐对核查，合格后另建版本与批次，保留旧解、指纹、结果和检查点。

Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0、plyfile 1.0.3。独立报告中的 37/37、3/3、14/14 及原生 12/12 沿用原记录，本轮只计上述组合验证。未实测完整 GUI、Windows、硬件 GPU、真实训练、实景精度、完整构建、安装或快捷方式。未发布。
