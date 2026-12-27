# RC56 几何、相机与 PLY 导出 CPU 回归

2026-12-27 · [RC56 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/33973a649fc09af959c3d87b0f1b551335f23db1) · 源树 `4c6973dc3bf04804d45ff1efeb16d192bb6d72d3`

**58/58 通过，0 失败、0 错误、0 跳过。** 本轮按 `unittest` 测试方法计数，子用例不另累计。四组各运行一次，退出码均为 0。未重复运行比较器和运行记录测试，未将其计入下表。

| 模块 | 本轮范围 | 通过 / 执行 | 失败或错误 | 跳过 | unittest 计时 |
|---|---|---:|---:|---:|---:|
| [几何评价](../../native/backend/tests/test_geometry_evaluation.py) | 完整模块，含网格搜索 | 34/34 | 0 | 0 | 13.344 s |
| [相机数据身份](../../native/backend/tests/test_camera_identity_portability.py) | 完整模块 | 12/12 | 0 | 0 | 0.549 s |
| [相机输入](../../native/backend/tests/test_camera_dataset.py) | 22 项中选 6 项 | 6/6 | 0 | 0 | 0.045 s |
| [相机尺度与 PLY 导出](../../native/backend/tests/test_camera_scale_export.py) | 24 项中选 6 项 | 6/6 | 0 | 0 | 1.396 s |

- 几何评价覆盖双向距离、采样分母、阈值、缺测、坐标与单位、报告复算、归档距离顺序及命令行取消。原始高斯中心仍拒绝作为表面参与测量。
- 相机测试覆盖既有身份与姿态的保留、派生版本、内参、像素约定、COLMAP 文本与二进制对照、投影及重复照片。复用合成图像及点集。
- PLY 选测包含 2DGS 和 3DGS 的尺度、方向、协方差、四元数及命令行导出。旋转用例同时核对透明度、球谐系数、RGB、标签、注释及原文件与伴随元数据字节。

## 复跑

Linux x86_64，Python 3.12.16，NumPy 2.3.5，SciPy 1.17.0，Pillow 13.0.0，plyfile 1.0.3。默认 Python 路径没有 plyfile，本轮通过测试进程的 `PYTHONPATH` 指向已有模块目录，未安装依赖。隔离目录复用 19 份源码与测试文件，执行前后逐一核对 Git blob，全部与 RC56 一致。

以下为实际测试命令，长参数分行显示。在 RC56 源码根目录使用已有依赖和独立的临时目录。若 plyfile 已可导入，可省略 `PYTHONPATH` 设置。选测以外的 34 项相机输入和导出测试未执行，不计为跳过。

```bash
# PLYFILE_DIR 为现有 plyfile 模块所在目录，TEST_TMP 为本次专用的可写绝对路径
export PYTHONPATH="$PLYFILE_DIR"
export TMPDIR="$TEST_TMP" GSW_CAMERA_P1_TEST_ROOT="$TEST_TMP" GSW_TEST_TEMP="$TEST_TMP"
python3 -B -m unittest -v native.backend.tests.test_geometry_evaluation
python3 -B -m unittest -v native.backend.tests.test_camera_identity_portability
python3 -B -m unittest -v \
  native.backend.tests.test_camera_dataset.CameraDatasetTests.test_generic_preserves_full_intrinsics_and_declared_metric_scale \
  native.backend.tests.test_camera_dataset.CameraDatasetTests.test_colmap_text_and_binary_produce_equivalent_locked_cameras_without_sparse_points \
  native.backend.tests.test_camera_dataset.CameraDatasetTests.test_source_pixel_conventions_and_world_to_camera_are_explicit \
  native.backend.tests.test_camera_dataset.CameraDatasetTests.test_identity_detects_image_changes_and_cancellation_does_not_edit_source \
  native.backend.tests.test_camera_dataset.CameraDatasetTests.test_large_origin_unit_roundtrips_preserve_projections_without_fixed_scene_size \
  native.backend.tests.test_camera_dataset.CameraDatasetTests.test_split_overlap_is_rejected_and_duplicate_bytes_are_not_independent_test
python3 -B -m unittest -v \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_source_export_restores_xyz_log_scales_and_covariance_together_for_both_backends \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_metric_export_uses_inverse_training_chain_once_not_unit_scale_twice \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_direction_attributes_and_covariance_rotate_but_unrelated_properties_do_not \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_units_normalization_origins_and_rotations_roundtrip_both_gaussian_representations \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_cli_rotated_splats_round_once_and_keep_encoded_attributes \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_large_finite_quaternions_keep_orientation_in_exported_models_for_both_backends
```

## 结果边界

本次只运行现有 Python 合成测试。未运行完整原生 CTest、GUI、Windows、Excel、GPU、真实训练或现场测量。计时仅记录这次测试耗时，不能据此推断产品性能或物理精度。未修改产品代码、训练来源或检查点，未安装或发布。

[RC34 的应用入口记录](rc34-2026-12-27.zh-CN.md)仍为 20/23。未优化网格超时及祖先路径含符号链接时保存失败两次均未复测。[RC35 的 15 项 Windows 跳过](rc35-2026-12-27.zh-CN.md)仍保留。
