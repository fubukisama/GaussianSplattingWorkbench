# RC56 · 2DGS 与 3DGS 的 PLY 导出补测

2026-12-27 · [固定源码 33973a649fc09af959c3d87b0f1b551335f23db1](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/33973a649fc09af959c3d87b0f1b551335f23db1) · Git tree `4c6973dc3bf04804d45ff1efeb16d192bb6d72d3`

**新增实跑 46/46 通过，失败 0、错误 0、跳过 0。** 以 unittest 方法计数，子用例不累加。四次调用退出码均为 0。已从相机尺度模块排除[此前 58 项中的 6 项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/dc25efc966599ab75c93d0bdc4e23d65e489332f/docs/validation/rc56-cpu-regression-2026-12-27.zh-CN.md)，未重跑比较器和记录器的 14 + 3 项。RC37 的旧结果未计入。

| 模块 | 本次执行 / 模块方法 | 通过 | 失败 / 错误 / 跳过 | unittest 耗时 |
|---|---:|---:|---:|---:|
| [相机尺度导出](../../native/backend/tests/test_camera_scale_export.py) | 18 / 24 | 18 | 0 / 0 / 0 | 1.792 s |
| [模型定尺度](../../native/backend/tests/test_model_scale_version.py) | 10 / 26 | 10 | 0 / 0 / 0 | 7.544 s |
| [Full Mip 属性导出](../../native/backend/tests/test_quality_mip_export.py) | 15 / 15 | 15 | 0 / 0 / 0 | 0.408 s |
| [记录坐标的 PLY 导出](../../native/backend/tests/test_recorded_ply_export.py) | 3 / 20 | 3 | 0 / 0 / 0 | 0.299 s |

相机尺度模块两次合计覆盖 24/24。模型定尺度和记录坐标模块只选与高斯属性及模型识别直接相关的方法，其余 33 项未选，未计为跳过。

- 两轴与三轴模型分别检查对数尺度、单位等价及逆变换、wxyz 四元数、协方差、法向量、混合大小写字段、透明度、SH、RGB 和标签。检查原始模型与归档副本，整数四元数旋转应保留方向。
- 相机尺度导出在两种模型上逐阶检查 1–4 阶 SH，每阶以 257 个方向对照[参考函数](../../gaussian-splatting/utils/sh_utils.py)，绝对容差 `2e-7`，相对容差 0。另一个模型定尺度入口遇到不能烘焙的方向 SH 时保留未烘焙声明。
- 场景变换和再次导出检查模型与相机对应关系。普通点的相似字段不能当作完整高斯参数。缺项或歧义模型、缺少必要质量伴随文件、2DGS 声称 Full Mip 等用例按各自契约拒绝。未改变支持范围。

## 复跑与文件身份

Linux x86_64，Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3。环境另有 SciPy 1.17.0。复用已有 plyfile 目录，未安装软件。隔离目录中的 19 个文件共 558,372 字节。执行前、执行后分别计算 Git blob，19/19 均与固定源码一致。下列命令从隔离源码根目录运行，`PLYFILE_DIR` 代表已有模块目录，`tmp` 是新建的空测试目录。相机尺度测试还会在 Linux 工作目录下创建相对的 `D:` 子目录。

<details><summary>实际测试命令（省略日志重定向）</summary>

```bash
export PYTHONPATH="$PLYFILE_DIR"
export TMPDIR="$PWD/tmp" GSW_CAMERA_P1_TEST_ROOT="$PWD/tmp" GSW_RECORDED_PLY_TEST_ROOT="$PWD/tmp" GSW_QUALITY_MIP_EXPORT_TEST_ROOT="$PWD/tmp"
python3 -B -m unittest -v \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_metric_bundle_binds_model_and_exact_transformed_cameras_without_images \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_default_delivery_is_metric_retryable_and_unknown_scale_is_not_success \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_bundle_publication_race_rolls_back_only_own_files \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_nested_legacy_sidecars_are_unwrapped_but_mismatched_history_is_rejected \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_applied_state_and_transform_corruption_are_not_accepted_as_metric_delivery \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_plain_point_cloud_and_indexed_mesh_are_not_labelled_complete_gaussians \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_unknown_scale_cannot_claim_meters_and_source_is_never_overwritten \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_rotation_of_all_supported_sh_bands_preserves_upstream_direction_function \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_cancelled_export_keeps_original_and_does_not_publish \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_dc_only_rotation_changes_orientation_and_covariance_consistently \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_stale_model_sidecar_hash_is_rejected_before_publication \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_public_cli_handles_unicode_paths_and_reports_real_progress \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_public_cli_uses_utf8_for_both_backends_under_legacy_stream_encodings \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_public_cli_error_json_preserves_unicode_under_legacy_stream_encodings \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_public_cli_argument_errors_use_utf8_stderr_under_legacy_stream_encodings \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_training_coordinate_subset_retains_training_chain_and_updates_model_hash \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_preserve_large_source_origin_keeps_v2_gaussian_bundle_readable \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_restored_coordinate_copy_never_applies_inverse_chain_twice

python3 -B -m unittest -v \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_mixed_case_gaussian_summary_keeps_raw_header_and_inspection_identity \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_summary_does_not_infer_gaussian_axes_from_ambiguous_mixed_fields \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_mixed_gaussian_log_axes_keep_names_precision_and_attributes \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_mixed_rotation_uses_original_wxyz_names_or_keeps_directional_sh_unbaked \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_ambiguous_or_incomplete_mixed_gaussians_do_not_publish \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_mixed_scale_unit_equivalence_and_inverse_preserve_prior_version \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_both_gaussian_dimensions_rotate_scale_covariance_and_normals_with_wxyz_quaternions \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_model_rotation_does_not_truncate_integral_quaternions \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_model_scale_uses_full_precision_before_storing_log_scales \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_directional_sh_rotation_is_an_explicit_unbaked_manifest_not_a_model

python3 -B -m unittest -v native.backend.tests.test_quality_mip_export

python3 -B -m unittest -v \
  native.backend.tests.test_recorded_ply_export.RecordedPlyExportTests.test_scene_similarity_is_baked_once_into_both_gaussian_models_and_cameras \
  native.backend.tests.test_recorded_ply_export.RecordedPlyExportTests.test_cli_explicit_representation_and_scene_request_use_the_shared_exporter \
  native.backend.tests.test_recorded_ply_export.RecordedPlyExportTests.test_explicit_point_attributes_are_not_interpreted_as_gaussian_parameters
```

</details>

<details><summary>运行前后相同的 Git blob</summary>

```text
bbca7d192aa3a7edf8c5b2d24dee535eac765785  gaussian-splatting/utils/sh_utils.py
072f14dd588760e77f34e3ba802ae5d9c857f233  native/backend/__init__.py
23a4cabc1f0e9ea65e26b9772ea5e1e4d3505414  native/backend/atomic_file.py
e77dde2e0d80e0d82e5fd19e187b8cc12e09a704  native/backend/camera_admission.py
68f2fe43a198a1cce66b9d4ffb6ef3ce4256594b  native/backend/camera_dataset.py
3d718340ba8890ce09c494c11fec56b22de253dc  native/backend/camera_scale_export.py
55df92b7ca41f6fb970ccbef87a7eb465485e2a0  native/backend/initialization.py
a80d33fcb402cf976a5d860c61c34d0532a84bd7  native/backend/model_scale_version.py
92fdfe8d6afcd66d0d4db2c47d5478812d869703  native/backend/path_budget.py
8392a13c58d9ab2ba1a50dac5922d09fb663345f  native/backend/scale_constraints.py
c07cbccc45b696179b41b760a6dbbb77bd2edb07  native/backend/tests/__init__.py
4980040334d01e56c3a5b8400ced8f73bb905be0  native/backend/tests/test_camera_scale_export.py
79645a7037f7e9bad411123b39d78daeaa05c27c  native/backend/tests/test_model_scale_version.py
8e811e95e6bb6cf8f3932ca51712f0202bd1f986  native/backend/tests/test_quality_mip_export.py
97d9be4347373b6dfed66ef3fef1d65ef7d8e1c2  native/backend/tests/test_recorded_ply_export.py
83b4bd6f05a69db9b7df07c41463f555800fee08  native/backend/trajectory_dataset.py
8235480d4ed70e00ae55a0d1637948e1d81ca260  native/worker/camera_import.py
795ecd2d8cd14b4503eca293d032e2738cded004  native/worker/canonical_training.py
09657d05643d85f3cfab3fd50bf8b9158a80068a  native/worker/scale_constraints.py
```

</details>

仅使用现有合成文件和 CPU 接口。未运行完整原生 CTest、GUI、Windows、GPU、真实训练或真实模型验证。不能据此判断渲染质量、实际精度、安装状态或运行性能。本报告独立保存，RC56 源码、旧结果、训练来源与检查点未改动。
