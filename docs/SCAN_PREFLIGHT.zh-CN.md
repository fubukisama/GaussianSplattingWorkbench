# 多文件点云只读预检

在仓库根目录运行。用实际文件名替换样例名，有空格时加引号。输入顺序就是摘要中的编号。

```sh
python3 -B scripts/scan_preflight.py wall.ply grid.las stations.ptx stations.e57
```

**仅使用 Python 标准库**时，可直接选择 LAS、LAZ、PTX 或 E57。PLY 沿用项目已有的 NumPy 和 plyfile，缺少依赖时只对该项提示。以下命令逐行检查 PTX，另一个文件仍只检查 LAS 头部。摘要默认中文，也可选 `en_US` 或 `ja_JP`。

```sh
python3 -B scripts/scan_preflight.py --ptx-full --summary en_US stations.ptx grid.las
```

| 文件 | 实际读取 | 如何判读 |
| --- | --- | --- |
| [PLY](PLY_COORDINATE_PRECISION.zh-CN.md) | 检查签名、布局和源顶点 XYZ。大文件需读取全部顶点。 | `step` 为各轴最大绝对值处的二进制存储间距。ASCII 间距未知。只有单位明确才换算 `step_mm`。 |
| [LAS / LAZ](LAS_COORDINATE_PRECISION.zh-CN.md) | 只读头部及选定 VLR。核对 LASF 签名和压缩声明，不解码点流。 | 各轴 `scale` 为整数网格间距，`offset` 为偏移。垂直单位可能未知。`payload=unverified` 表示内容未验。缺失或过短会提示复核。 |
| [PTX](PTX_STATION_PREFLIGHT.zh-CN.md) | 默认按 Cyclone ASCII 规则检查首站 10 行。加 `--ptx-full` 才核对全部记录和缺测格。 | 没有可自动判定方言和单位的固定签名。首站头通过仍可能缺少末站记录。 |
| [E57](E57_STATION_PREFLIGHT.zh-CN.md) | 只检查文件头及 XML 涉及页的 CRC32C 和所列声明。 | 摘要给出已核页数、声明记录数和字段。有效点数未知，未解码压缩点流。 |

只有从导出记录独立确认某个 PTX 使用 Leica Cyclone ASCII、坐标单位为米且点未预变换，才同时使用 `--ptx-full --confirm-cyclone-metres`。此时命令中只能有一个 PTX，逐行检查通过后才显示用户确认米制，其他文件的单位独立判定。原单格式工具仍提供各自的详细 JSON 和参数。

**读结果**　命令只处理显式列出的文件，不遍历目录、不按其他格式重试、不读取附属文件。摘要写到标准输出，省略文件名和路径。LAS 偏移仍可能含敏感坐标，分享前请检查。参数错误写到标准错误。

- 退出码 0 表示各项完成所列预检。未知单位等仍为 `unknown`，不保证实际导入、原件完整性或测量精度。
- 退出码 2 表示有项目需要核对或参数有误。单个文件出错后继续检查后续文件。参数不合法时不会开始读取。
- 检查中按 Ctrl+C 取消，返回 130。已有输出只覆盖此前处理的项目。

复验命令为 `python3 -B scripts/test_scan_preflight.py -v`。工具不改写点云、不自动转换坐标或调整位姿，也不修改工作台默认行为。
