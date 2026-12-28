# RC76 · 2026 年 12 月 28 日

[上一篇 RC75](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/703abe192a014b917a7f927970d487743aa6d065/docs/rc75-progress/README.zh-CN.md) · [首选源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/b1eed945d33bc2bab7ec0b7475f4de411605f197) · [三语导入指南](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b1eed945d33bc2bab7ec0b7475f4de411605f197/docs/TEXT_POINT_IMPORT.md) · [累计验收报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b1eed945d33bc2bab7ec0b7475f4de411605f197/docs/validation/rc76-cumulative-2026-12-28.zh-CN.md) · [数据与摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b1eed945d33bc2bab7ec0b7475f4de411605f197/docs/validation/rc76-cumulative-2026-12-28.json) · [工程复跑脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b1eed945d33bc2bab7ec0b7475f4de411605f197/docs/validation/rc76-cumulative-2026-12-28.py)

**来源明确规定 1 有效、0 无效时，才在“文件 → 导入文本点云（自选列）”中分别选择原始强度列和标志列。** 标志默认关闭。以强度 0、73、42 和标志 1、0、1 为例，启用后仍保留三点和原值 73，统计只计入 0 与 42。未选标志时，手选的强度列仍计入三个有限值。不要从列名猜测编码。旧工程照原记录读取，若需要修正，请保留旧工程并从原件另导新工程。交换有效位请用保留源属性的 PLY 或工程文件。

首选源码分支 `cloud/gsw-rc76-20261228`，提交 `b1eed945d33bc2bab7ec0b7475f4de411605f197`，树 `4b851f8084d2b75e91679b8144cfd915d0a69b38`。第一父为[累计 RC75](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ae9ebb47c681bb1d2541a3887bd43298ea88886e)，第二父为[显式强度标志](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e653ce479772048efec2840bd8c0d10b9ce066db)。未安装或发布。

- Linux CPU 合成实测，重编导入器及原生测试。关闭标志时 10/10 对工作 PLY 字节与 RC75 一致。14/14 导入、取消、重试、清单重开与裁剪对照通过，部分输入与前述样例重叠。同列重复分配、非法或缺失标志、宣称有效却缺测均拒绝。
- 5/5 单文件工程搬移后另存新版，10/10 重开并导出原坐标，5/5 裁剪后转米。核对原件、标志、七列映射、图层与非坐标属性。原生 PTX 测试通过。三语目录 3103 项，选取的源码覆盖 469 条消息，对话框仅检查语法。
- 旧锁定计划及迁移副本分别 12/12 保持指纹。[旁文件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.zh-CN.md)与[评价及取消](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.zh-CN.md)选测 7/7。Full Mip 自动选用 7/7，错迭代及缺件错配拒绝 33/33。仅模型定尺度仍不能重绑 Full Mip。[控制点重新准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)继续独立，旧成对标签需从原始资料复核，不改锁定指纹或检查点。

[无窗口构建范围](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)仍适用。完整构建及 CTest、Windows、GUI、GPU、E57 读入、完整裁剪 CLI、真实扫描及训练均未验证。
