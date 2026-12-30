# 建筑点云 LAS / LAZ 存储网格预检

如需一次核对不同格式，请用[多文件点云预检](SCAN_PREFLIGHT.zh-CN.md)。

在仓库根目录运行，只需 Python 3 标准库。程序仅读取指定文件的公开头部和少量普通变长记录（VLR），不解码点、不写文件、不读工程或附属文件。

```sh
python3 -B scripts/las_coordinate_precision.py scan.las --gap-mm 5
python3 -B scripts/las_coordinate_precision.py scan.laz
python3 -B scripts/test_las_coordinate_precision.py -v
```

## 读结果

- 对每个轴，源坐标等于有符号 32 位整数乘以 `scale` 再加 `offset`。相邻整数的名义间距 `step` 等于该轴的 `scale`。偏移移动网格原点。用大坐标做浮点加减仍可能丢失差别。
- `declared_range` 按最小、最大排列，`declared_points` 是头部点数。即使退出码为 0，`point_data=not_read`、`bounds_verified=false` 且 `payload_verification=unknown`。数据区全空时 `payload_extent=absent`，未压缩数据区过短时为 `short_for_declared_count`，其他情况为 `unverified`。LAZ 仅按压缩标记和相应 VLR 辨认，未验分块表、压缩流和点内容。
- `unit_source` 给出每轴单位来源或不确定原因。`step_mm` 仅在单位明确时换算。可选的 `step_ge_gap` 比较名义间距是否达到指定毫米值。两者都无法说明扫描噪声、表面间距、配准误差、拾取或测量精度。
- 退出码 2 表示无法读入、头部不完整、参数或布局不支持，或出现异常的比例、偏移、范围等。报告包含坐标和偏移，分享前请检查。

## 同一组 5 mm 间隔

合成点的 Y 轴整数为 99987 和 99992。用同一组坐标分别生成 LAS 和 PLY 测试件，运行本工具和 [PLY 预检](PLY_COORDINATE_PRECISION.zh-CN.md)。没有经过工作台转换流程。

| 格式 | Y 轴编码 | 存储间距 | 两个值 |
| --- | --- | ---: | --- |
| LAS，米 | `scale=0.001`，`offset=4200000.25` | 1 mm | 4200100.237 和 4200100.242 m |
| LAS，厘米 | `scale=0.1`，`offset=420000025` | 1 mm | 420010023.7 和 420010024.2 cm |
| PLY float32，米 | 二进制浮点 | 500 mm | 均为 4200100 m |
| PLY float32，厘米 | 二进制浮点 | 320 mm | 均为 420010016 cm |

LAS 两点占 5 个网格间隔。测试另用标准库从合成 LAS 点中读出整数核对。两个 PLY float64 对照也都保留了数值差别。PLY 工具扫描实际顶点，浮点间距取该轴最大绝对值所在区间的 ULP。LAS 工具只报告头部整数网格，实际点的分布与精度仍未知。

## 单位和适用范围

沿用[桌面端 LAS 点云](LAS_POINT_CLOUDS.md)的常用版本 1.2–1.4 和标准记录长度。格式为 0–3，1.4 另含 6–8。最多 256 个普通 VLR，仅检查一个不超过 32 KiB 的坐标声明。

- GeoTIFF 仅识别明确的投影模型及直接米制单位值 9001。水平键 3076 和垂直键 4099 分开处理。单独的 CRS 编号不能用来推测单位。
- LAS 1.4 的 WKT 标记和记录 2112 需对应。仅读取受支持的投影或局部坐标系直接声明的米、厘米、毫米，要求名称和换算因子一致。复合坐标系的 Z 要有单独的垂直声明。不采用椭球半径或投影参数的单位。脚本只识别有限的括号式 WKT，不验证完整坐标系。
- 缺失、冲突、不支持或无法审阅的声明保留 `unknown`。存在扩展记录（EVLR）时不推断单位。所有检查都不查 EPSG 库、不重投影、不调整工作台导入导出。需核实原始点时，请另行使用正常导入和完整记录核验。

**English**  Use the first command to read the declared LAS grid. Unknown axes stay unknown. Point records, LAZ decompression and survey accuracy are outside this check.

**日本語**　最初のコマンドで LAS ヘッダーの格納間隔を確認します。軸の単位が不明な場合は換算しません。点レコード、LAZ の復号、実測精度は検証しません。
