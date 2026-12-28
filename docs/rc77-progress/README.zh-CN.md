# RC77 · 2026 年 12 月 28 日

[上一篇 RC76](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ea44fefe46fb36923be1dfe6b40e37bf28e6220e/docs/rc76-progress/README.zh-CN.md) · [首选源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/539d239757ddff70edfac0067c9592ea7f695509) · [三语导入指南](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/539d239757ddff70edfac0067c9592ea7f695509/docs/TEXT_POINT_IMPORT.md) · [累计验收](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/539d239757ddff70edfac0067c9592ea7f695509/docs/validation/rc77-cumulative-2026-12-28.zh-CN.md) · [数据与摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/539d239757ddff70edfac0067c9592ea7f695509/docs/validation/rc77-cumulative-2026-12-28.json) · [复跑脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/539d239757ddff70edfac0067c9592ea7f695509/docs/validation/rc77-cumulative-2026-12-28.py)

**颜色和强度标志均默认关闭。** 仅当原始资料明确规定 1 有效、0 无效时，在“文件 → 导入文本点云（自选列）”中将各标志分配到独立列。颜色需选齐 RGB。若无表头第七列是颜色标志，请先清除该列的强度建议。黑色有效时仍为黑色，无效时工作 PLY 写入中性灰显示色并保留原始分量。有效强度 0 仍参与统计。

原有工程不会自动重算。需要更正时请保留旧工程，从原件另行导入。普通 XYZ/CSV 只输出坐标与显示色，需保留原始属性和标志时请用工程或保留源属性的 PLY。当前候选未增加文本属性导出模式。

源码分支 `cloud/gsw-rc77-20261228`，提交 `539d239757ddff70edfac0067c9592ea7f695509`，树 `9fc2827d1f0121f66cf0d21cb958ef4e30cf93e9`。第一父为[累计 RC76](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b1eed945d33bc2bab7ec0b7475f4de411605f197)，第二父为[独立颜色标志](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/26fb80b8a838f0d750eae0672dad1af99986adc2)。未安装、未发布。

- Linux CPU 合成输入，重编原生导入核心及测试。默认关闭时 10/10 对工作 PLY 与 RC76 一致。颜色 10/10、强度 14/14 对照通过，样例有重叠。错误标志、重复分配、声明有效但 RGB 缺分量均拒绝。
- 同一份九列文件四种开关组合逐字段对照通过。连同两份 RC76 对照，6/6 工程迁移后另存，12/12 重开导出、6/6 裁剪转米，原始文件及 10 个非坐标字段均保留。
- 旧锁定计划与迁移副本各 13/13 严格重开。[旁文件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.zh-CN.md)与[几何评价及取消](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.zh-CN.md)选测 7/7。Full Mip 选用 7/7，错误迭代及缺件错配拒绝 33/33。仅模型定尺度仍不能重绑 Full Mip。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)保持独立，旧成对标签需从原始资料复核，保留锁定指纹与检查点。

三语目录校验 3108 项，所选源码覆盖 474 条消息，对话框仅检查语法。[无窗口构建限制](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)仍适用。完整构建及 CTest、Windows、GUI、GPU、E57、完整裁剪 CLI、真实扫描及训练均未验证。
