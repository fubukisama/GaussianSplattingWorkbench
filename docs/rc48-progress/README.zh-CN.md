# Gaussian Splatting Workbench · RC48 进度

2026 年 12 月 27 日 · 04:37 UTC 快照

**当前累计源码为 RC48，未发布、未安装。** 本次相对 RC47 只更新 4 份 README。本页不含安装包。进度分支保留原有应用文件，复查软件请使用固定版本的源码链接。

[查看 RC48 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/bec24667a92107fa0fdb691f66d7b4a5e6656959) · [照片备份指南](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/bec24667a92107fa0fdb691f66d7b4a5e6656959/native/README.md#photo-backups-and-test-splits) · [机器清单](index.json) · [RC44 存档](../rc44-progress/README.zh-CN.md)

[照片与备份](#照片与备份) · [几何评价与回执](#几何评价与回执) · [两组性能结果](#两组性能结果) · [独立验证](#独立验证) · [历史限制](#历史限制)

## 照片与备份

[RC48](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/bec24667a92107fa0fdb691f66d7b4a5e6656959/native/README.md#photo-backups-and-test-splits) · [`bec24667`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bec24667a92107fa0fdb691f66d7b4a5e6656959) 合入 [三语帮助](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/79df9e1bff98dab12d00971d35a49098fe4c1a0a/native/README.md#photo-backups-and-test-splits) · [`79df9e1b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/79df9e1bff98dab12d00971d35a49098fe4c1a0a)。[中文](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/bec24667a92107fa0fdb691f66d7b4a5e6656959/README.zh-CN.md)、[日本語](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/bec24667a92107fa0fdb691f66d7b4a5e6656959/README.ja.md)、[English](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/bec24667a92107fa0fdb691f66d7b4a5e6656959/README.md) 都指向同一节。`native/README.md` 改变了目录树标识，其余原生文件与 RC47 一致。导入、归档和测试集判定逻辑沿用原版。

- **先独立备份原图。** 普通照片若标记为 `archiveMode=hardlink`，原图与归档共享文件内容，原位编辑会影响两者。训练用图另有副本。
- **核对拍摄记录与划分。** 锁定相机的 `independentTest=true` 表示存在测试集，且文件哈希检查未发现跨组重复。仅修改 JPEG 密度标签就能使文件摘要不同，解码像素仍相同。比较时请固定实际解码图像和各组划分。

[同名照片独立复验](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9c029cc3109f31a272717c91d81edcb124459566/docs/validation/rc45-photo-identities-2026-12-27.zh-CN.md) · [`9c029cc3`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9c029cc3109f31a272717c91d81edcb124459566) · [原始记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9c029cc3109f31a272717c91d81edcb124459566/docs/validation/rc45-photo-identities-2026-12-27.json)。17 次导入中 12 次成功，5 次按预期拒绝。核对 25 条记录，普通照片 10/10 采用硬链接，固定相机照片 15/15 采用独立副本。其他文件系统可能不同。该实测分支未合入。

## 几何评价与回执

**[RC45 · 分侧抽样记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/66d2da515e3c5484bbe568a0122d9fec1e17541f/docs/validation/rc45-2026-12-27.zh-CN.md) · [`66d2da51`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/66d2da515e3c5484bbe568a0122d9fec1e17541f)**

合入 [报告专项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9c12b3fc6011e5c65b0e2a72c821ad484eb45b6c/docs/validation/rc43-metric-report-2026-12-27.zh-CN.md) · [`9c12b3fc`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9c12b3fc6011e5c65b0e2a72c821ad484eb45b6c)。新报告在 `sampling.by_role` 记录候选与参考的实际采样方式。种子 0 有效，`seed_used=null` 表示该侧未使用随机抽样。旧报告缺少这块信息时仍按旧格式读取。

RC45 共 18 次 CLI 评价，9/9 组原字段相同。新增字段使完整 JSON 有别。与 RC44 交叉复算各 3/3，组内距离归档字节一致。严格限定键集合的第三方读取器未验证。

**[RC46 · 定尺度 UTF-8 回执](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0701366841e264ef8dc3187b66e3019010cd3320/docs/validation/rc46-2026-12-27.zh-CN.md) · [`07013668`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0701366841e264ef8dc3187b66e3019010cd3320)**

合入 [中日文路径修复](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8a6870c9274d7bf7809189a99e65047e7efe8b9b/docs/validation/rc44-unicode-input-2026-12-27.zh-CN.md) · [`8a6870c9`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8a6870c9274d7bf7809189a99e65047e7efe8b9b) · [回执对照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0701366841e264ef8dc3187b66e3019010cd3320/docs/validation/rc46-receipts-2026-12-27.json)。旧版有 4 次版本已写出但回执不可用，遇到此类错误先查目标目录及报告。

| 同组检查 | RC45 | RC46 |
| --- | ---: | ---: |
| 正常回执，UTF-8 管道 | 18/18 | 18/18 |
| 正常回执，CP932 管道 | 6/18 | 18/18 |
| 拒绝覆盖时错误可读 | 8/12 | 12/12 |
| 已有报告字节保留 | 12/12 | 12/12 |

CP932 只在 Linux 子进程管道中设置。省略分侧字段的合成旧报告，两版各复算 6/6。独立专项每版另测 72 次命令，分开计数。

## 两组性能结果

**已合入 [RC47 · 距离统计](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b045d3a66e4eb283fb352f7de8326366fb265f5c/docs/validation/rc47-2026-12-27.zh-CN.md) · [`b045d3a6`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b045d3a66e4eb283fb352f7de8326366fb265f5c)** · [合入复核](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b045d3a66e4eb283fb352f7de8326366fb265f5c/docs/validation/rc47-statistics-2026-12-27.json)

[统计专项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bfe0f19805a3c45b1a34dc0b6aacf199a280629/docs/validation/rc45-cpu-io-efficiency-2026-12-27.zh-CN.md) · [`8bfe0f19`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8bfe0f19805a3c45b1a34dc0b6aacf199a280629) · [原始计时](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bfe0f19805a3c45b1a34dc0b6aacf199a280629/docs/validation/rc45-cpu-io-efficiency-2026-12-27.json)。在 Linux CPU、NumPy 2.3.5 下，对 65,536 个有限合成距离求默认六个分位数，**单方向统计耗时中位数分别下降 37.1% 和 38.3%**。RC47 复核已有记录，未重新计时。默认双向分位数调用从 12 次降为 2 次，每次评价仍做 5 次哈希校验。16/16 组统计一致，6 份报告及 6 份距离归档分别逐字节相同。

**未合入 [查询准备内存候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5c5e79b6147ccb538d7abcdb9d41cf19865d0742/docs/validation/rc48-nearest-distance-2026-12-27.zh-CN.md) · [`5c5e79b6`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5c5e79b6147ccb538d7abcdb9d41cf19865d0742)** · [原始计时](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5c5e79b6147ccb538d7abcdb9d41cf19865d0742/docs/validation/rc48-nearest-distance-2026-12-27.json)

每侧 2,048 个点、未指定 ROI 时，少复制 98,304 字节坐标。准备区间的追踪分配峰值由 122,408 降至 92 字节，仅覆盖该区间。7/7 组对照中每组 6 份报告和距离归档分别一致。

| 完整后端耗时中位数 | RC48 | 独立候选 | 变化 |
| --- | ---: | ---: | ---: |
| 第一轮 | 16.448 ms | 16.730 ms | +1.71% |
| 第二轮 | 16.593 ms | 17.111 ms | +3.12% |

候选更快的配对数分别为 5/12 和 4/12。这两轮完整后端计时包括文件读写与评价，不含进程启动。两组性能试验测量的阶段不同，无法相加或推算整个软件、真实大模型或 GPU 的速度。

## 独立验证

下列分支只增加验证材料，均未进入 RC48。覆盖比例、文件数、预期拒绝和测试通过数分别记录。

- [抽样与覆盖](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/55fcc7dc99a547e610ce1ba59672317d25ea7037/docs/validation/rc42-metric-sampling-2026-12-27.zh-CN.md) · [`55fcc7dc`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/55fcc7dc99a547e610ce1ba59672317d25ea7037) · [26 条记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/55fcc7dc99a547e610ce1ba59672317d25ea7037/docs/validation/rc42-metric-sampling-2026-12-27.jsonl)。26/26 组评价、2/2 次复算。同一示例缺少四分之一面积，固定种子 2，将每侧样本从 4 个增至 256 个，参考覆盖从 4/4 变为 200/256。读结果时同时核对两侧距离、样本数、种子、阈值和 ROI。
- [数字导出](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/7ec9a43c656c49aad4faf0a826b6aec06e6a56d0/docs/validation/rc45-numeric-export-2026-12-27.zh-CN.md) · [`7ec9a43c`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7ec9a43c656c49aad4faf0a826b6aec06e6a56d0) · [结果](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/7ec9a43c656c49aad4faf0a826b6aec06e6a56d0/docs/validation/rc45-numeric-export-2026-12-27.json)。两份输入、六种区域设置共 12/12 组，读回 36 份文件。显示标签为 8.30945 mm 时，CSV 与 JSON 仍保留 8.30945481968019。未测电子表格二次导入。
- [PLY 编码](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8e1708ac3a7351b87d9b908eec5f5932659a33c1/docs/validation/rc47-ply-encoding-2026-12-27.zh-CN.md) · [`8e1708ac`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8e1708ac3a7351b87d9b908eec5f5932659a33c1) · [结果](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8e1708ac3a7351b87d9b908eec5f5932659a33c1/docs/validation/rc47-ply-encoding-2026-12-27.json)。12/12 个点云与三角网格文件，核对 144 个距离。相同配置下三种编码结果一致，重新编码会改变文件身份。原件复算 1/1，四项按预期拒绝。
- [OBJ 相对索引](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ab66821580c4c4c2921b4311bf4ef446cf19894d/docs/validation/rc48-obj-encoding-2026-12-27.zh-CN.md) · [`ab668215`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ab66821580c4c4c2921b4311bf4ef446cf19894d) · [结果](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ab66821580c4c4c2921b4311bf4ef446cf19894d/docs/validation/rc48-obj-encoding-2026-12-27.json)。9 份生成网格中，8 份有 UV，预览核对 96/96 个面角。缺 UV 的一份按预期停止预览，保留几何和纹理包。未测任意 OBJ 直接导入或视觉效果。因缺少 trimesh，未测 GLB。

## 历史限制

- [RC34](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787/docs/validation/rc34-2026-12-27.zh-CN.md) 的 14 个应用入口跨配置与复跑共 **20/23**。未优化网格完整显示 11,216 ms，超过 10,000 ms。保存到含符号链接祖先目录的路径 **0/2**，直接路径 3/3。后续选测未消除这些失败。
- [RC35](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0a6dfe4f079d3e524cf349080f4a22877f95e6e5/docs/validation/rc35-2026-12-27.zh-CN.md) 进程监督 44 项中 29 通过、0 失败、15 项 Windows 专用测试跳过。[RC36](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/314226cbf37c06ee0afa67d9a066700928e71ca5/docs/validation/rc36-2026-12-27.zh-CN.md) 在 0.03125 m 附近的阈值变化属于浮点数值修订。不同评价版本分开比较。
- [训练配置补丁](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/788131a57a2f6aafbdb98c6cb36b298043333249/docs/validation/rc36-training-repro-2026-12-27.zh-CN.md) 与旧来源指纹和锁定相机设置标识不兼容，未合入。不要自动套用或绕过校验。[RC32 独立布局](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/02225085ecd4b7e316d44d298f9c551d94d4a01c/docs/validation/rc32-layout-2026-12-27.zh-CN.md) 日文手动缩放 150% 时面板检查 0/1，未合入。F11 专项只移植一个文件。
- [RC44 与更早限制](../rc44-progress/README.zh-CN.md#历史限制)继续保留。旧模型的全零四元数或漏算尺度需从原件重新导出。已损失的坐标精度无法由后续写回恢复。

本页复核公开分支、提交、文件与已有实测记录，未重跑软件。各版本的用例可重叠。其他依赖版本、第三方兼容性、完整桌面流程、Windows、硬件 GPU、真实训练、外部重建和实景物理精度均未在本轮验证。

[机器清单](index.json)列出 53 个分支快照，含 RC48、40 个祖先、1 个仅移植部分内容的专项及 11 个未合入分支。旧清单见 [RC44](../rc44-progress/index.json)、[RC39](../rc39-progress/index.json) 和 [RC34](../rc34-progress/index.json)。
