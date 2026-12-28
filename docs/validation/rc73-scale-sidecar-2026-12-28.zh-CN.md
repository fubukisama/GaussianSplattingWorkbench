# RC73 防止定尺度输出占用原模型的质量旁文件位置

[RC72 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b6e82b9039ab3bf256288a4dd7cddf630440cf19) · [定尺度命令](../../native/worker/scale_constraints.py) · [版本创建](../../native/backend/model_scale_version.py) · [坐标包校验](../../native/backend/camera_scale_export.py) · [回归测试](../../native/backend/tests/test_model_scale_version.py) · [复现脚本](rc73-scale-sidecar-2026-12-28.py) · [12 组前后对照](rc73-scale-sidecar-2026-12-28.json)

**为模型指定报告时，请避开其同目录、同名的质量旁文件。** 例如原件为 `外墙.metric-m.ply` 时，可以使用 `外墙.metric-m.scale-report.json`。原模型旁边的 `外墙.metric-m.quality.json` 和 `外墙.metric-m.camera-scale.json` 是软件自动识别的元数据位置。即使目前没有这些文件，写入普通报告也会改变软件对模型的判断。

本问题来自命令行自选输出路径。[桌面定尺度窗口](../../native/src/ScaleConstraintsDialog.cpp)默认会在独立工作目录中生成报告和版本名，未发现它默认使用冲突名称。此次没有改动窗口。

## 复现与修复

用正常导出的普通点云、2DGS、3DGS 米制包各做四项。每次都先通过 `inspect_coordinate_metadata` 校验，确认原件没有质量旁文件。然后用 `native/worker/scale_constraints.py --model` 对原件执行下表中的操作。

| 自选位置 | RC72 | RC73 |
| --- | --- | --- |
| `inspect` 的报告占用质量旁文件名 | 3/3 返回成功并写入错误类型的旁文件 | 3/3 拒绝 |
| `solve` 的报告占用该位置 | 3/3 返回成功并写入错误类型的旁文件 | 3/3 拒绝 |
| `create-version` 的报告占用该位置 | 3/3 返回成功，同时已发布版本 | 3/3 在创建版本前拒绝 |
| `create-version` 的版本目录占用该位置 | 3/3 返回成功，在旁文件位置创建目录 | 3/3 在创建目录前拒绝 |

RC72 的 12 组原文件字节都没有改变，但多出来的报告或目录使后续原包校验全部返回 `quality_mip_sidecar_invalid`。换用正常报告名再创建版本，9 组因旁文件类型不受支持失败，另 3 组因目标版本已经存在失败。

RC73 让报告预检和版本目录预检共用同一条规则，保留原有坐标旁文件保护，补上同一模型的质量旁文件。9 个报告冲突返回 `camera_scale_cannot_overwrite_input`，3 个目录冲突返回 `model_scale_unsafe_destination`，退出码均为 2。12/12 没有新增文件，原件及旧报告哈希未变，原坐标包仍可校验。换用合法路径后，12/12 成功创建版本并重新校验归档原件。独立目录下使用同名报告仍然允许。

## 对照与边界

- 同一模型、同一约束使用两版程序分别正常创建版本。每类模型各 10 个版本文件、1 份输入检查报告和 1 份解算报告，合计 36 对文件逐字节一致，输入身份相同。已存在的 Full Mip 质量和坐标旁文件在两版中均拒绝覆盖，原包仍能通过校验。
- 模型定尺度模块 37/37，数据集专项 4/4，涵盖既有报告、取消、过期解算、保留来源和 Unicode 回执。保留原有解算、检查点、来源校验和历史格式。未增加自动清理或旧结果迁移。
- 旧版已经产生冲突时，请先完整保留原模型包和冲突输出，在独立目录中从可信留存版本恢复并复核。不得仅凭文件名判定质量旁文件可丢弃。新规则保护当前选择的模型，未检查同目录所有其他模型的潜在输出。
- Linux x86_64 CPU、Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3，仅合成资料。未验收 Windows 路径大小写处理、真实 GUI、GPU、训练、实景模型、完整构建或安装。未模拟并发替换、断电和其他磁盘故障。独立源码候选，未发布。

## 复核命令

在 RC73 根目录执行。脚本从当前工作目录载入对应版本的模块，`../rc72` 表示已准备好的基线树。所有样本在新建的临时目录中生成。

```sh
probe="$PWD/docs/validation/rc73-scale-sidecar-2026-12-28.py"
(cd ../rc72 && python3 -B "$probe")
python3 -B "$probe"
python3 -B -m unittest native.backend.tests.test_model_scale_version
python3 -B -m unittest \
  native.worker.test_scale_constraints.ScaleVersionTests.test_conflicting_report_path_and_stale_estimate_fail_before_publication \
  native.worker.test_scale_constraints.ScaleVersionTests.test_create_version_preserves_source_holdouts_and_replays_internal_evidence \
  native.worker.test_scale_constraints.ScaleVersionTests.test_cancel_and_existing_report_leave_source_and_existing_data_unchanged \
  native.worker.test_scale_constraints.ScaleVersionTests.test_unicode_version_receipt_uses_utf8_with_inherited_cp932
```
