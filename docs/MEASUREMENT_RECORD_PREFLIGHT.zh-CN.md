# 定尺度报告与观测表的离线核对

整理研究记录时，先把「保存定尺度报告…」的 JSON 与「导出尺度观测表 CSV…」的原件放在一起。请在用于统计分析的副本中整理数据，另存原报告、约束、输入来源和观测表。若要复算，按[定尺度与对齐流程](CAMERA_SCALE_P1.md)使用原来源与约束。

## 先用随附样例试一次

在仓库根目录运行。核对器只依赖 Python 3 标准库，读取指定的两个文件，将一条 JSON 结论输出到标准输出。

```sh
python3 -B scripts/measurement_record_preflight.py docs/examples/camera-scale-p1/record-preflight/solution.json docs/examples/camera-scale-p1/record-preflight/observations.csv
```

[样例报告](examples/camera-scale-p1/record-preflight/solution.json)由 RC25 求解器对合成约束生成。[样例表](examples/camera-scale-p1/record-preflight/observations.csv)按现有 53 列定义独立填写，含两条请求，检核行在前。预期结果如下。

| 读到的字段 | 研究记录应怎样解释 |
| --- | --- |
| `pair_status=match`、`rows=2` | 表内摘要和可比字段与这份报告对应。相同内容可多次导出，不能推断操作时间或次数。 |
| `csv_input_unit=cm`、`csv_input_meters_per_unit=0.01` | 表中记录的原输入声明。来源文件未参加本次核对。 |
| `solution_meters_per_source_unit=0.02` | 距离 D1 的源长度 100 对应参考长度 200 cm。拟合倍率已将源单位换到米，请勿再乘 0.01。 |
| `independent_checks_status=unverified`、`unavailable_residuals=1` | 仅估计尺度时，单个保留控制点 C1 无法形成检核点对。其残差、数值余量和未提供的不确定度均留空。D1 的残差确为 0。 |
| `model_geometry_accuracy=not_measured` | 约束符合程度不能证明模型或实物的几何精度。 |

## 核对自己的导出件

```sh
python3 -B scripts/measurement_record_preflight.py solution.json scale-observations.csv
```

| 退出码和 `pair_status` | 审阅操作 |
| --- | --- |
| 0 · `match` | 保留输出中的报告 SHA-256。另看检核结论，可为 `pass`、`fail`、`unverified` 或 `not_provided`，四种状态均可对应完整记录。 |
| 1 · `mismatch` | 查看首个差异字段 `field` 和可用时从 1 开始的 `row_number`。同名替换、重排、数值改写和给空栏填 0 都可能造成差异。 |
| 2 · `unknown` | 缺少文件、必要列、身份依据或版本不支持。保留旧件，寻找原始导出或从原来源重新导出到新文件。 |
| 3 · `invalid` | 检查 JSON、CSV、重复列、非有限数或不合理的输入倍率。不要为了获得匹配而补写估计值。 |

核对范围为 `gsw.scale_solution/1`、`gsw.scale_constraints/1`、求解器版本 1 和 `gsw.scale_observations/1`。报告上限 16 MiB，表上限 64 MiB。接受 UTF-8 和带 BOM 的 UTF-8。工程的坐标与尺寸摘要、视口临时读数、图像质量报告没有此配对契约，核对器不会把它们当作尺度观测。

1. 按[求解器](../native/backend/scale_constraints.py)的序列化规则重算原请求、规范化请求及解的 SHA-256。另对 JSON 原文件的全部字节计算 `report_sha256`。重排 JSON 或只改换行也会造成原件摘要不符。
2. 对照[观测表导出定义](../native/src/ScaleObservationCsv.h)，逐行核对报告、请求、解及输入身份，保留请求顺序并按约束 ID 关联拟合和检核结果。比对原始 `row_json`、点坐标、端点、相机标识、参考单位、数值、来源和状态。不会从相机姿态补填缺失端点，也不展开相关点对。
3. 来源类别、图层 ID、文件名、输入单位、输入尺度状态与输入倍率仅见于 CSV。核对器检查这些列跨行一致，并检查显式 PLY 表头声明与倍率相符。若整表一致地改写为另一组合理声明，单靠报告无法识别。输出始终保留 `source_context_verification=unknown`。未知输入倍率为 `null`，不会从拟合结果借用。自定义单位仅概括为 `other`，具体文本请看原表。

## 验收边界

```sh
python3 -B scripts/test_measurement_record_preflight.py -v
```

基线为 RC25 `c1ecc731`。Linux 的 9 组命令行测试覆盖同名文件、错误版本、摘要缺失或矛盾、控制点与距离行、空值、零值和异常数值。另用同一相机基线的两份合成解做对照。两者拟合倍率均为 0.25，原配对保留一份通过、一份失败的独立检核结论，交换同名报告后均在首行报告摘要处检出差异。此次另复核了先前在 Linux Qt 中生成并留存的 6 组 Sim3 合成记录，各含中、英、日和重开后观测表，共 24 份。没有重建或运行桌面程序。

核对器只比较两份记录，无网络访问，不读工程、模型或附件，不复算拟合，不判断观测独立性，也不认证数据来源。未改导出、工程、比例或默认值。Windows、实体 GPU 和真实建筑未验证。
