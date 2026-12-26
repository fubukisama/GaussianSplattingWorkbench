# 建筑点云 PLY 坐标存储预检

如需一次核对不同格式，请用[多文件点云预检](SCAN_PREFLIGHT.zh-CN.md)。

当两片墙面相距 5 mm、点云坐标在数百万米附近时，先确认文件能否容纳这些差别。这个工具只读指定文件的顶点坐标，逐轴报告源数据的数值间距。**测量精度、此前是否丢失过细节、从源坐标到工程坐标的变换和相机拾取精度均未知。**

## 使用

如需核对 LAS / LAZ 头部的整数网格，请用[单独的只读预检工具](LAS_COORDINATE_PRECISION.zh-CN.md)。

在仓库根目录运行。沿用项目 CPU 检查环境中的 NumPy 和 plyfile，依赖版本见 [requirements-native-checks.txt](../scripts/requirements-native-checks.txt)。无需打开工作台。

```sh
python -B scripts/ply_coordinate_precision.py building.ply --gap-mm 5
python -B scripts/ply_coordinate_precision.py surveyed_local.ply --unit m --gap-mm 5
python -B scripts/test_ply_coordinate_precision.py -v
```

第一条以文件头声明为准。第二条适用于已有独立依据确认源坐标以米表示的文件。不要凭坐标量级猜测单位。成功读出时退出码为 0，即使部分字段为 `unknown`。输入或布局无法处理时返回 2。JSON 输出到标准输出，不创建报告文件，不重定原点，不写入点云、工程或元数据。

## 如何解读

- `format` 和 `vertices` 表示 PLY 格式和顶点数。`axes.x/y/z` 各自包含属性类型 `type` 和源坐标范围 `range`。上下界使用十进制字符串，按数值比较。应逐轴查看，同一文件可以混用 float32 和 float64。
- 对二进制浮点数，`step` 是该轴最大绝对坐标所在二进制区间的一个 ULP，以源单位表示。对正的正规数 x，值为 2 的 `floor(log2(x)) − p + 1` 次方，p 分别为 24 和 53。实现用整数指数计算。零和次正规数取最小正次正规数的间距。恰逢 2 的整数次幂时，向零一侧的间隔可能更小。最大有限数沿用所在区间的有限间距。整数属性按一个编码单位计。
- `step_mm` 只按明确的 m、cm 或 mm 源单位换算。只采纳独立的 `comment` 或 `obj_info` 单位声明，如 `comment units m`、`obj_info coordinate_unit cm`，支持相应英文全称。`unit_source` 区分头声明、显式参数、两者一致、缺失、冲突和不支持的声明。单位缺失且未提供参数、声明冲突或无法识别时，毫米间距为 `unknown`。工具不读取 .prj、.camera-scale.json 或工程变换，不替代工作台的单位优先级和坐标合同。
- `--gap-mm` 是可选的对照间隔。提供后，`step_ge_gap` 仅表示上述间距是否大于或等于给定值。为 true 时，应检查该量级附近的细节是否已丢失，两个点也可能分居舍入边界两侧。为 false 时仍无法证明两点可以测准。每轴最大量级可以出现在不同顶点。
- ASCII 文件按原始十进制数读取范围，保留头声明的属性类型。文本小数位数、导出时的舍入和不同读取器的转换不能由属性名推断，因此间距和间隔对照均为 `unknown`。对已量化的值改写双精度类型也无法恢复原始信息。

适用范围为项目现有尺度头解析器接受的 PLY 1.0，首元素为 vertex，顶点各属性均为标量，包含小写 x、y、z。二进制支持大小端，按约 2 MiB 的记录块扫描全部顶点。ASCII 每行一个顶点。后续元素不参与检查。工具不检查文件中每个面的完整性，不评估采集误差、建筑尺寸、深度缓冲、屏幕覆盖或物理标定。坐标范围本身可能敏感，分享前请检查。

## 合成对照

令两点的局部 Y 为 99.992 m 和 99.987 m。先在双精度中加 4,200,000.25 m 偏移，再分别以米和厘米编码。测试文件的 X、Y 属性可以使用不同位宽。用标准库 `struct` 直接检查 float32 编码，用 `math.ulp` 或 `math.nextafter` 复核 float64 相邻值。

| Y 属性和场景 | 存入的两个 Y 值，源单位 | 最大量级处的间距，mm |
|---|---|---:|
| float32，局部 m | 99.99199676513672 / 99.98699951171875 | 0.00762939453125 |
| float32，局部 cm | 9999.2001953125 / 9998.7001953125 | 0.009765625 |
| float32，大偏移 m | 4200100 / 4200100 | 500 |
| float32，大偏移 cm | 420010016 / 420010016 | 320 |
| float64，大偏移 m | 4200100.242 / 4200100.237 | 约 9.31 × 10⁻⁷ |
| float64，大偏移 cm | 420010024.2 / 420010023.7 | 约 5.96 × 10⁻⁷ |
| ASCII，声明 float | 4200100.242 / 4200100.237 | unknown |

大偏移 float32 两组在写入文件时已经丢失 5 mm 差别。如果原始高精度数据仍在，可在上游另存双精度副本，保留原文件和坐标记录，再核查实际工作流。

此前独立的[拾取对照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d8c9f55fd2cd6a1a83255636e9edf230c779ec61/docs/validation/surface-picking-2026-12-26.md)中，约 100 m 处的等效米、厘米场景命中同一个像素，写回中心仍相差约 48.8 mm。那组文件采用 double 坐标，实读深度也有差异。该差值不能直接归因于 float32 存储间距，无法据此推断真实建筑误差。此预检不改变拾取或渲染。

**English.** Run the first command to inspect raw PLY XYZ ranges and per-axis binary spacing. Use `--unit` only with independent evidence. Text precision, conflicting units and unverified conversions remain unknown. No files are changed. Storage spacing cannot certify measurement accuracy.

**日本語。** 最初のコマンドで PLY の元座標範囲と軸ごとの格納間隔を確認できます。`--unit` は元単位が確認できた場合に限り指定してください。テキストの精度、単位の矛盾、未確認の変換は不明として扱います。ファイルは変更しません。格納間隔から測定精度は保証できません。
