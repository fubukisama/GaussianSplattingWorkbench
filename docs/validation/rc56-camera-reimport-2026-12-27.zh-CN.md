# 托管相机数据集移动后再次导入

2026-12-27 · [RC56 固定基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/33973a649fc09af959c3d87b0f1b551335f23db1)

首次导入把源标定文件保存在 `source/camera_input/`，规范清单保留原相对路径和 SHA-256。移动托管副本后，直接读取清单可成功，但将它作为新工程的输入再次执行导入时，部分来源只查找根目录下的原路径，导致找不到文件。

[导入服务](../../native/worker/camera_import.py)将三类已支持的来源加入原有的归档查找范围。只有选择托管目录或其中的 `camera_dataset.json`，且原相对位置缺文件时，才尝试对应归档。若原位置有文件，必须直接校验它，不能改用归档掩盖差异。仍按逐文件 SHA-256 核对并重新验证数据身份。未修改规范清单、来源指纹、训练配置或检查点校验。无需用户把标定文件复制回根目录。

## 实际回归

Linux x86-64，Python 3.12.16，Pillow 13.0.0，NumPy 2.3.5。先用 [worker](../../native/worker/gsw_worker.py) 的 `--task import --config …` 新建托管副本，再将源目录移开、托管副本改为含日文和空格的目录名。分别自动选择规范清单、显式使用 `generic_json` 选择托管目录。仅使用本次生成的微型照片和相机参数。

| 来源 | 首次导入 | RC56 两种重导入 | 修复后重导入 | 修复后摘要冲突拒收 |
|---|---:|---:|---:|---:|
| Blender 训练、验证、测试分组 | 1/1 | 0/2 | 2/2 | 2/2 |
| 米制相机 JSON，中文文件名含空格 | 1/1 | 0/2 | 2/2 | 2/2 |
| 轨迹 JSON 与单行 TUM 位姿表 | 1/1 | 0/2 | 2/2 | 2/2 |

基线的 6 次有效重导入均因找不到原相对文件返回 1。另有 3 次更改归档的对照也返回 1，但在读取归档前已经失败，故错误原因断言未通过。保留原位置冲突文件的 3 次对照按预期拒收。

修复后，6 次成功结果全部用原 `data_identity` 调用 [锁定数据检查](../../native/backend/camera_admission.py)，逐项比较完整规范数据、图像和标定字节，确认新副本与输入文件独立。6 次冲突分别在原相对位置或归档文件末尾增加换行，均返回 1，报告源字节发生变化，旧目标标记保留。原始输入和托管副本复核一致。

[新增 3 个方法](../../native/worker/test_camera_import.py)和[既有 COLMAP 与 XML 归档对照](../../native/worker/test_metashape_xml.py)共 4/4 通过，0 跳过。表中为方法内的导入调用，不能与方法数相加。未运行其他整套测试、桌面 GUI、Windows、GPU、实际重建、训练或检查点恢复。未验证所有适配器、真实相机标定和丢失归档的恢复能力。未安装或发布。

```sh
python3 -B -m unittest -v \
  native.worker.test_camera_import.CameraImportTests.test_reimport_managed_blender_splits_without_original_calibration_directory \
  native.worker.test_camera_import.CameraImportTests.test_reimport_managed_camera_export_without_original_calibration_directory \
  native.worker.test_camera_import.CameraImportTests.test_reimport_managed_trajectory_and_pose_table_without_original_directory \
  native.worker.test_metashape_xml.MetashapeExportTests.test_reimport_offline_exchange_uses_only_verified_archives
```
