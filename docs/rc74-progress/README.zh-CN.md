# RC74 · 2026 年 12 月 28 日

[上一页 RC73](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/159667076cae914c2c3d62671bd7f15c4917b049/docs/rc73-progress/README.zh-CN.md) · [首选累计源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/d274724b77a26f085cb5f64110825bc2537efe14) · [本轮验收报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d274724b77a26f085cb5f64110825bc2537efe14/docs/validation/rc74-cumulative-2026-12-28.zh-CN.md) · [逐例数据和摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d274724b77a26f085cb5f64110825bc2537efe14/docs/validation/rc74-cumulative-2026-12-28.json) · [单文件工程复核脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d274724b77a26f085cb5f64110825bc2537efe14/docs/validation/rc74-cumulative-2026-12-28.py)

**首选源码**为 `cloud/gsw-rc74-20261228`，提交 `d274724b77a26f085cb5f64110825bc2537efe14`，树 `0f986eb88e996482c679ef60537c1f2ba0ed5a3b`。第一父是[累计 RC73](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a152d5694d41158ebc40a57c733e99a17559c215)，第二父是[首行识别修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e572b64d771b528d64066c403a382e76a6e00b8a)。尚未安装或发布。

## 导入 XYZ、CSV 时先核对首行

使用“文件 → 导入文本点云（自选列）”可查看原始行号。若无表头的首条记录全是缺测标记或非有限值，RC74 会保留它并拒绝无效坐标，避免悄悄少导入一点。确有列名时才手选首行为表头。旧工程若存在疑问，请保留原工程和原始资料，逐一核对点数、列和单位，从已核实的独立副本重新导入并另存。不会自动补点或改写历史结果。

## Linux CPU 合成验收

- 重新编译两版原生文本导入单元。旧版 5/5 误跳首行，新版 5/5 拒绝且不留部分点云，独立有效副本 5/5 重试通过。真表头、无表头六列 XYZ、自定义列名和 Cyclone ASCII PTX 均做了对照。
- 旧式 JSON 工程 2/2 重开。四图层单文件工程 2/2 搬移后重开，逐层保留标识和元数据。两版的 4 份工作 PLY 字节相同。按合成长度关系输出 4 份米制版本，坐标逐值核对，各层的 10、14、7、3 个非 XYZ 字段分别逐字节一致。无单位 XYZ 使用显式合成基准。
- 10 份旧计划及 10 份迁移副本严格重开。普通旧交付 6/6 复用，Full Mip 正确选用 7/7、错迭代及缺件错配 33/33 拒绝。仅模型定尺度仍不支持 Full Mip 重绑。[相机旁文件保护](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.zh-CN.md)及[几何评价与取消](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.zh-CN.md)选测 7/7，未重测内存峰值。
- [控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)继续独立。旧成对标签冲突需从原始资料复核，不改指纹及检查点。复用[无窗口工程组件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)，完整构建、CTest、E57、实际扫描、Windows、GUI、GPU、训练和安装仍待验收。
