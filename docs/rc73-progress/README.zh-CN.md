# RC73 · 2026 年 12 月 28 日

[上一页 RC72](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/694cff48ea16680b4e430e618b926da858004d77/docs/rc72-progress/README.zh-CN.md) · [首选累计源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a152d5694d41158ebc40a57c733e99a17559c215) · [RC73 验收报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.zh-CN.md) · [实测摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.json) · [12 组对照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-scale-sidecar-2026-12-28.json)

**首选源码**为 `cloud/gsw-rc73-20261228`，提交 `a152d5694d41158ebc40a57c733e99a17559c215`，树 `1f17928c52f1e1a24aa6663b7bbe1cf83856ce59`。第一父为[累计 RC72](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a4d2f8a8f92af43249aaa501fac2691571983031)，第二父为[质量旁文件保护](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/cca89717b54bf2693ab81a1df336cbc373be7c25)。保留旧版和已有交付，未发布或安装。

## 模型定尺度

- **报告和新版本分开保存。** 命令行选择 PLY 模型时，报告或版本目录不能占用同目录的同名 `.camera-scale.json`、`.quality.json`、`.cameras.json`。没有同名坐标及相机文件时，同时保护该目录旧式共享 `cameras.json`。若已出现冲突，请先保留原包和输出，从可信原资料在独立目录恢复后再检查。不要删除附件。
- **桌面手动另存仍要避开这些名称。** 默认操作会在工程 `.gsw/scale` 下分开生成报告和版本。本轮按默认布局验证命令，未修改或实测 GUI 手动另存。请勿将报告放入上级共享相机位置。
- **Linux CPU 合成验证。** 定尺度 39/39，worker 选测 4/4，几何选测 4/4。质量旁文件冲突 12/12 写入前拒绝，原包可重开，换名重试 12/12。两类相机名称经无窗口工程保存复核。普通点、2DGS、3DGS、网格的 12 份正常报告与 38 个版本文件均和 RC72 逐字节一致。
- RC62 至 RC68、RC70、RC72 共 9 份旧锁定计划及 9 份迁移副本严格重开。旧合法普通交付 6/6 复用。原生 Full Mip 正确选择 7/7，错迭代及缺件错配 33/33 拒绝。仅模型定尺度仍无法重绑 Full Mip，须保留全部附件。
- [RC72 网格内存与取消](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.zh-CN.md)保留，未重测峰值。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)继续独立，旧版成对标签可能漏检。请从原始资料复核，必要时另建版本与批次，保留旧指纹及检查点。
- [原生无窗口构建范围](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)仍适用。完整 CMake 构建、CTest、Windows 快捷方式实际启动、GUI、GPU、真实训练和安装均待验收。
