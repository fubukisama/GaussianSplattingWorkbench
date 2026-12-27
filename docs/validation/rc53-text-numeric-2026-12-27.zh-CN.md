# RC53 · 文本点云的正负号、指数和小数点

[基线源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2531c9bc3365110a8b5701a634a1fe36fa1ddbd5) · [读取探针](rc53-text-numeric-2026-12-27.cpp) · [样本与断言](rc53-text-numeric-2026-12-27.py) · [结果和原始 SHA-256](rc53-text-numeric-2026-12-27.json)

**3/3 份合法文件生成同一份工作 PLY，2/2 个边界样本按预期停止。** 原始输入 5/5 保持字节不变。未发现本组数值被静默改写，只新增验证材料。

[RC50](rc50-2026-12-27.zh-CN.md)已复跑含 `1e3`、负坐标、重复空格和手动映射的[对照](rc49-text-cloud-2026-12-27.cpp)。[既有测试](../../native/tests/TextPointImportTests.cpp)还列有 `-2.5e-1` 和坐标 `inf` 的检查。[RC52 编码专项](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b003dcd1fcc379233e980908246cf22832202219/docs/validation/rc52-text-encoding-2026-12-27.zh-CN.md)核对 BOM 和换行。本次只补带前导正号、带符号指数与逗号单元格的数值对照，未重跑以上套件。

## 应怎样填写

- 按[格式说明](../TEXT_POINT_IMPORT.md)使用小数点。逗号分隔 CSV 中，`+6.50000125E+5`、`"-.25e+1"`、`+1.25E-1` 正确读为 650000.125、−2.5、0.125。保留字段周围空格的输入与普通十进制 CSV 结果一致。
- 无表头 XYZ 使用不等间距的空白。按原始顺序 `I X Z Y` 显式指定 X、Y、Z、强度的零基列号为 1、3、2、0。结果与两份 CSV 逐字节一致。没有单位声明，工作 PLY 未添加单位。
- 每份文件含相同的三个点。逐条解包工作 PLY 核对双精度坐标、强度原值、有效位及显示码。强度 0 和 −2 都有效，强度 `NaN` 表示缺测。
- 在两个独立 CSV 中，分别把第一条记录的 X 填成 `NaN` 和带引号的 `"1,25"`。两者都保留四个字段，[映射校验和转换](../../native/src/TextPointImport.cpp)均提示第 2 行第 1 列需要有限坐标，未返回工作文件。引号能把逗号保留在一个字段内，不能让它成为小数点。未测试无引号的歧义写法，勿依赖自动推断。

## 复验

Linux CPU、QtCore 6.8.2、G++ 14.2、Python 3.12.16。复用与 RC53 读取器源码 `51f18bdc800701e1978767f1400d9173580a4a8f` 对应的对象文件。以下在源码根目录直接使用该源码，`OUT` 为独立空目录。

```sh
probe=docs/validation/rc53-text-numeric-2026-12-27
g++ -std=c++20 -Os -pipe -fPIC -Inative/src $(pkg-config --cflags Qt6Core) \
  "$probe.cpp" native/src/TextPointImport.cpp $(pkg-config --libs Qt6Core) -o "$OUT/reader"
TMPDIR="$OUT" python3 -B "$probe.py" "$OUT/reader"
```

仅检查小型合成样本。未扩展编码、PTS 或单位支持，未测物理精度、界面、Windows、GPU、训练或完整应用。[历史限制](rc50-2026-12-27.zh-CN.md)仍保留，未发布、未安装。
