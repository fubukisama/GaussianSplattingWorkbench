# RC55 文本点云的中日文路径和空格

**Linux UTF-8 环境下 14/14 通过。** 标准 XYZ 和重排列 CSV 各 7 组。工作目录内的 `points.ply` 均已生成且可读，所有输出字节相同。原文件内容、文件名及对应的源摘要均正确。仅增加验证材料，保留产品原有行为。

[RC55 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/f2bda1d66a29f0eddc2a57b50bdceaa9e4c98c09) · [QtCore 验证程序](rc55-unicode-path-2026-12-27.cpp) · [逐例路径、列映射和摘要](rc55-unicode-path-2026-12-27.json)

## 验证范围

[RC52](rc52-text-encoding-2026-12-27.zh-CN.md) 已测试中文和日文文件名、表头、BOM 与换行。[定尺度回执](rc44-unicode-input-2026-12-27.zh-CN.md)和[几何报告对照](../GEOMETRY_COMPARISON.zh-CN.md)涉及 Python 命令行编码。[原生交接测试](../../native/tests/PathHandoffTests.cpp)使用相机数据。本次单独改变文本点云输入路径与工作根目录，固定同一格式的文件内容为 ASCII。

[桌面入口](../../native/src/TextPointWindow.cpp)调用的[读取器](../../native/src/TextPointImport.cpp)在 QtCore 中实际运行了 `inspect`、`mappingError` 和 `convert`。每种格式使用以下 7 组自建短路径。

1. ASCII 基线及带空格的 ASCII 路径，共 2 组。
2. 仅更改文件名，分别为 `测量 一号` 和 `測量 データ`，共 2 组。
3. 仅更改输入父目录或仅更改工作根目录，各 1 组。
4. 同时使用 `建物 調査/原始 点云/観測 点 甲` 加扩展名，以及工作根目录 `測量 工程/输出 结果`，共 1 组。

## 数据核对

| 输入 | 采用的零基列号 X、Y、Z、R、G、B、强度 | 结果 |
| --- | --- | --- |
| CSV，表头为 z、blue、x、green、y、red | 2、4、0、5、3、1、−1 | 7/7 |
| XYZ，无表头的标准六列 | 0、1、2、3、4、5、−1 | 7/7 |

每次核对预览路径、文件名、标准布局标志、映射和 `sourceSha256`，重新读取源文件比对原始字节。在转换结果持有临时目录期间，核对目录位于指定工作根下，打开已提交的工作 PLY。两个顶点的双精度 XYZ 分别为 (650000.125, 42.25, −0.5) 和 (650000.375, 42.75, 2)，RGB 为 (0, 128, 255) 和 (250, 10, 8)。逐字节比对含显示色、原始色及有效位的 104 字节顶点区。未声明单位。完整 PLY 的 SHA-256 为 `ea949ee2ec4fc0256f8a6e69f55e3ba8325e15cc390a0b6328b234b0bf16a93f`。

## 复跑

Linux CPU、QtCore 6.8.2、G++ 14.2。读取器 Git 对象为 `51f18bdc800701e1978767f1400d9173580a4a8f`。在源码根目录运行，`OUT` 指向独立空目录，使用已有 Qt6Core 开发环境。

```sh
g++ -std=c++20 -Os -pipe -fPIC -Inative/src $(pkg-config --cflags Qt6Core) \
  docs/validation/rc55-unicode-path-2026-12-27.cpp native/src/TextPointImport.cpp \
  $(pkg-config --libs Qt6Core) -o "$OUT/reader"
TMPDIR="$OUT" "$OUT/reader"
```

路径按测试临时目录的相对名称记录，随机目录名不进入结果。未测试窗口、工程接管和重开、原生 PLY 输入、Windows、UNC、长路径、CP932 文件内容、GPU 或训练。未发布或安装。
