# RC48 · Cyclone PTX 多站调序与测量字段核对

[RC48 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bec24667a92107fa0fdb691f66d7b4a5e6656959) · [可复跑的 QtCore 对照](rc48-ptx-station-2026-12-27.cpp) · [实际结果和摘要](rc48-ptx-station-2026-12-27.json)

**6/6 个合成文件通过。** 3 个独立站分别单独读入，再按 ABC、BCA、CAB 三种顺序读入。每站在多站文件中各占一次首、中、末位。9/9 份多站 PLY 顶点区与对应单站逐字节相同。没有发现这组输入中的重复变换、漏点、补点或属性串站。只增加验证材料，产品逻辑与训练来源保持原样。

## 验证范围

[四格式预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e9226ce3f4defa31f017627ec287963654eca9b0/docs/SCAN_PREFLIGHT.zh-CN.md)中的 [PTX 工具](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e9226ce3f4defa31f017627ec287963654eca9b0/docs/PTX_STATION_PREFLIGHT.zh-CN.md)可以检查首站头或逐行统计。已有 [PTX 单测](../../native/tests/PtxImportTests.cpp)包含两站各两格的基础对照。[批量导入记录](rc28-scan-batch-2026-12-27.zh-CN.md)关注追加与取消。本次检查桌面读取器两遍读入后写出的逐点属性，未重跑上述套件。

[导入模型](../../native/src/MainWindow.cpp#L3993)在[确认来源](../../native/src/ModelImportDialog.cpp#L34)后调用 [readCyclone](../../native/src/PtxImport.cpp#L200)。测试直接从这个读取函数进入，读取它写出的临时 PLY。遵循项目选择的 [Cyclone ASCII 约定](../PTX_SCANS.md)。本地点以米表示，未预先变换，行向量乘点矩阵一次，原站位姿单独保存。格号按输入顺序从 0 起计，不推断扫描遍历方向。未套用 [E57 多站](../E57_STATIONS.md)的强度范围或[单位冲突检查](../UNIT_CONFLICT_CHECKS.md)中的旁文件规则。坐标参考系未知。

## 可手算的控制点

| 站 | 列 × 行、字段 | 世界坐标（米） | 输出格号 | 缺测格数 | 强度显示码 |
|---|---|---|---|---:|---|
| A | 3 × 2，XYZ、强度、RGB | (10 − y, x − 2, z + 0.5) | 1、2、4、5 | 2 | 1、65、128、255 |
| B | 2 × 2，XYZ、强度 | (x − 4, 1 − z, y + 2) | 0、2、3 | 1 | 1、128、255 |
| C | 1 × 2，XYZ、强度、RGB | (x, y, z) | 0、1 | 0 | 128、128 |

- A 的本地格 0 和 3 是全零缺测。格 1 的本地点 (2, 10, −0.5) 变换后恰好为 (0, 0, 0)，强度 0 仍有效，原色 (0, 17, 255) 保留。格 2 的 RGB 全零，颜色有效位为 0，显示色为 (160, 160, 160)。
- B 的本地点 (1, 2, 3) 得到 (−3, −2, 4)。缺测格的零强度没有拉低有效范围 [0.25, 0.75]。四字段输出没有 RGB 属性。
- C 使用非零扫描仪位置和旋转站轴，点矩阵为单位矩阵，输出 XYZ 与本地相同。两点均缺色，原始 RGB 保持全零，有效强度均为 0.5。

三站共 **12 个不同的格，9 个有效点，3 个缺测格**。按 6 个文件的实际读取次数，核对 12/12 个站输出、36/36 条有效记录和 12/12 个缺测位置。检查了双精度世界与局部 XYZ、格号、强度和颜色的原值、有效位与显示字段。另用 Python 标准库按手算值独立打包 A、B、C 的预期顶点区（依次 360、186、180 字节），与读取器输出的 SHA-256 对照，3/3 一致。

6/6 份源文件读前读后字节相同。逐站检查文件 SHA-256、路径摘要、站号、网格、计数、位姿和矩阵，并将 PLY 注释解码后与图层来源对象比较。文件摘要与站号随组合变化，故仅对顶点区要求跨文件字节一致。结果 JSON 不含临时路径或其摘要。

## 复跑

Linux CPU，GCC 14.2、C++20、Qt 6.8.2 Core。实际编译用到的 `PtxImport.cpp`、`PtxImport.h` 与 `TextPointRecord.h` 已逐文件对照 RC48 的 `native/src` 树 `c03f5be2c95c0b819c31e88e0b03627edb7e3e76`。从仓库根目录执行，`QTINC` 指向已有 Qt 6 头文件根目录，`QTLIB` 指向可链接 Qt6Core 的库目录，运行环境需能找到对应共享库。

```sh
set -eu
testcase=docs/validation/rc48-ptx-station-2026-12-27
out=$(mktemp -d)
g++ -std=c++20 -Os -g0 -pipe -fPIC -Wall -Wextra -Inative/src \
  -isystem "$QTINC" -isystem "$QTINC/QtCore" "$testcase.cpp" \
  native/src/PtxImport.cpp -L"$QTLIB" -lQt6Core -o "$out/check-ptx"
TMPDIR="$out" "$out/check-ptx" > "$out/actual.json"
cmp "$out/actual.json" "$testcase.json"
```

范围止于读取器返回的图层元数据和临时 PLY。未测试界面操作、工程保存或重开、用户另存、真实扫描、其他 PTX 方言、Windows、GPU、训练或测量精度。历史界面和平台限制仍保留。
