# RC75 · 2026 年 12 月 28 日

[上一页 RC74](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/38e41ddb83e1b5dbf77c262cb984ac78770898ec/docs/rc74-progress/README.zh-CN.md) · [首选源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/ae9ebb47c681bb1d2541a3887bd43298ea88886e) · [三语导入指南](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ae9ebb47c681bb1d2541a3887bd43298ea88886e/docs/TEXT_POINT_IMPORT.md) · [本轮验收报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ae9ebb47c681bb1d2541a3887bd43298ea88886e/docs/validation/rc75-cumulative-2026-12-28.zh-CN.md) · [逐例结果](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ae9ebb47c681bb1d2541a3887bd43298ea88886e/docs/validation/rc75-cumulative-2026-12-28.json) · [另存与坐标导出复核](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ae9ebb47c681bb1d2541a3887bd43298ea88886e/docs/validation/rc75-cumulative-2026-12-28.py)

**首选累计源码**为 `cloud/gsw-rc75-20261228`，提交 `ae9ebb47c681bb1d2541a3887bd43298ea88886e`，树 `430dd128eeb6a61184a1484b26154aa1f937dc82`。第一父为[累计 RC74](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d274724b77a26f085cb5f64110825bc2537efe14)，第二父为[强度列修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d262be577947c213bf35866affe49b2318d93046)。未发布或安装。

## 如何核对强度

- 打开“文件 → 导入文本点云（自选列）”。若存在唯一原始强度和工作台显示码，建议选择原始强度。只有已知标志或显示码时，不再将其作为强度测量。
- **独立有效性标志仍需人工核对。** 遇到 `intensity_valid` 或 `e57_intensity_valid` 时，RC75 留空强度建议。手选后不会自动应用标志。实测一组三点的中间读数为 73，标志为 0，直接选原始列仍会计入三次。请保留原件，先查明标志的实际含义，再在独立副本中把无效读数改为 `NA`，保留有效的 0，最后手选原始强度列。
- 旧工程保留历史选择。发现误选辅助列或漏选原始列时，请从留存的原始测量表另行导入并另存，勿覆盖原工程。显示码无法恢复原始强度。

## Linux CPU 合成验证

两版文本实现和测试分别重编。四种辅助列不再自动计入强度，原始强度与显示码两种顺序均保留 0、缺测、42。旧式工程重开 20/20，裁剪保留行逐字节一致 20/20。另测单文件另存搬移重开 8/8、源坐标 PLY 导出 8/8、裁剪后毫米转米 8/8。正常 XYZ、CSV、PTX 四图层对照的工作 PLY 全部一致。

11 份锁定计划及其 11 份迁移副本严格重开。[旁文件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.zh-CN.md)与[几何评价及取消](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.zh-CN.md)选测 7/7。Full Mip 选用 7/7，错迭代及缺件错配拒绝 33/33。仅模型定尺度仍不能重绑 Full Mip。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)继续独立，旧成对标签需从原始资料复核，不改动来源指纹与检查点。

[无窗口原生依赖范围](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)仍适用。E57 仅作为文本列名出现。完整构建和 CTest、E57 文件读取、完整裁剪 CLI、Windows、GUI、GPU、真实数据和训练仍待验证。
