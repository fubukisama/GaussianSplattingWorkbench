# RC72 · 2026 年 12 月 28 日

[上一页 RC70](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8e653225fa9cfeadf72d7954723353f20eb51876/docs/rc70-progress/README.zh-CN.md) · [首选累计源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a4d2f8a8f92af43249aaa501fac2691571983031) · [验收报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.zh-CN.md) · [逐轮数据](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.json) · [合成复算脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.py)

**首选源**为 `cloud/gsw-rc72-20261228`，提交 `a4d2f8a8f92af43249aaa501fac2691571983031`，树 `efb6549bfda3f672aa9e13aa2bd29cf8492d4b53`。第一父保留[累计 RC70](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ebd1117dbcb4150c50a557a4e4d502e2efc693bb)，第二父为[发布前取消修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b6e82b9039ab3bf256288a4dd7cddf630440cf19)，包含[网格内存优化](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c5b646996dca2cf432433b9c96fb272c569b7dcf)。未发布或安装。

## 如何使用

- **复算历史结果**　保留报告、运行记录与原始文件。用同一程序和环境在不同新目录逐份复算，带上各自的报告摘要及明确选择的输入。用 `compare_geometry_reports.py --evaluator-records` 对照记录。声明不同、参考不同或阈值不一致返回 4，缺记录返回 3，CSV 均只有表头。不提供可选记录时无法判定实际运行版本。声明相符也不能证明参考独立或模型精度。
- **取消后重试**　若在写报告时收到取消回执 `geometry_evaluation_cancelled`、退出 130 且目标目录不存在，可重试原目标。最终检查与目录重命名之间仍有竞争窗口。若结果已提交，保留该目录并核对回执，另选新目标复算。

## Linux CPU 合成验收

- 几何评价 39/39，运行记录和比较器 17/17。上轮两份 RC70 报告在 RC72 同批复算，报告和距离文件与各自原件相同。另测网格复算，显式重选文件会更新请求里的路径和摘要。
- 51,200 个三角面、每方向 1,024 个样本。6/6 对新进程峰值 RSS 较低，中位数从 51,520 降到 42,168 KiB，约省 18.15%。1 对耗时更长。相同请求的双精度距离归档及报告逐字节一致。不外推到整套软件。
- 新评价和复算分别 3/3 在写报告时取消，均未留下目标或暂存物，原目标重试 6/6。原始资料与已发布结果保持不变。
- RC62–68 及 RC70 共 8 份锁定计划和 8 份迁移副本严格重开。普通 2DGS、3DGS 合法归档均能重新导出。Full Mip 完整交付 7/7 正确选用，错迭代 7/7 和缺失或错配 26/26 拒绝。请保留整组附件，仅模型定尺度仍不支持重新绑定 Full Mip。
- [控制点重准备候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)保持独立。旧版成对标签冲突可能漏检，须从原始资料逐对复核，合格后另建版本和批次。不要改写旧指纹或锁定检查点。

[RC70 无窗口编译证据](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)记录此前直接运行的 9 个测试程序和其他探针。本轮比对原生源码和二进制摘要后复用交付选择探针、工程驱动，未重编桌面。当前环境缺 CMake、CTest、E57Format 和部分 Qt 开发组件。完整构建、CTest、正常快捷方式启动的 Windows 实机、GUI、GPU、训练和安装仍待验收。
