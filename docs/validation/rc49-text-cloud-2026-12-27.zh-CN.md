# RC49 独立候选 · 文本点云表头识别

当 `#` 或 `//` 注释也列出坐标名时，RC49 可能把下一行的真实表头当作点，提示“第 2 行、第 1 列不是有效的有限坐标”。例如以下 CSV 的单位应来自第二行。

```csv
// X[cm],Y[cm],Z[cm],id
Z[mm],X[mm],Y[mm],id
3000,1000,2000,42
```

在 RC49 可用“文件 → 导入文本点云（自选列）”，将“表头”设为“首个数据行是表头”，核对列映射。该设置在本例及另四个对照中均生效。候选的自动检测也读出 **X = 1000、Y = 2000、Z = 3000，单位 mm**，不换算原值。

[合成对照代码](rc49-text-cloud-2026-12-27.cpp) · [逐项结果及哈希](rc49-text-cloud-2026-12-27.json) · [格式说明](../TEXT_POINT_IMPORT.md) · [RC49 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8876496c8a8cb84d883ac7636534fd7a3f7ca12c)

## 适用范围

- [主窗口分派](../../native/src/MainWindow.cpp#L4005)和[列映射入口](../../native/src/TextPointWindow.cpp#L120-L153)接受 `.xyz`、`.csv`。这里没有 `.pts` 入口，未以改扩展名的方式代测。Cyclone PTX 另有读取器。
- [预检](../../native/src/TextPointImport.cpp#L114-L136)只改变自动表头判定。跳过指定前置行后，首个非空、非注释内容行必须没有数值单元格，且现有列名规则能唯一识别 X、Y、Z，才优先于同宽的注释提示。保留注释辅助选列及原有“无表头”“首个数据行是表头”选项。带数字的首点即使备注写着 X、Y、Z，在注释已指定坐标列时也保留。
- 标准 CSV 和原有空白分隔六列 XYZ 延用直接导入规则。其他布局应预览确认，四列等无表头数据的建议不代表已确定字段含义。RGB 三列一起选或全部省略。仅当真实表头的所选三轴匹配并一致标明小写 `m`、`cm`、`mm` 才记录相应单位。仅注释标注、缺失或混用仍未知。没有推断坐标系、修改标定或重写旧工程。
- 历史核对覆盖[已有记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8876496c8a8cb84d883ac7636534fd7a3f7ca12c/CHANGELOG.zh-CN.md)中的 RC10 文本单位、RC21 源单位与拟合倍率、LAS/LAZ 颜色、RC23 单位冲突与 RC26 导入诊断。RC19、RC26 和 RC49 的读取器、两个头文件、ASCII 列适配器及原测试各自的 Git 文件标识一致。[RC26 验证记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a/docs/validation/rc26-linux-build-2026-12-26.md)中已有 `text_point_fields` 及窗口结果。本次只补注释和真实表头并存时的数据层对照，未重做早期各版或窗口测试。

## Linux CPU 复核

基线 `8876496c8a8cb84d883ac7636534fd7a3f7ca12c`。复用与远端 RC49 原生子树 `e34d22bf5975e5d629f62cf3354bf65995e684ec` 完全相同的已有 RC48 文件，逐一核对文件标识。用同一个探针分别链接基线和修复后的读取器，调用桌面使用的 `inspect → mappingError → convert`。14 份不同字节输入，5 份各验证两种表头设置，其余 9 份各验证一次。

| 对照 | RC49 | 候选 |
| --- | ---: | ---: |
| 注释和真实表头并存，自动检测 | 0/5 | 5/5 |
| 同一批文件，显式选择首个数据行为表头 | 5/5 | 5/5 |
| 其余布局、单位、行号和属性对照 | 9/9 | 9/9 |
| 合计 | 14/19 | 19/19 |
| 输入文件原字节保持一致 | 19/19 | 19/19 |

5 项旧失败均未生成工作 PLY。修复后，5/5 自动结果的 PLY SHA-256 与原版手选结果相同。原先通过的 14 项记录完全相同。两版各重复运行一次，原始 JSON 输出均与各自首次结果逐字节相同。另用独立字节对照匹配 5 份源 SHA-256 和上例小端双精度 PLY 的 SHA-256。

- 每个成功用例核对预览行号、列号、完整 `gsw.text_points/1` 元数据（含实际源文件 SHA-256）、PLY 头、点序及全部记录。包含空格、制表符、逗号和分号，UTF-8 BOM、中日文、引号、前置行、8 位与手选 16 位 RGB、归一化颜色、有效零和缺测。21 点样本预览 20 行，末点仍计入强度范围。
- 初样将备注列命名为 `a,b,c`，其中 `b` 按[已有别名规则](../../native/third_party/cloudcompare-ascii/AsciiColumns.h)表示蓝色。两版都要求补齐或取消 RGB。最终分别验证了保留原例并显式只选 XYZ、用 `note1,note2,note3` 作无歧义的自动对照。初样不计入上表。
- 两版用相同的 C++20 探针、G++ 14.2.0 和 QtCore 6.8.2。下例在已有开发环境、空闲工作目录中运行，`SOURCE` 指向待测源码，`PROBE` 指向候选所附探针，`OUT` 指向独立可写目录。分别选用两版源码和各自的空输出目录。基线退出码 1，候选为 0。

```sh
g++ -std=c++20 -Os -pipe -fPIC -I"$SOURCE/native/src" \
  $(pkg-config --cflags Qt6Core) "$PROBE" "$SOURCE/native/src/TextPointImport.cpp" \
  $(pkg-config --libs Qt6Core) -o "$OUT/text-cloud-check"
TMPDIR="$OUT" "$OUT/text-cloud-check"
```

[既有测试](../../native/tests/TextPointImportTests.cpp)新增两项回归，整份测试仅通过编译器语法检查。此处实际运行的是上述合成探针。未运行含异常输入的完整套件、工程接纳和保存重开、GUI、Windows、GPU、真实训练或实测数据。未改训练来源、锁定检查点、已有报告或安装行为。独立源码候选，未发布、未安装。

[历史限制](rc47-2026-12-27.zh-CN.md)继续保留。[RC34](rc34-2026-12-27.zh-CN.md) 入口 20/23，未优化网格显示超时，祖先目录含符号链接时保存 0/2。[RC35](rc35-2026-12-27.zh-CN.md) 跳过 15 项 Windows 专项。RC36 阈值调整只涉及数值，旧模型全零四元数或漏算尺度仍需原件重导。早期训练配置和最近距离实验未整合。
