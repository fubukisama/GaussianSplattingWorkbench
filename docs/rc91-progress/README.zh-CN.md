# RC91 · 2026 年 12 月 28 日

[上一页 RC84](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d0c5b37755017797e8345054906e02800ccfb6e9/docs/rc84-progress/README.zh-CN.md) · [首选源码候选](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/8bf840a36af430b3d19acd60b797dbdc6f274437) · [本轮验收报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/docs/validation/rc91-cumulative-2026-12-28.zh-CN.md) · [测试回执](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/docs/validation/rc91-cumulative-2026-12-28.json) · [混合工程联测](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/docs/validation/rc91-cumulative-2026-12-28.py)

**打开、保存 E57 工程时会核对每一站的工作 PLY，包括隐藏站。** 同名或点数相等不能代替站记录一致。工作文件缺失或放错后，先保留工程、原始扫描和所有工作副本。按提示找回这份工程原来的 PLY，再重试。无法核实时，使用保留的原始 E57 另建工程，单独复核删点、姿态和显示选择。不会自动改写旧包或补签历史。

## 实测

- [RC86 官方格式](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/docs/validation/rc86-e57-compatibility-2026-12-28.zh-CN.md)与 [RC87 工程检查](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/docs/validation/rc87-e57-project-roundtrip-2026-12-28.zh-CN.md)在累计源码上重新执行。官方 libE57Format 3.5.0，六站 36,013 个输出点逐点核对，取消 10 次、错误 2 次，全部可在原目录重试。
- RC84 仍能把另一站的数据存入工程。RC91 在同名站、等点数站两组均拒绝错站打开、另存和读取旧错包。正常旧包可重开。三站删点后导出 3、2、2 点，输出与基线逐字节一致。
- 两个文本图层与三个 E57 站同处一个工程。缺件、放错站和取消都没有写出目标，找回原件后可在同一目标另存。原包、新包、搬移副本各导出 8 点，CSV 字节相同。旧标识交叉使用 2/2 拒绝。[Ctrl+E 和独立属性 CLI 用法](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/docs/TEXT_POINT_IMPORT.md)保持不变。
- 18 份旧计划及 18 份迁移副本严格重开，旁文件和评价选测 9/9，Full Mip 的 7 项正常选用及 33 项拒绝均符合预期。

## 版本和限制

`cloud/gsw-rc91-20261228` 固定提交 `8bf840a36af430b3d19acd60b797dbdc6f274437`，树 `c365dab37e522393853b3cdd9d227f7c5661916d`。依次继承 [RC84](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6e9c9b21c10cab2964f0dabdf50f3a449c94ab52)、[RC87](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6e619030372542c63c9829373d8a2ed5028df13e) 和 [RC86 验证材料](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2bd0acda5b4cfb1fb7d4eb1ccc6ace12026209f5)。

- **RC91 核对站声明和布局，仍无法发现所有等长点数据替换。** [RC88 完整摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fe466a35de4ee67cb2227f4216c78dd18e86ad70/docs/validation/rc88-e57-payload-identity-2026-12-28.zh-CN.md)和 [RC89 成本复核](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/aa0de131458c32210281005b65d2190beb9ca882/docs/validation/rc89-e57-payload-performance-2026-12-28.zh-CN.md)仍独立。请保留实验版原包，避免用本版另存而丢失实验版绑定字段。既有删点来源检查不变。
- [RC85 最终复核](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ada300b4545717da73373a7d44fe6eb45ca8b1d6/docs/validation/rc85-ptx-perf-confirmation-2026-12-28.zh-CN.md)仅一组通过预设条件，保留原 PTX 读取器。未合并 RC83、RC90 或其他实验。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)及 [Full Mip 留存预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1da32626590020faf729ab054153711ec207c8c6/docs/validation/rc77-full-mip-rescale-2026-12-28.zh-CN.md)仍独立，单模型定尺度无法重绑融合质量。
- 仅 Linux 合成数据和无窗口 CPU 测试。主窗口沿用 RC84 对象做局部链接，正式 CMake 仍缺 Qt6Svg。未完成整机构建、CTest、GUI、Windows、GPU、真实扫描与训练。未安装或发布。实机应沿用上一页的双机清单，改用本页提交和树，并在可丢弃的多站工程副本上检查隐藏站错误提示、旧包不变及原件复位后重试。
