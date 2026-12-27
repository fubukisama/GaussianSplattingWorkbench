# RC52 · UTF-8 文本点云的 BOM 与换行

[RC52 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c90719e98f5ff0736ee1062a830d3e18566e2c76) · [QtCore 探针](rc52-text-encoding-2026-12-27.cpp) · [生成与校验](rc52-text-encoding-2026-12-27.py) · [逐项 SHA-256](rc52-text-encoding-2026-12-27.json)

**8/8 通过。** 两种布局各用同一份文本，分别组合 UTF-8 有或无 BOM、LF 或 CRLF。读取后表头、单元格、原始行号、列映射和元数据均符合预期。八份输入的原始字节各不相同，`sourceSha256` 逐份匹配，原文件均未修改。八份工作 PLY 逐字节相同。即使点值相同，换行或 BOM 改变后也要保留对应原件。

[RC49 记录](rc49-text-cloud-2026-12-27.zh-CN.md)、[原生测试](../../native/tests/TextPointImportTests.cpp)和[窗口样本](../../native/src/TextPointSmokeTest.cpp)已有 BOM、CRLF 或多语言列名用例。本次补同一布局的四种字节对照，未重跑旧套件。沿用[支持范围](../TEXT_POINT_IMPORT.md)。

| 输入 | 表头和注释 | X、Y、Z、R、G、B、强度的零基列号 | 通过 |
|---|---|---|---:|
| 逗号 CSV | 首行以带引号的“反射強度”开头，第二行是中日文注释，地点值含逗号 | 4、6、1、3、7、5、0 | 4/4 |
| 制表符 XYZ | 首行为中日文注释，第二行含“反射强度” | 1、3、5、6、4、0、2 | 4/4 |

两种布局记录相同的两个点，均为原文件第 3、4 行。调用[实际读取器](../../native/src/TextPointImport.cpp)的 `inspect`、`mappingError` 和 `convert`。核对三轴明确标注的 cm，保留坐标原值。独立按小端格式打包预期点记录，核对双精度 XYZ、显示与原始 RGB、强度 0 和 12.5、有效位及强度显示码。未推测未声明的列或单位。

## 复验

Linux CPU，QtCore 6.8.2、G++ 14.2、Python 3.12.16。本轮复用匹配 RC52 读取器源码 `51f18bdc800701e1978767f1400d9173580a4a8f` 的对象文件。以下在候选源码根目录用同一源码编译，`OUT` 指向独立空目录。

```sh
probe=docs/validation/rc52-text-encoding-2026-12-27
g++ -std=c++20 -Os -pipe -fPIC -Inative/src $(pkg-config --cflags Qt6Core) \
  "$probe.cpp" native/src/TextPointImport.cpp $(pkg-config --libs Qt6Core) -o "$OUT/reader"
TMPDIR="$OUT" python3 -B "$probe.py" "$OUT/reader"
```

仅新增合成验证材料。未测 Shift_JIS、CP932、PTS、表格软件实际保存、窗口操作、工程重开、Windows、GPU、训练或实景精度。[历史失败和跳过项](rc50-2026-12-27.zh-CN.md)继续保留。未发布、未安装。
