# RC102 · 小有效区的逐指标诊断与累计复核

[本轮方法清单、原件核对与结果摘要](rc102-cumulative-2026-12-28.json) · [固定视图三步操作](rc99-cumulative-2026-12-28.zh-CN.md) · [可选命令和读数](rc100-masked-metric-availability-2026-12-28.zh-CN.md)

在 [RC99](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/fb49803ccaa398c8973b14f4b6255e36bac439d2) 基础上原样纳入 [RC100](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/b52ab3fd739112f59a4569dc0571b2604aa92ade) 的独立诊断和三语变更记录，另保留 [RC98](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/344b0affa280a8dbf704e0113ff0a9d3ab6a64ef) 的七份界面证据。既有预检、固定视图、默认测量、训练和原生代码均未改动。

## 本轮 Linux CPU 合成复核

在隔离目录按 Git 对象核对 196 个输入文件，执行前后相同。Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0。以下四组共 **59/59**，失败、错误、跳过均为 0。其他复核单列。

```sh
python -B -m unittest -v scripts.test_check_masked_metric_availability
python -B -m unittest -v native.worker.test_image_quality_measurement
python -B -m unittest -v scripts.test_check_colmap_validity_masks
python -B -m unittest -v scripts.test_check_masked_image_evidence
```

- 逐指标 8/8，默认图像测量 28/28，掩膜预检 10/10，固定视图 13/13。
- 同一组合成输入下，RC95 预检、RC97 计划及测量与 RC99 实跑输出逐字节相同，分别为 1970、1939、5464 字节。普通无掩膜命令退出 0，标准输出和新写出的 2114 字节报告与原合成样本记录一致。四个可完整测量的方法与视图组合均沿用原读数，17 个输入目录文件未变。
- 两个方法固定两张测试图。分别复算单点、窄条和全有效三种掩膜，三份输出均与 RC100 记录逐字节相同，退出 3、`hold`。下表的通道和误差取方法 A 的第 3 号视图，共同可测数按两张图计。

| 有效区 | RGB 通道 | MSE | SSIM | 共同可测 MSE、PSNR | 共同可测 SSIM |
|---|---:|---:|---:|---:|---:|
| 单点 | 3 | 1/3 | 未知 | 2/2 | 1/2 |
| 一列 | 36 | 1/36 | 未知 | 2/2 | 1/2 |
| 全有效 | 576 | 1/576 | 0.999786716 | 2/2 | 2/2 |

没有完整 11×11 有效窗时 SSIM 留空。有效黑像素照常计入，缺图不缩减计划。零有效掩膜拒绝。此诊断不提供训练掩膜、独立性认证或排名。

## 锁定计划与原件

- 重开旧 COLMAP 文本、二进制计划各一份，两个托管副本的预检结果与留存记录相同。另对 18 份旧合成工程先在原位置核对，再分别复制到新目录重开，用 `training_batch_connection.py --operation inspect` 实查迁移副本。18/18 均为 ready，原件与副本逐组 27 个文件相同，四项运行均待执行，尝试数为 0。
- 每份计划按原规则核对 18 个来源指纹。来源改变 1 组仍报 `batch_source_fingerprint_changed`，数据集冲突或照片变化 2 组仍报 `batch_dataset_invalid`。没有改写或重绑旧计划。

## 沿用的 Linux 原生证据

原生子树 `9ed17db1a4f10236122407cbef4b2d24047bb999` 与 [RC96 实际链接的 RC94](rc96-rc94-build-and-cli-2026-12-28.zh-CN.md) 相同。此次核对 1047 个原生输入及保留的主程序 SHA-256 `4d5c99de81698455f9a263b1f224f1e8153e63a982d07451216556e6ab194284`。未重编、重链或重跑 CTest。历史 CTest 注册 190，选测 20/20 通过，170 未选。QtTest 另有 7 行跳过。

[RC98 原记录、控件测试与截图](rc98-rc94-ui-smoke-2026-12-28.zh-CN.md)中，离屏三语启动 3/3，独立对话框 6/6。**主程序多模型导出 0/1**，模型就绪检查失败，退出 2，未触发导出。OpenGL 上下文未创建，Xvfb 未就绪。独立对话框只验证进程内复制。此次未重试界面。主窗口 Ctrl+E、系统剪贴板、三维视口、Windows、硬件 GPU、安装及真实训练均待验。
