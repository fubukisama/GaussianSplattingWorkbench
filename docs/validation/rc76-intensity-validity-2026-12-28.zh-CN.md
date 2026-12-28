# RC76 · 显式选择文本点云的强度有效标志

[RC75 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d262be577947c213bf35866affe49b2318d93046) · [三语操作说明](../TEXT_POINT_IMPORT.md) · [实测结果](rc76-intensity-validity-2026-12-28.json)

## 如何使用

在“文件 → 导入文本点云（自选列）”中核对坐标和分隔符。**只有来源明确规定 1 有效、0 无效时**，才为“强度”和“强度标志”选择两个不同的列。以下示例中选择第 4 列和第 5 列。标志默认不选。文件列名不会自动启用标志。

```csv
X,Y,Z,intensity,intensity_valid
0,0,0,0,1
1,2,3,-9999,0
2,3,4,42,1
```

| 选择 | 保留点数 | 有效强度数 | 强度范围 |
|---|---:|---:|---|
| RC75 或 RC76 只选强度 | 3 | 3 | [−9999, 42] |
| RC76 同时选择强度和标志 | 3 | 2 | [0, 42] |

- 标志按去除首尾空白后的文本严格检查。标为 `1` 的强度必须是有限数，0 有效。标为 `0` 的强度允许有限数或既有缺测标记。有限占位值留在原始强度字段，有效位及显示码为 0，统计和显示范围排除该值。未选择标志时沿用原导入行为。
- 不猜测反向或其他编码。空标志、`1.0`、布尔字样、未知值、列重复、缺少强度列或标为有效却缺测都会阻止导入。未选择的列仍不会写入工作副本。若标志含义不明，请先核对导出说明。不要只看原始数值推断有效性。
- [映射](../../native/src/TextPointImport.h)保留原七列。启用后才在工程的 `textCloud` 中增加 `intensityValidityColumnZeroBased` 和 `intensityValidValue`，沿用工作 PLY 的 `intensity_valid` 和 `gsw_point_intensity_code`。旧工程保留原选列，重开不会重算历史数据。该选项仅适用于已有的 XYZ/CSV 文本导入。
- [选列窗口](../../native/src/TextPointWindow.cpp)沿用预览、语言切换和确认流程。[转换器](../../native/src/TextPointImport.cpp)在预览和完整读取中执行相同检查。普通 XYZ/CSV 导出仍只含坐标和显示色，归档有效位请保存工程或保留源属性的 PLY。

## 实际复核

[原生文本测试](../../native/tests/TextPointImportTests.cpp)通过。11 组标志或读数错误、5 组重复或越界列、只选标志不选强度，以及第 25 行才出现的非法标志均被拒绝。提交前取消没有留下工作文件。全部标为无效的 XYZ 保留点，未生成强度范围。

[无窗口对照](rc76-intensity-validity-2026-12-28.py)共 14 次，每次先拒绝列冲突，取消一次，再换名重试、保存旧式 JSON `.gsw`、单独进程重开并通过原生 PLY 裁剪数据层核对。14/14 通过。

- RC75 的 4 组普通或手选对照分别由两版写出，工作 PLY 逐字节相同。另 2 次比较有限占位值的只选强度模式，结果也一致。
- 4 次显式标志测试覆盖有限占位值、由 RC75 探针反向重开、既有缺测标记和全无效。核对映射、原件 SHA、原始读数、有效位、显示码、毫米坐标、黑色与缺色。每份裁剪输出都与保留的源行逐字节相同。
- 对其中 1 份裁剪 PLY 用 `scale_constraints.py` 实际执行 `inspect` 与 `create-version`。给定 1000 个源单位对应 1 m，2 个点的米制坐标符合预期，其他 10 个字段及原模型归档逐字节一致。

## 复跑与边界

Linux CPU，GCC 14.2、Qt 6.8.2、Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。分别使用 [RC75 探针](rc75-scan-attributes-2026-12-28.cpp) 和 [RC76 探针](rc76-intensity-validity-2026-12-28.cpp)，各自链接对应版本的文本导入器。[工程及裁剪组件](rc75-scan-attributes-2026-12-28.zh-CN.md)沿用既有对象。两个探针均用 QCoreApplication。在仓库根目录执行以下命令。

```sh
python3 -B docs/validation/rc76-intensity-validity-2026-12-28.py ./probe-rc75 ./probe-rc76 native/worker/scale_constraints.py
```

使用现有 Qt 开发包中的头文件独立检查选列对话框类的 C++ 语法。用仓库 `scripts/native_i18n.py` 校验完整 3102 条翻译和本次源码子集的 58 条消息。未编译整个主窗口，未运行 GUI、完整翻译源扫描、GL、压缩工程、完整裁剪 CLI、Windows、GPU、训练或真实扫描。未改 PTX、E57、已有 PLY 数据及来源校验。仅为源码候选，未发布或安装。
