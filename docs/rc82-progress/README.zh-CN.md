# RC82 · 2026 年 12 月 28 日

[上一篇 RC79](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5f0f2423d09803de092f97999647900dd8c596a7/docs/rc79-progress/README.zh-CN.md) · [首选源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/00fb0fd7ba75110b622913657c4006be38418716) · [累计验收](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/00fb0fd7ba75110b622913657c4006be38418716/docs/validation/rc82-cumulative-2026-12-28.zh-CN.md) · [逐轮数据](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/00fb0fd7ba75110b622913657c4006be38418716/docs/validation/rc82-cumulative-2026-12-28.json) · [复跑脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/00fb0fd7ba75110b622913657c4006be38418716/docs/validation/rc82-cumulative-2026-12-28.py) · [三语导入与属性导出指南](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/00fb0fd7ba75110b622913657c4006be38418716/docs/TEXT_POINT_IMPORT.md)

**XYZ 和 CSV 点云导入**复用读行缓冲区，减少无引号行的临时字符串。默认列、双精度、单位与两遍源文件核对不变。含引号行保留原解析器。对于带 0/1 有效位的原表，仍需按来源定义明确选择颜色和强度标志。

## 累计 RC79 与 RC82 的同场对照

每组 32,768 点，Linux QtCore 合成数据，交替顺序 6 对。下表为原生预览和转换的耗时中位数。再次导入先在同一进程完成一次转换并释放暂存。

| 入口 | 首次 | 同进程再次 |
|---|---:|---:|
| 默认 XYZ | 422.4 → 103.9 ms | 124.3 → 90.3 ms |
| 双标志 CSV | 417.8 → 107.2 ms | 150.7 → 115.2 ms |

- 24 对工作 PLY 哈希、元数据和进度序列一致，另取首次与再次的完整输出逐字节比对。峰值常驻内存无稳定下降，轮询间隔有波动，不能外推桌面交互时间。
- 15 组合法及 18 组拒绝用例、5 组混合分隔与引号控制、10 次取消、两次重试通过。两遍读取间源表发生等长修改时，两个版本均停止提交，重新预览后读到新值。
- [快照与单文件导出](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/00fb0fd7ba75110b622913657c4006be38418716/scripts/export_text_point_attributes.py)使用新核心转换的工作 PLY，四份回执与累计 RC79 一致。快照需可信版本记录、明确指定工作 PLY 及必要的删点文件。只有旧清单时仍不可确认历史数据身份。
- 16 份锁定计划和 16 份迁移副本严格重开。旁文件与评价选测 7/7。Full Mip 已有选用规则 7/7，错迭代与缺件错配 33/33 拒绝。未调整训练来源、锁定检查点或评价规则。

[独立 RC80 原报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/7203de88d112e15267362a87a0c68ae3b468998b/docs/validation/rc80-scan-import-performance-2026-12-28.zh-CN.md)与[原始数据](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/7203de88d112e15267362a87a0c68ae3b468998b/docs/validation/rc80-scan-import-performance-2026-12-28.json)单列。其 98,304 点再次导入有 11/12 对更快。仅复用缓冲区的探索版曾出现 CSV 再次导入回退，未单独采用。不同批次的耗时不混算。

## 版本与边界

源码候选 `cloud/gsw-rc82-20261228`，提交 `00fb0fd7ba75110b622913657c4006be38418716`，树 `f4c285567eca37f3276e80441a5988afe01e033d`。第一父为[累计 RC79](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/190b5ed83e183caf4886ba35b7bc91eac3ebd850)，第二父为[独立 RC80](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7203de88d112e15267362a87a0c68ae3b468998b)。RC81 桌面交互专项暂不合入。

[Full Mip 留存预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1da32626590020faf729ab054153711ec207c8c6/docs/validation/rc77-full-mip-rescale-2026-12-28.zh-CN.md)和[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)仍独立。新尺度数据集不会生成新模型，单模型质量重绑仍拒绝。旧成对标签需从原件复核，不改旧指纹和锁定记录。

[构建限制](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)仍适用。PTX 未优化或测试，E57、完整 GUI、Windows、GPU、真实扫描、实际训练、完整构建与 CTest 均未验。未发布或安装。
