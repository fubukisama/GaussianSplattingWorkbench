# RC62 冻结源码的 CPU 定向回归

[RC62 源码 `682e83863c9ed8a8ce1d01298c4417940a4faa44`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/682e83863c9ed8a8ce1d01298c4417940a4faa44) · Git 树 `02cae5486e002bd246ff34acd2ecff1217a0d982`

六个现有 Python 模块共发现 **135 个测试方法**。补齐隔离目录的缺件后，实际执行的 133 个方法均通过，2 个 Windows 专属方法跳过，无剩余失败或错误。按方法去重，子例与复跑不累加。此报告分支只增加本文。

| 模块 | 发现 | 最终通过 | 失败 | 错误 | 跳过 |
| --- | ---: | ---: | ---: | ---: | ---: |
| [`native.backend.tests.test_camera_identity_portability`](../../native/backend/tests/test_camera_identity_portability.py) | 12 | 12 | 0 | 0 | 0 |
| [`native.backend.tests.test_geometry_evaluation`](../../native/backend/tests/test_geometry_evaluation.py) | 35 | 35 | 0 | 0 | 0 |
| [`native.backend.tests.test_initialization`](../../native/backend/tests/test_initialization.py) | 19 | 19 | 0 | 0 | 0 |
| [`native.backend.tests.test_model_scale_version`](../../native/backend/tests/test_model_scale_version.py) | 27 | 27 | 0 | 0 | 0 |
| [`native.backend.tests.test_recorded_ply_export`](../../native/backend/tests/test_recorded_ply_export.py) | 21 | 21 | 0 | 0 | 0 |
| [`native.worker.test_initialization`](../../native/worker/test_initialization.py) | 21 | 19 | 0 | 0 | 2 |
| 合计 | 135 | 133 | 0 | 0 | 2 |

## 复跑与原始结果

Linux CPU，Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0、plyfile 1.0.3、Pillow 13.0.0。使用已有依赖和微型合成样本。可在上述固定源码根目录运行。

```sh
python3 -B -m unittest -v \
  native.backend.tests.test_camera_identity_portability \
  native.backend.tests.test_geometry_evaluation \
  native.backend.tests.test_initialization \
  native.backend.tests.test_model_scale_version \
  native.backend.tests.test_recorded_ply_export \
  native.worker.test_initialization
```

首轮 35 个文件逐一核对 Git 对象后运行，耗时 35.356 秒，退出 1。132 个方法通过，0 个断言失败，2 个方法跳过，1 个方法的 3DGS、2DGS 两个子例均报 `FileNotFoundError`。隔离目录漏放 [camera_rasterizer_runtime.py](../../native/worker/camera_rasterizer_runtime.py)，[提取器](../../native/worker/gs_geometry.py)需要读取其源码计算指纹。补齐同一提交的原文件后，保留原检查，单独复跑以下方法，耗时 0.349 秒，退出 0。两个子例都通过。复跑前后 36/36 个文件的 Git 对象与 RC62 一致。未改源码、测试、指纹或阈值。

```sh
python3 -B -m unittest -v native.backend.tests.test_recorded_ply_export.RecordedPlyExportTests.test_public_depth_extraction_keeps_first_geometry_semantics_through_metric_unit_and_repeat_exports
```

跳过项为初始化 CLI 的 Windows 实际 8.3 短路径别名和旧版最终路径长度边界。保留测试自带的平台条件。

## 范围与边界

- 实际覆盖相机身份重开、变换重复应用保护、退化面与细长面、定尺度时的 PLY 坐标系来源、网格裁剪、初始化输出冲突重试及多版本重放。深度导出使用既有 CPU 合成深度输入，不验证真实光栅化或物理精度。
- RC62 此前的固定相机导入 19/19、RC61 合成锁定计划重开和 18 项来源比对沿用原记录，本轮未重跑或计入。相机路径的 Qt 验证也未重跑。未加载实际检查点或进行训练。
- RC62 未合入控制点标签重名的独立修复。带冒号的编号可能掩盖超差，需保留原始观测和有效旧版本，按[只读复核说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c4fe6952834b952e4080f68e8512d46c85e98b6/docs/validation/rc61-control-review-2026-12-27.zh-CN.md)另行核对。本轮未查看用户数据。
- 未执行完整原生构建、CTest、Windows、GUI、硬件 GPU 或实景验收。未安装或发布。
