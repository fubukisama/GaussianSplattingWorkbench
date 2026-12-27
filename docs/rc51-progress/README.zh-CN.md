# Gaussian Splatting Workbench · RC51 进度

2026 年 12 月 27 日 · 05:08 UTC 快照

**[RC51 累计源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/5dfe1a2f614b8ca6b452117ca0af701cb4dcb09f) · 未发布，未安装。** [合并提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5dfe1a2f614b8ca6b452117ca0af701cb4dcb09f) 为 `5dfe1a2f614b8ca6b452117ca0af701cb4dcb09f`。请从固定源码链接复查应用。进度分支沿用原有应用文件，只追加索引。

[机器清单](index.json) · [RC48 及更早](../rc48-progress/README.zh-CN.md) · [历史限制](#历史限制)

## 几何报告怎样比较

- [RC51 合并复核](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5dfe1a2f614b8ca6b452117ca0af701cb4dcb09f/docs/GEOMETRY_COMPARISON.zh-CN.md) 保留 RC50 表格用法。可加 `--evaluator-records`，按报告原始字节的 SHA-256 核对另存的[评价器声明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/af38fdc631ddf9f0a1ea31ac532cb403b4675b93/docs/GEOMETRY_COMPARISON.zh-CN.md)。**`same` 仅表示所填字段一致，`verified` 始终为 `false`。** 历史评价器的实际运行版本仍需原始记录。不要用当前版本补填。
- 合并复核中，与 RC50 的命令对照 5/5、虚构声明控制 4/4 符合预期。相同声明保留 3 行 × 30 列。声明不同、缺条目、报告摘要过期均为 0 行，退出码依次为 4、3、3。表格没有声明列，保留原始 JSON 和清单。
- [RC49 三语入口](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8876496c8a8cb84d883ac7636534fd7a3f7ca12c/docs/GENERAL_RECONSTRUCTION.md) 收录[只读对照工具](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e7fd9985df672e7dc18943b342486b82d50b4f99/docs/GEOMETRY_COMPARISON.zh-CN.md)，按输入顺序列出双向 RMSE、覆盖和缺测。条件不全或冲突时整组隐藏测量值。初版标准库测试 7/7，加入声明核对后 12/12，含新增 5 项。不同版本的分母分开记录。

## 导入和表格

[RC50](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6407bf368cade5c2311d5e8b9c0add572e98a894/docs/validation/rc50-2026-12-27.zh-CN.md) 合入[XYZ/CSV 表头修复](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9e3886e74b942c45542b7790edc8e673f581aa8c/docs/validation/rc49-text-cloud-2026-12-27.zh-CN.md)和[现有 JSON 转表格示例](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d56803bf493154cfbd7f261c18d77c3b33efb486/docs/GEOMETRY_COMPARISON.zh-CN.md)。字段注释后有明确的非数值三轴表头时，自动检测优先识别实际表头。QtCore 合成对照 14/19 → 19/19，新增 5 项与手选表头的工作 PLY 摘要一致。未自动换算坐标，未扩展 PTS 支持。完整原生测试文件只做过语法检查。

## 独立验证与验收计划

以下四项均未合入 RC51。

- [PTX 多站读取](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2f152ce1a3c317f46b44e1bc6a998bbf517603e9/docs/validation/rc48-ptx-station-2026-12-27.zh-CN.md) · 6/6 份合成文件，9/9 个多站顶点区与单站相同。没有验证其他方言或工程重开。
- [锁定相机与裁剪缩放](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/666ccc41e2fbc57bdb90ef904edf2d903e7c0246/docs/validation/rc49-camera-dimension-2026-12-27.zh-CN.md) · 尺寸冲突 2/2 按预期拒收，重试 2/2 成功，导入投影 18/18、准备后投影 36/36。尺寸一致无法证明真实标定正确。
- [原生 PLY 编码](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8193f7f88f30e4fef3d78cd3183aa1c1ea061e9f/docs/validation/rc50-native-ply-2026-12-27.zh-CN.md) · ASCII、小端和大端共 9/9 份点云通过两条读取路径。另一个二维 XY 表按预期提示需要 XYZ，10/10 份输入未改动。
- Windows 验收清单（[中文](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4094972cc2bca4e114068e635dc03cd867cf5ba8/docs/validation/rc48-windows-handoff-2026-12-27.zh-CN.md) · [日本語](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4094972cc2bca4e114068e635dc03cd867cf5ba8/docs/validation/rc48-windows-handoff-2026-12-27.ja.md)）以 RC48 为基线，只列后续授权和记录项目。Windows 构建、运行、打包、安装及回退均待验收。

## 性能范围

[已合入的统计优化](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bfe0f19805a3c45b1a34dc0b6aacf199a280629/docs/validation/rc45-cpu-io-efficiency-2026-12-27.zh-CN.md)在 65,536 个合成有限距离的单方向统计阶段耗时中位数下降 37.1% 和 38.3%。整项耗时不能据此推算。[近邻查询独立候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5c5e79b6147ccb538d7abcdb9d41cf19865d0742/docs/validation/rc48-nearest-distance-2026-12-27.zh-CN.md)减少准备阶段临时内存，完整后端两轮耗时中位数反而增加 1.71% 和 3.12%，仍未合入。

## 历史限制

- [RC34](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787/docs/validation/rc34-2026-12-27.zh-CN.md) 跨配置与复跑 20/23。未优化网格显示 11,216 ms，超出 10,000 ms 门槛。路径含符号链接祖先时保存 0/2，直接路径 3/3。[RC35](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0a6dfe4f079d3e524cf349080f4a22877f95e6e5/docs/validation/rc35-2026-12-27.zh-CN.md) 进程监督 29 项通过、15 项 Windows 专项跳过。
- [RC36](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/314226cbf37c06ee0afa67d9a066700928e71ca5/docs/validation/rc36-2026-12-27.zh-CN.md) 的阈值修订只涉及数值，评价版本分开比较。旧模型全零四元数和漏算尺度需从原件重导，已损失的坐标精度无法恢复。
- [训练配置候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/788131a57a2f6aafbdb98c6cb36b298043333249/docs/validation/rc36-training-repro-2026-12-27.zh-CN.md)与旧指纹和锁定身份不兼容，未合入。保留原校验。[RC32 独立布局](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/02225085ecd4b7e316d44d298f9c551d94d4a01c/docs/validation/rc32-layout-2026-12-27.zh-CN.md)日文手动缩放 150% 的面板检查 0/1，未合入。F11 专项只移植一个文件。
- [RC48 及更早的限制](../rc48-progress/README.zh-CN.md#历史限制)继续保留。其他依赖版本、第三方严格解析、完整桌面流程、Windows、硬件 GPU、真实训练、外部重建和实景精度均未在本次索引工作验证。

本页核对公开提交、源码标识和既有证据，未重跑软件。各项用例可能重叠。清单含 64 个分支快照，其中 RC51 为当前候选，47 个为完整祖先，1 个仅部分移植，15 个未合入。[上一版机器清单](../rc48-progress/index.json)保留原状。
