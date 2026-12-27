# RC45 坐标、尺寸与尺度观测表的数字导出复验

2026-12-27 · [源码基线 `66d2da515e3c5484bbe568a0122d9fec1e17541f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/66d2da515e3c5484bbe568a0122d9fec1e17541f) · [数值结果](rc45-numeric-export-2026-12-27.json) · [Python 驱动](rc45-numeric-export-2026-12-27.py) · [QtCore 探针](rc45-numeric-export-2026-12-27.cpp)

**复算请读取导出的文件，保留原始请求和报告 JSON。** 对同一个合成包围盒，`formatSceneLength` 生成短标签 `8.30945 mm`，坐标 CSV 的 `diagonal` 和 JSON 的 `globalDiagonal` 均保留 `8.30945481968019`。测试比较的是显示函数和写出函数，未运行窗口。本次未复现数值损失，不改产品、指标、默认值、训练来源或历史文件。

## 两条实际路径

1. [主窗口的坐标与尺寸报告](../../native/src/MainWindow.cpp)调用 [writeSceneCoordinateReport](../../native/src/SceneCoordinates.cpp)。探针将合成文件中的四个端点直接交给 `SceneCoordinateTracker`，按原始模型坐标写出 CSV 和 JSON。未测试视口取点、文件选择框或主窗口的场景到源坐标变换。
2. [模型定尺度](../../native/src/ScaleConstraintsDialog.cpp)调用 [scale_constraints.py](../../native/worker/scale_constraints.py) 的 `inspect` 和 `solve`。探针读取真实回执对应的完整 JSON，用 [modelContext 与 csv](../../native/src/ScaleObservationCsv.h) 生成观测表，核对 SHA-256、原始行、字段与单位。测试不经过导出按钮和文件名检查。观测表用于核对，完整重放需要原件，参见[列定义](../CAMERA_SCALE_P1.md)。

## 对照结果

四点采用双精度 ASCII PLY。两份文件只相差一行毫米声明。两条距离观测把独立检核排在拟合之前，检核来源文字含逗号。拟合段从 −8.125 到 −5.125，长 3 个原始单位，参考长 6 mm，得到每原始单位 0.002 m。检核段长 1 个原始单位，参考长 0.20000000012345678 cm。按同一双精度运算，有符号残差为 `0.002 - 0.20000000012345678 × 0.01`，文件中读回 `-1.234568003383174e-12` m。

| 检查 | 已声明毫米 | 未声明 |
| --- | --- | --- |
| 坐标 CSV 的长度单位 | `mm` | `u` |
| 坐标 JSON 的单位 | `millimetres`，附米制尺寸 | `unknown`，无米制尺寸 |
| 观测表输入单位与输入倍率 | `mm`，0.001 | `unknown`，倍率留空 |
| 解算倍率 | 0.002 | 0.002 |
| 长度显示函数 | 8.30945 mm | 8.309455 u |
| CSV 与 JSON 的对角线数值 | 8.30945481968019 | 8.30945481968019 |

- 系统和 Qt 均能识别 C、英语（美国）、中文（中国）、日语（日本）、德语（德国）和法语（法国）。德法小数符为逗号。两份输入各测六种区域设置，12/12 组均通过。同一输入的三份文件跨区域设置逐字节相同，共读取 36 份。每份观测 CSV 含 53 列、2 行观测，均为 UTF-8 BOM、CRLF 行尾、小数点和逗号分隔。
- 对坐标范围、中心、尺寸、显示平移、对角线、参考面、观测端点、参考距离、倍率、权重、容差、数值余量、预测距离与残差，将文本读回双精度后精确比较。负坐标与小数均保留。拟合行的原单位标准差和米制标准差一致换算，检核行的未提供值保留空白。
- 每份模型分别在 C 和德语环境运行一次检查和求解，4/4 组成功，检查与求解 JSON 在两种环境下逐字节一致。每次使用新的合成目录。模型、请求、检查与求解文件的哈希在复验后不变。这不能保证电子表格自动导入后的数字精度。

## 复跑与限制

运行环境为 Linux CPU、Qt 6.8.2、GCC 14.2、Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。只链接 QtCore，QtGui 头文件提供坐标类型。以下示例从仓库根目录运行，`QT_HEADERS` 指向包含 QtCore 和 QtGui 的 Qt 6 头文件目录，`QT_LIBS` 指向 Qt 6 库目录，`OUT` 指向空的临时目录。需已有上述区域设置。

```sh
c++ -std=c++17 -Os -fPIC -pipe -ffunction-sections -fdata-sections -Wl,--gc-sections -s \
  -I"$QT_HEADERS" -I"$QT_HEADERS/QtCore" -I"$QT_HEADERS/QtGui" -Inative/src \
  docs/validation/rc45-numeric-export-2026-12-27.cpp native/src/SceneCoordinates.cpp \
  -L"$QT_LIBS" -lQt6Core -o "$OUT/check-numbers"
python3 -B docs/validation/rc45-numeric-export-2026-12-27.py "$OUT/check-numbers"
```

结果 JSON 的 SHA-256 为 `4ad0ac19cdbc58351a27ca6b5fa83be58a5f6a32cfa03a1bf22e1cec5a8051f7`。结果中包含 Qt 版本。此复验只覆盖两组小型合成距离约束，未验证任意输入、其他平台、相机基线、第三方表格程序、实景精度或硬件性能。保留 [RC45 已知限制](rc45-2026-12-27.zh-CN.md)，未执行 GUI、Windows、GPU、训练、渲染、安装或发布。
