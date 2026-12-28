# RC75 · 文本扫描点云的强度列建议

[RC74 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e572b64d771b528d64066c403a382e76a6e00b8a) · [操作说明](../TEXT_POINT_IMPORT.md) · [实测计数](rc75-scan-attributes-2026-12-28.json)

## 用户可见问题

在“导入文本点云（自选列）”中保留默认列建议，以下 CSV 会把有效性标志存成两次强度测量。在 RC74 中，若另有唯一的原始强度列和显示码列，两者都会命中包含 `INTENSITY` 的列名规则，导致强度默认未选。自选列窗口允许用户修改建议。本次直接调用[该窗口使用的导入函数](../../native/src/TextPointWindow.cpp)，没有操作 GUI。

```csv
X,Y,Z,intensity_valid
0,0,0,1
1,2,3,0
```

[修复](../../native/src/TextPointImport.cpp)只影响新导入时的列建议。根据工作台[文本点云记录](../../native/src/TextPointRecord.h)和[既有测量字段](../../native/src/LasModelExport.cpp)，排除 `gsw_point_intensity_code`、`gsw_e57_intensity_code` 两个显示码。出现 `intensity_valid` 或 `e57_intensity_valid` 时保持强度未选，避免把占位值当测量值。四个名称不区分大小写，沿用带括号或方括号的表头规则。手选、无表头约定、强度编码和 PLY 格式保持不变。

**有独立有效标志时**，请保留原件，按数据来源的定义在副本中将无效读数标为 `NA`，保留有效的 0，再手选原始强度列。未选列不会写入工作 PLY。手选强度不会自动应用另一列的掩码。旧工程会保留历史选择，曾误选的工程请对照原始表另行重导。

## 实际对照

[早期照片通道](rc44-2026-12-27.zh-CN.md)、[表头优先级](rc50-2026-12-27.zh-CN.md)、[数值与缺测](rc53-text-numeric-2026-12-27.zh-CN.md)及[无表头首行](rc74-scan-2026-12-28.zh-CN.md)未覆盖上述辅助列冲突。下表为本次 10 组输入分别经两版转换的有效强度计数。每组含 3 点，裁剪保留前 2 点。

| 表头条件 | 组数 | RC74 原云 / 裁剪 | RC75 原云 / 裁剪 |
|---|---:|---:|---:|
| 仅有一种标志或显示码，无强度测量 | 4 | 3 / 2 | 0 / 0 |
| 唯一原始强度与显示码并列，两种顺序 | 2 | 0 / 0 | 2 / 1 |
| 原始强度与有效标志并列，沿用默认选择 | 1 | 0 / 0 | 0 / 0 |
| 原始强度与有效标志并列，手选已标明缺测的强度列 | 1 | 2 / 1 | 2 / 1 |
| 普通原始强度 | 1 | 2 / 1 | 2 / 1 |
| 只有坐标与 RGB | 1 | 0 / 0 | 0 / 0 |

- [新增原生断言](../../native/tests/TextPointImportTests.cpp)链接 RC74 时在第一项辅助列检查处失败，链接 RC75 后整个 `text_point_fields` 测试源通过。还检查了注释表头、未知轴名、两个真实强度候选和显式选择。
- 20/20 个重复列映射被拒绝，20/20 次提交前取消未留下工作文件。换名重试 20/20 成功，两个输入文件的内容均保持原样。
- RC75 用独立进程打开 10 份 RC74 和 10 份 RC75 写出的旧式 JSON `.gsw` 工程。图层 ID、路径、映射元数据、强度开关可用性和显示设置均与保存时相符。表中最后 4 组新旧工作 PLY 逐字节相同。
- [原生裁剪数据层](../../native/src/SourceCropPly.cpp)输出 20/20 份保留行记录逐字节相同，源 SHA、毫米单位、有效黑色和缺色灰色均符合预期。含原始强度和显示码的两组在 RC75 保留原值 0、缺测和 42，有效位为 1、0、1。裁剪后的唯一有效强度为 0，范围为 [0, 0]。
- 取其中 1 份裁剪模型，复用 [RC74 的定尺度 CLI 对照](rc74-scan-2026-12-28.py)。明确给定 1000 个源单位对应 1 m，实际执行 `inspect` 和 `create-version`。2 个点的米制坐标符合预期，10 个非坐标字段及原模型归档逐字节相同。

## 复跑与限制

在 Linux CPU 使用 GCC 14.2、Qt 6.8.2、Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。将[探针](rc75-scan-attributes-2026-12-28.cpp)分别与两版 `TextPointImport.cpp`，相同的 `SourceCropPartition.cpp`、`SourceCropPly.cpp`、`WorkspaceDocument.cpp` 及其 moc、`CameraDatasetInfo.cpp`、项目包与 miniz 组件、Qt Core / Gui 链接。工程组件沿用已有对象。然后从仓库根目录运行[合成对照](rc75-scan-attributes-2026-12-28.py)。

```sh
python3 -B docs/validation/rc75-scan-attributes-2026-12-28.py ./probe-rc74 ./probe-rc75 native/worker/scale_constraints.py
```

仅核验合成文本、工作 PLY、工程数据层和上述 CLI。未执行完整桌面构建、界面渲染、完整裁剪 CLI、压缩工程、Windows、GPU、真实扫描或训练。E57 名称只作为文本列名，环境缺少 E57Format 开发库。程序未更改 PTX、E57、裁剪或定尺度算法，未对其他厂商的列名或实际测量精度作推断。未发布或安装。
