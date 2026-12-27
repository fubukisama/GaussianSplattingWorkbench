# RC45 多次拍摄中的同名照片与相机对应

2026-12-27 · [RC45 源码 `66d2da515e3c5484bbe568a0122d9fec1e17541f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/66d2da515e3c5484bbe568a0122d9fec1e17541f) · [复跑脚本](rc45-photo-identities-2026-12-27.py) · [分组结果和摘要](rc45-photo-identities-2026-12-27.json)

**整理目录时保留完整相对路径。** 两次拍摄都有 `IMG_0001.JPG` 时，普通导入请按清单的 `sourcePath`、`archivePath` 和 `trainingPath` 对照照片。固定相机请核对 `image_path`、`view_id`、对应照片 SHA-256 和整套 `dataIdentity`。只凭文件名或单个视图编号无法确认内容没变。

本次 17 次实际导入命令中，12 次按预期成功，5 次按预期拒绝。核对 25 条照片与姿态的对应关系，未看到错配、自动合并或静默覆盖。仅增加复验材料，保留 RC45 的导入、来源校验、训练指纹、锁定检查点和旧文件。

## 可复查的结果

| 合成情形 | 实测行为 |
| --- | --- |
| 普通导入 5 组，每组 2 张 | 两个会话目录、按相反顺序单选两张、两个目录都叫 DCIM、相同字节、只变 JPEG 密度标签。每组均保留 2 个来源、2 个归档和 2 个训练文件。单选时两条 `relativePath` 均为 `IMG_0001.JPG`。 |
| 固定相机 7 组，共 15 张 | 两个相对路径的相机中心 X 分别为 −2.5 和 1.75，焦距分别为 13 和 19 像素。在有第三张照片的组中另用 X = 3.25、焦距 23 像素。逐条核对来源、归档标定文件、独立图像副本、视图、划分、内参和姿态。 |
| 改变所在根目录 | 在另一根目录重建相同的相对结构和字节，数据身份相同，前缀均为 `17f63d13e0`。同步更新子路径和标定清单后，照片字节相同，默认视图编号和数据身份均变化，前缀为 `a4e922f41c`。 |
| 同路径换成另一组内容 | 新样本中将两张照片的内容对调。默认视图编号相同，数据身份变为 `6a664c85e5…`。与改路径、跨组复制、只改密度标签三组一样，使用原版身份复核时均返回 `camera_data_identity_mismatch`，共 4/4。首次导入按声明路径配对，无法判断拍摄者本来打算如何分配姿态。 |
| 来源不明确或已有目标 | 只写基本名且根目录无此图、移动子目录后仍写旧路径，均报 `camera_missing_image`。省略扩展名且同目录有多个可选后缀报 `camera_ambiguous_image_path`。同一相对路径绑定两次报 `camera_duplicate_view`。向已存在的固定相机数据集导入普通照片且未允许覆盖时报 `Dataset already exists`。5 次均未发布新目标或改变原目标文件内容，原数据集仍通过原身份检查。 |

## 两处容易混淆的边界

- **跨划分重复按文件字节检查。** 训练和测试各有一份相同 JPEG 时，两个视图都保留，原始警告列出两个视图编号和共同哈希，清单、摘要及 worker 事件均有 `camera_cross_split_duplicate_content`，`independentTest=false`。两份重复图都留在训练组且测试组为第三张独立文件时，不触发此警告。另一对图片仅 JFIF 密度从 72 改为 96 DPI，逐字节确认其余部分相同，RGB 解码结果相同，文件摘要不同。该组没有重复警告，`independentTest=true`。这个字段无法证明物理采集独立，划分留出集还需核对拍摄记录。桌面摘要源码按通用“数据警告”显示代码，本次只核验到 worker 事件和落盘内容。
- **归档方式影响备份。** 本次普通照片 10/10 以硬链接归档，文件清单均没有逐图 `sha256`。训练文件是独立副本。硬链接与来源共享文件内容，原位编辑可同时改变归档，建议另存独立原图备份。回查时计算的快照哈希只能说明读取当时的内容。固定相机照片 15/15 以独立副本归档并逐图核验 SHA-256。未改动任何输入来制造冲突，所有测试均比较了导入前后的来源文件哈希。

## 实际入口与复跑

[普通照片计划](../../native/src/DatasetImportPlan.cpp)的目录标签和单选规则按源码构造，两个同名目录对应 `DCIM` 与 `DCIM_2`。未执行 Qt 文件选择或扫描。命令实际调用 [gsw_worker.py](../../native/worker/gsw_worker.py) 的 `--task import`。普通路径调用 [归档和输入恢复](../../native/backend/compute.py)，用实际生成的托管名构造两行合法的 COLMAP 文本相机记录，反转行顺序。固定路径使用 [Blender 清单适配器](../../native/backend/camera_dataset.py)、[固定导入](../../native/worker/camera_import.py) 和 [锁定身份检查](../../native/backend/camera_admission.py)。两条路径均通过 [review_training_originals](../../native/backend/reconstruction_review.py) 回查照片，核对归档、注册图路径、相机和快照摘要。

Linux CPU，Python 3.12.16、Pillow 13.0.0、NumPy 2.3.5、plyfile 1.0.3，16 × 12 合成 JPEG。使用已有依赖，在仓库根目录执行以下命令。第二条命令是相关既有回归，8/8 通过。不同文件系统可能采用复制，JPEG 编码库版本也可能影响文件摘要。脚本以映射和相等关系断言，不固定随机托管后缀。

```sh
python3 -B docs/validation/rc45-photo-identities-2026-12-27.py
python3 -B -m unittest \
  native.worker.test_camera_import.CameraImportTests.test_locked_import_copies_nested_holdouts_independently_and_preserves_source_bytes \
  native.worker.test_camera_import.CameraImportTests.test_managed_names_are_compared_per_directory_without_renaming \
  native.worker.test_camera_import.CameraImportTests.test_orientation_advisory_preserves_duplicate_holdout_diagnostic \
  native.worker.test_camera_import.CameraImportTests.test_managed_copy_can_move_roots_without_changing_camera_identity \
  native.worker.test_camera_import.CameraImportTests.test_failed_locked_input_does_not_publish_or_replace_existing_dataset \
  native.worker.test_camera_import.CameraImportTests.test_invalid_selected_calibration_cannot_replace_dataset_with_neighboring_views \
  native.worker.test_reconstruction_review.ReconstructionReviewTests.test_nested_same_basename_does_not_match_and_case_alias_is_conflict \
  native.worker.test_reconstruction_review.ReconstructionReviewTests.test_task_photos_require_exact_import_archive_instead_of_a_same_name_training_copy
```

此前的[标定文件选择](rc35-camera-consistency-2026-12-27.zh-CN.md)、[方向](rc40-photo-orientation-2026-12-27.zh-CN.md)和[位深](rc42-image-channel-2026-12-27.zh-CN.md)专项仍独立。沿用 [RC45 的历史限制](rc45-2026-12-27.zh-CN.md)。本次未执行真实照片采集、SfM 求解、训练、检查点续训、窗口、Windows、GPU、安装或发布验证。
