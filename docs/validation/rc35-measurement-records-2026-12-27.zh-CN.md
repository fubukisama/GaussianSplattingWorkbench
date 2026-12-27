# RC35 尺度观测与坐标报告复核 · 2026-12-27

基线 [RC35](rc35-2026-12-27.zh-CN.md) 为 `0a6dfe4f079d3e524cf349080f4a22877f95e6e5`，根树 `f7e330bfa6fa59c948f42a40feab9820ce01e7bb`。下列合成记录没有复现新的产品错误。本分支仅添加非图形测试、[逐例摘要](rc35-measurement-records-2026-12-27.json)和这份说明。求解、存档、工程格式、相机和几何代码均未改动。

## 读表要点与静态核对

- [尺度对话框](../../native/src/ScaleConstraintsDialog.cpp)的 `setConstraintDocument` 先核对数据身份、原始坐标框架和版本。`constraintDocument` 以原顺序取回各类约束，未编辑的结构化来源沿用原值。`saveReport` 保留求解报告原始字节。把报告 JSON 重新格式化可能改变文件摘要。重放需要原约束和对应来源，CSV 是查表副本。
- [主窗口](../../native/src/MainWindow.cpp)冻结当前图层或数据集信息。[观测导出](../../native/src/ScaleObservationCsv.h)按约束 ID 关联求解结果，保留原请求行号。不同来源可以复用同一测量 ID。跨表核对时先看 `input_data_identity`，再看 `request_sha256` 和 `constraint_id`。`report_sha256` 绑定完整报告。相同输入在不同工程中重用时，输入身份不能单独充当工程编号。
- `input_meters_per_unit` 对应输入声明。`solution_meters_per_source_unit` 对应求解倍率。二者不能叠乘。参考值和原始不确定度使用本行 `reference_unit`，带 `_m` 后缀的量已经换算成米。建议把标识符按文本导入电子表格，尤其是 `0003` 这类带前导零的编号。
- [坐标与尺寸报告](../../native/src/SceneCoordinates.cpp)记录活动模型的源坐标。主窗口将共享参考面的高程换回源单位后才调用写入函数。这里只验证了写入函数接收的高程和坐标。视口导航读数和临时拾取历史不属于[尺度观测表](../CAMERA_SCALE_P1.md)。

## 实际运行结果

云端 Debian 13 x86_64，GCC 14.2、Qt 6.8.2、Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0。复用隔离目录和已有 Qt 环境，只编译相关测试及坐标对象。既有 `ScaleConstraintReportTests` 共 5/5 通过，含 3 个业务用例和初始化、清理。纯求解器 26/26，另选 3 个 worker 回归 3/3，均无失败或跳过。三语静态检查列出 2957 条界面消息和 3095 条目录记录。

[Python 核对程序](../../native/tests/measurement/run.py)复用 worker 的四张 20 × 14 合成图像样本。三组数据集各用真实 `native/worker/scale_constraints.py --operation solve` 求解。Qt 保存请求后再调 CLI 复算，3/3 报告与本轮首次报告逐字节一致。两次将上一来源的请求交给下一来源，都返回 `scale_constraints_dataset_identity_mismatch` 和退出码 2，未创建结果。原请求、前一份重读请求及源文件摘要未变。另两组仅使用纯求解器与合成的模型输入描述。

| 样本 | 输入单位和倍率 | 参考记录 | 预期与实测独立检核 |
| --- | --- | --- | --- |
| one | cm，0.01 | 250 cm，检核 1000 mm | `pass` |
| two | mm，0.001 | 2.5 m，检核 1010 mm | `fail`，带符号残差约 −0.01 m |
| three | 未知，倍率空白 | 2500 mm，检核不提供容差 | `unverified` |
| model | cm，0.01 | 三个控制点，参考坐标以 mm 给出 | `not_provided` |
| conflict | 独立单位声明 cm 与 mm 冲突，未知且倍率空白 | 同上 | `not_provided` |

1. 三组数据集把检核行放在拟合行之前。源端点差为 (3, 4, 0)，长度为 5。2.5 m 除以 5 得到每源单位 0.5 m。相机基线由两个视图编号指定，中心相距 4，预测 2 m，未填写的源端点列为空。三种单位下参考标准不确定度均为 0.0025 m。第二组检核预测 1 m，参考 1.01 m，超过 0.001 m 容差。失败状态按预期保留。所有样本的模型精度均为 `not_measured`。
2. 控制点构成 3、4、5 的直角三角形。每组只导出三条原始观测，相关点对未另计行数。日中英标签含逗号、双引号、换行、前导零、嵌套对象及整数 9007199254740993。独立 CSV 解析核对 53 列、顺序、身份、数值、状态和 `row_json`。
3. [Qt 控制台程序](../../native/tests/measurement/RecordProbe.cpp)直接调用 `scale_observations::csv`、`SceneCoordinateTracker`、坐标元数据 JSON 读写及 `writeSceneCoordinateReport`。另用独立的两点坐标样本，首点横坐标 4000000.01 触发自动平移，显示倍率设为 8。源尺寸仍为 (3, 4, 0)，源对角线长 5，参考面高程 10.5。厘米和毫米分别得到 0.05 m 和 0.005 m。无声明的独立样本写 `u`，不写物理尺寸或每单位米数。
4. 分别设置 Qt 默认区域 `en_US`、`zh_CN`、`ja_JP`、`de_DE`。每轮 5 组、20 份观测 CSV、60 条数据行和 20 对坐标 CSV / JSON。同组同格式在四个区域逐字节一致。最终测试连续两轮输出的摘要文件 SHA-256 均为 `47768907b66198c92c1b9d64fec873fbbaa4db65b7e5326b049fa789cd40945d`。这些哈希对应上述环境，其他版本的图像编码器或序列化库可能改变字节。

## 复跑

从仓库根目录使用已有 Python 依赖和 Qt 6 开发环境。下面的独立测试不需要主窗口构建或图形服务器。将测试 JSON 标准输出与本目录的逐例摘要对照。

```bash
out=$(mktemp -d)
export GSW_CAMERA_P1_TEST_ROOT="$out"
g++ -std=c++20 -O0 -g0 -fPIC -DNDEBUG -Inative/src \
    $(pkg-config --cflags Qt6Core Qt6Gui) native/tests/measurement/RecordProbe.cpp \
    native/src/SceneCoordinates.cpp $(pkg-config --libs Qt6Core Qt6Gui) -o "$out/RecordProbe"
python3 -B -m native.tests.measurement.run "$out/RecordProbe" > "$out/result.json"
sha256sum "$out/result.json"
python3 -B -m unittest native.backend.tests.test_scale_constraints \
    native.worker.test_scale_constraints.ScaleVersionTests.test_cancel_and_existing_report_leave_source_and_existing_data_unchanged \
    native.worker.test_scale_constraints.ScaleVersionTests.test_failed_independent_check_can_be_reported_but_cannot_publish_a_version \
    native.worker.test_scale_constraints.ScaleVersionTests.test_second_version_uses_fixed_source_poses_and_keeps_flat_replayable_lineage
```

已有 Qt 测试目标为 `gsw_scale_constraint_report_tests`，本轮使用同一测试源码和 Qt moc 单独编译运行。手动复验脚本未加入默认测试或 CI。

## 边界

跨来源拒绝只验证数据身份不同的合成输入。对话框编辑、项目窗口切换、完整工程保存再打开、实际 PLY 及附属文件检查、电子表格应用导入和界面语言切换仅静态查阅或未测。未在 Windows、GPU、真实训练或测量数据上运行。检核结果只反映列出的参考条件，不能据此推断实景精度。
