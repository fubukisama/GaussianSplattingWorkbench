# RC35 已知相机导入与投影复核 · 2026-12-27

基线为 `0a6dfe4f079d3e524cf349080f4a22877f95e6e5`。本次只修复选择文件时的相机格式识别。相机模型、投影公式、图像缩放、训练及续训策略保持原样。

## 原版复现

[主窗口](../../native/src/MainWindow.cpp) 的 `importCameraDataset` 默认使用 `adapter=auto` 和 `posePolicy=locked`。通过 [导入 CLI](../../native/worker/gsw_worker.py) 的 `--task import` 调用同一个 [固定相机导入服务](../../native/worker/camera_import.py)，用临时目录里的合成图片和清单验证。

- 选中 `transforms_calibrated.json`，其中声明 `gsw.camera_dataset/1` 并给出一个视图。旁边还有有效的 Blender 训练、验证、测试三个文件。原版自动识别返回 0，却导入了相邻的三个视图并归档了四份清单。首个相机的焦距约为 (16.437, 16.437) 像素，主点为 (6.5, 4.5)，光心在原点。显式选择 `generic_json` 时才得到所选文件的参数。
- 将所选宽度从 12 改成 15，图像仍为 12 × 8。原版仍返回 0。换成无关的 `transforms_backup.json` 也会导入相邻分组。最初三个新增回归方法在 RC35 上共报告五个失败，包含子用例。
- 修复后，导入服务先识别选定 JSON 声明的 GSW 相机或轨迹格式。按文件选择 Blender 分组时只接受读取器实际读取的 `transforms_train.json`、`transforms_val.json`、`transforms_test.json`。对原有目录入口不作改动。有效 GSW 样本只归档所选清单，重新打开仅有一个视图。尺寸冲突返回 1，已有临时数据集的标记文件保留。误选备份文件时，自动识别和显式 Blender 均返回 1，未发布新数据集。

## 手算对照

从导入后的托管目录调用 `load_camera_dataset`，再用 `prepare_training_dataset` 和 `load_prepared_training_dataset` 写入、重读 CPU 相机参数。每次以世界点各轴上下 0.1 为界，使用 8 个合成初始化点和种子 7。未启动训练。原图、源文件和重开前后的托管文件均作 SHA-256 比对。

1. GSW JSON 使用 12 × 8 图像。`opencv_integer` 下焦距 (8, 12)，主点 (2.5, 1.5)，转为 `pixel_border` 后主点 (3, 2)。外参为 `(x,y,z) → (4−y,x−2,z−6)`，光心 (2, 4, 6)。世界点 (3, 3, 10) 对应相机点 (1, 1, 4)。
2. COLMAP 文本和小端二进制各导入同一对横竖相机，分别选中 `cameras.txt` 和 `images.bin`。世界到相机的四元数按 wxyz 取 (0.5, 0.5, 0.5, 0.5)，平移 (−6, −2, −4)。世界点 (3, 8, 7) 也得到 (1, 1, 4)。横图内参同上，9 × 13 竖图的焦距为 (12, 8)，主点为 (2, 3)。二者按像素边界坐标投影均为 (5, 5)，深度为 4。
3. 目标宽设为 7。分别用实际宽高比例缩放 K 的前两行，最后转回整数像素中心。12 × 8 → 7 × 5 的期望坐标为 (29/12, 21/8)，9 × 13 → 7 × 10 的期望坐标为 (61/18, 87/26)。从重读位姿和 `pinhole_projection` 矩阵独立算出像素坐标，三个 CLI 样本共 5/5 个视图符合预期，最大绝对差为 4.44 × 10⁻¹⁶ 像素。COLMAP 两种格式的位姿和内参一致。这只度量合成输入的浮点误差。

## 测试结果与边界

| Python 3.12 CPU 测试 | 通过 | 依赖错误 |
| --- | ---: | ---: |
| [导入 CLI](../../native/worker/test_camera_import.py) | 12/12 | 0 |
| [投影](../../native/worker/test_canonical_training.py) | 5/5 | 0 |
| 同文件的相机准备与重读 | 9/9 | 0 |
| [相机身份可移植性](../../native/backend/tests/test_camera_identity_portability.py) | 10/12 | 2 |

合计 36/38 通过。两项 PLY 初始化测试在 RC35 及本次修复后均因缺少 `plyfile` 报 `ModuleNotFoundError`，分别是 `test_large_origin_derived_initializer_rejects_scale_rotation_and_translation_edits` 和 `test_two_version_canonical_initializer_retains_checked_composition_roundoff`。未安装依赖，也未跳过断言。三语目录校验覆盖 2,957 条界面消息和 3,095 条目录记录。

在仓库已有依赖的测试环境中，可执行以下命令。测试使用临时合成图片，导入 CLI 测试通过子进程运行真实 worker。

```sh
python3 -B -m unittest -v native.worker.test_camera_import native.worker.test_canonical_training.CanonicalProjectionTests native.worker.test_canonical_training.CanonicalPreparationTests
python3 -B -m unittest -v native.backend.tests.test_camera_identity_portability
python3 -B scripts/native_i18n.py
```

[续训身份](../../native/worker/training_checkpoint.py) 计入共用相机解析器的源码哈希。本次只在选择文件的导入入口分派格式。共用解析器与 RC35 逐字节相同，固定合成输入的 `training_identity` 也保持一致。直接调用底层 `load_camera_dataset(..., adapter="auto")` 处理带有 `transforms_` 前缀的非标准文件名，仍有旧的名称歧义。现有已导入的数据不会自动重算。

未运行完整桌面、Windows、图形渲染、相机求解、实际训练或检查点恢复。未使用真实相机数据，也未衡量实景标定精度。
