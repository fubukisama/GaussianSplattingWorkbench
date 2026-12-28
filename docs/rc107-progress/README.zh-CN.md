# RC107 · 固定相机测试组与新构建验收

[固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a9ab2d8bf7726872ce9366b58a961103914b5fcb) · [本轮实测](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/validation/rc107-cumulative-2026-12-28.zh-CN.md) · [机器记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/validation/rc107-cumulative-2026-12-28.json) · [RC105 交接](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9ccbed23b505561b92f0cc5f8852801f3ec69cd9/docs/rc105-progress/README.zh-CN.md)

**当前源码候选，未发布或安装。** [RC105](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5a6325b849806cd7471eeea685450371ac20208e) 合入 [RC103](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6372c554093ad8e1f9951fad49d4574bec1749e3)。分支 `cloud/gsw-rc107-20261228`，提交 `a9ab2d8bf7726872ce9366b58a961103914b5fcb`，树 `d4e166295888d83907c1a7c66a12f6be066b2970`。

## 固定相机工作流

- [看懂分组](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/validation/rc103-test-split-evidence-2026-12-28.zh-CN.md)　训练只选训练组的视图记录。不同文件可以有相同像素，测试位姿也可能与训练视图共同求解。跨组文件摘要不同，不能据此认定独立盲测。需另核位姿解算、联合束调整参与记录和视点空间关系。
- [核对有效区](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/validation/rc99-cumulative-2026-12-28.zh-CN.md)　保留原件和测试清单，检查明确的掩膜对应关系和缺测分母。[逐指标诊断](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/validation/rc100-masked-metric-availability-2026-12-28.zh-CN.md)没有完整 11×11 有效窗时 SSIM 未知。退出 3 表示 `hold`，不提供独立认证或公平排名。
- **本版实测**　Linux 合成资料。三语共享摘要 60/60，相机导入与准入 8/8，图像报告与掩膜 59/59。旧批次 18 个来源指纹和迁移前后 27 份文件保持原样，未启动训练。
- **本次新链接**　Linux 主程序 SHA-256 `ce6cfc56c5837018e53050c4f9841b836c800544c028cc3de9ecd5184a6d45c7`。无窗口裁剪、独立点云重建、取消和重试通过。CTest 选测 9/9，未选 181，QtTest 内另有 3 行因缺少外部材料跳过。

## 数据交付与待验边界

- [点云刷新](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/PLY_CACHE_REFRESH.md)　等长、同修改时间的替换仍可能命中旧缓存。新版本请另存，明确是独立 PLY 且写入结束后才重建。重建不能认证旧来源。[文本属性导出](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/TEXT_POINT_IMPORT.md)需明确选择保存版本与图层。
- [RC105 历史复核](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9ccbed23b505561b92f0cc5f8852801f3ec69cd9/docs/rc105-progress/README.zh-CN.md)　[LAS / LAZ](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/validation/rc101-las-laz-exchange-2026-12-28.zh-CN.md) 25 份、123 条记录，保留原始记录并单独核实单位。[SPZ](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/validation/rc104-gaussian-spz-roundtrip-2026-12-28.zh-CN.md) v3、v4 往返 18/18，拒绝或取消 13/13，重试 13/13。SPZ 是有损的三轴 3DGS 交付格式，请保留原始 PLY。上述两项本轮未重跑，RC106 不在本版中。
- [RC98 旧版离屏结果](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a9ab2d8bf7726872ce9366b58a961103914b5fcb/docs/validation/rc98-rc94-ui-smoke-2026-12-28.zh-CN.md)　RC94 三语启动 3/3、独立对话框 6/6，多模型 0/1，退出 2 时尚未触发导出。OpenGL 和 Xvfb 受限。此次无窗口验收未覆盖新程序的桌面行为。
- **Windows 逐机验收**　先备份程序、配置和工程及原件，核对回滚副本。固定上方提交和树，隔离构建并记录工具链、配置与 EXE 摘要。用合成工程重验三语文案和布局、视口、多模型、实际 Ctrl+E、跨应用粘贴、取消、重开。获准部署后从常用快捷方式确认实际进程路径与摘要。Windows、硬件 GPU、真实模型和训练仍待核实。

RC88/89、PTX 提速实验、控制点重准备和 Full Mip 质量重绑仍独立。历史失败和跳过项随上次交接保留。
