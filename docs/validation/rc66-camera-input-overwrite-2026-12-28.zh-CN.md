# RC66 · 固定相机导入保护被引用的原件

2026-12-28 · [RC65 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5fdb13ad5b4eb7cab1b0c930e73424c40d82efa2) · Linux CPU 合成验证

**遇到 `camera_invalid_output_path` 并看到目标内的来源路径时，请换用未占用的新场景名重试。** 保留原清单、照片、标定、初始化文件及旧任务。若旧版已经覆盖，请先对照备份和摘要核实原件。不要只凭导入回执中的 `sourceUnchanged` 判断旧路径仍然有效。本次修复无法自动恢复已丢失的文件。

## 复现

[桌面导入计划](../../native/src/DatasetImportPlan.cpp)把已选相机来源交给 [worker](../../native/worker/gsw_worker.py)。例如，清单放在 `datasets` 下，引用 `capture/右 画像/同名.png` 和 `capture_other/左 照片/同名.png`。勾选覆盖并将场景命名为 `capture` 时，清单本身在目标外，第一张图却在将被替换的目录里。

RC65 将照片按相对路径复制到暂存区，发布后副本位于 `capture/capture/右 画像/同名.png`。原清单里引用的旧路径已经消失。两组照片对照均返回成功，并在已经失效的来源路径旁写下 `sourceUnchanged=true`。

[导入服务](../../native/worker/camera_import.py)现在对各适配器实际复制的来源统一检查原路径及解析后的路径。与目标目录冲突时，沿用[已有路径错误提示](../../native/src/CameraDatasetInfo.cpp)，附上具体相对路径，停止发布。已读取但会回退至随机初始化的空 SfM 点表也受保护。移动后的托管副本仅保留空点表来源记录时，仍可按原规则重导入。未改变相对目录结构、归档选择顺序、摘要校验、训练参数或批次规则。

## 验证结果

使用 `gsw_worker.py --task import --config …`，仅在临时工程中创建合成数据。相机清单采用 `generic_json` 和锁定位姿。分别把两张同名不同内容的照片之一、初始化点表、空 SfM 点表或标定文件置于目标内。每次只有一种冲突。

| 场景 | RC65 | 本候选 |
| --- | --- | --- |
| 5 组冲突 | 5/5 错误返回成功，原件从原路径消失 | 5/5 返回 1，标出相对路径，保留旧目录内容和输入字节，无成功回执 |
| 同一清单，改用新场景名 | 未计 | 5/5 成功，按原数据身份重开 |
| 仅目录名前缀相似的合法覆盖 | 通过 | 通过，同名照片仍各自对应原路径与字节 |

另在本候选上检查 COLMAP 文本、Blender、米制相机 JSON、Metashape 本地 XML 和轨迹清单。前四组引用目标内照片，轨迹清单引用目标内位姿表。5/5 拒绝覆盖，5/5 换名重试成功。XML 照片保护原已存在。包含空点表记录的 COLMAP 托管副本缺少原表时，另一次正常重导入通过。

### 锁定准备

在另外 4 组非空冲突中，每组用原目标连续执行 3 次，12/12 拒绝且旧目录文件摘要不变。4 组换名重试和 1 组合法覆盖均通过[锁定准入](../../native/backend/camera_admission.py)、[准备及重开](../../native/worker/canonical_training.py)。依次实测 3DGS 和 2DGS 的初始化检查，共 10/10 就绪。5 次[批次展开](../../native/backend/training_batch_plan.py)各产生两条锁定配置，种子 0 保持不变。故意传入不同的数据身份时，锁定准入和批次展开各拒绝 5/5。

同一合法覆盖对照中，RC65 和本候选的 18 项批次来源指纹、两条运行标识及下列值均一致。使用 3 个合成初始化点、2 张 12×8 图片、分辨率 1、计划迭代数 1000。仅计算计划和[训练身份](../../native/worker/training_checkpoint.py)。训练身份对照使用准备好的相机契约、数据集目录和空的优化器与管线参数对象，未加载任何检查点。

| 项目 | SHA-256 |
| --- | --- |
| 规范清单文件 | `07133706bfeceaf5904452b639c593696456911ec0556d645074e2a280220cbb` |
| 数据身份 | `b0301aa76836f569bf85e9ea2fca89798792046b29db1ee4f252461d72fc473e` |
| 训练身份对照 | `e238fb1efa004317e2fa96fcde0e6467141a892d6d8e29859efdd1fd2b2f24b2` |
| 批次计划 | `e953d3b08e5e88aaf86e2d4cfa0b7066242aae95675e986ea703a7d915534401` |

## 复跑与边界

[相机导入回归](../../native/worker/test_camera_import.py) 20/20 通过，包含新增的 1 个方法及其中 6 组子用例。[XML 与 COLMAP 相关回归](../../native/worker/test_metashape_xml.py)选取 5 项，5/5 通过。上面的 CLI 与身份对照不累加到这 25 项中。

```sh
python3 -B -m unittest -v native.worker.test_camera_import \
  native.worker.test_metashape_xml.MetashapeExportTests.test_cli_move_reopen_locked_and_both_cpu_contracts \
  native.worker.test_metashape_xml.MetashapeExportTests.test_explicit_colmap_split_and_legacy_identity \
  native.worker.test_metashape_xml.MetashapeExportTests.test_reimport_offline_exchange_uses_only_verified_archives \
  native.worker.test_metashape_xml.MetashapeExportTests.test_refusal_and_cancellation_are_transactional \
  native.worker.test_metashape_xml.MetashapeExportTests.test_archive_is_bound_to_parsed_bytes
```

Python 3.12.16、Pillow 13.0.0、NumPy 2.3.5。仅测试普通 Linux 目录和文件。未实测 Windows 路径别名及大小写行为、并发外部改名、磁盘故障、GUI、GPU、真实相机、训练、检查点恢复或完整构建。未安装或发布。
