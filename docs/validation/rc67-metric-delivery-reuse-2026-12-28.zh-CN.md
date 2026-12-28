# RC67 · 避免把手动导出误认成完整米制模型

2026-12-28 · [RC66 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/47d459423c4cc487207e734f0d7d258eb98b608b) · Linux CPU 合成验证

## 如何处理同名结果

若已有手动导出占用了默认交付文件名，重试会报告 `camera_scale_export_existing_delivery_mismatch`。训练完成状态保留，原模型和已有导出文件保持不变。先核对并备份整组文件，包括 PLY、坐标记录、相机记录和可能存在的质量记录。确认没有任务正在使用后，将手动结果整组另存到独立位置，保留组内文件名和引用。原目标空出后，再执行交付。不要只改一个文件的名字、编辑摘要或删除原始训练结果。

旧回执不会自动重判。若怀疑旧版曾误用同名模型，请核对 `model-delivery.json` 指向的 PLY 及其 `.camera-scale.json`。查看 `deleted_vertices`、`scene_transform`、`representation` 和 `gaussian_dimensions`，并与原始结果复核。只有 `ready` 与米制单位不足以确认模型完整。重试时 worker 按原有规则更新状态回执，需保留旧回执时请事先备份。

## 复现与修复

[桌面模型导出](../../native/src/ModelExport.cpp)调用[坐标导出命令](../../native/backend/camera_scale_export.py)，支持[按源索引裁剪和应用场景变换](../GAUSSIAN_PLY_BAKING.md)。用相同的合成输入先导出到默认结果路径，再调用 [worker 的 publish_training_delivery](../../native/worker/gsw_worker.py)。整个测试没有训练步骤。

RC66 核对输入和元数据摘要、坐标系及单位，已有的文件组也通过了各自的完整性检查。但一次合法的裁剪或场景编辑仍可同时满足这些条件。旧回执会写入 `export_status=ready` 和 `already_available=true`。

本次只改自动交付复用条件。保留原有校验，另要求本次导出明确记录删除数为整数 0、没有显式场景变换，且模型表示与高斯维度配对为 3DGS 三维或 2DGS 二维。声明了恒等场景变换的手动导出也按显式编辑处理。历史记录缺少必要字段时不推定完整。手动导出功能、训练与批次来源规则、检查点及已存数据不变。

## 实测

每个输入有两个高斯。使用 `python3 -B -m native.backend.camera_scale_export` 的 `--coordinates metric --unit m`，分别指定裁剪、场景变换或普通点云表示。正常对照包括首次自动生成、已有未编辑的米制高斯导出、已有未编辑的 `canonical` 米制高斯导出。每组核对实际 worker 回执及原件摘要。

| 交付名下已有的内容 | RC66 | 本候选 |
| --- | --- | --- |
| 3DGS、2DGS、Full Mip 裁掉第二个高斯 | 3/3 误用单点结果 | 3/3 拒绝 |
| 同三组整体平移 1 m | 3/3 误用平移结果 | 3/3 拒绝 |
| 3DGS、2DGS 用 CLI 显式按普通点云导出 | 2/2 误用 | 2/2 拒绝 |
| 三类正常对照，分别用于三组输入 | 9/9 成功 | 9/9 成功，30 个对应文件的 SHA-256 全部与基线相同 |

普通 3DGS、2DGS 首点的 X 应为 0.05 m，平移后为 1.05 m。按普通点云导出时，位置仍为 0.05 m，但 `scale_0` 保留 −2，完整高斯导出约为 −4.995732。Full Mip 首点由 0.5 m 变为 1.5 m。以上均为合成坐标。

8 组冲突均返回 `training_status=done`、`export_status=failed`、`already_available=false`，已有文件与输入摘要保持不变。测试中将各自手动文件组移至独立目录，8/8 再次交付成功，均恢复两个高斯和预期位置、对数尺度，再次重试均可复用。

## 复跑

```sh
python3 -B -m unittest -v native.backend.tests.test_camera_scale_export native.backend.tests.test_quality_mip_export
```

[坐标导出测试](../../native/backend/tests/test_camera_scale_export.py) 25/25，[Full Mip 导出测试](../../native/backend/tests/test_quality_mip_export.py) 16/16。两项新增测试已包含在内，在 RC66 上共出现 7 处错误成功断言。上表为单独执行的 CLI 和 worker 对照。

Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。未验证原生窗口读取历史回执、Windows、GPU、实际训练、实景精度或完整构建。未测试并发改写或磁盘故障。未安装或发布。
