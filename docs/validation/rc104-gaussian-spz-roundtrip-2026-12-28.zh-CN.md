# RC104 · Gaussian PLY 与 SPZ 交付往返

[RC102 固定源](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/127964c774da5c9cc32c5868cc17e24d1e3450bd) · [原生探针](rc104-gaussian-spz-roundtrip-2026-12-28.cpp) · [合成输入与独立解码](rc104-gaussian-spz-roundtrip-2026-12-28.py) · [逐例结果、版本与 SHA-256](rc104-gaussian-spz-roundtrip-2026-12-28.json)

**18/18 组往返、13/13 组保护及 13/13 次合法重试通过。** 此处验证 Linux CPU 文件交换。SPZ 有损，应保留原始 PLY 和原有训练资料。未发现需要修改产品的缺陷。

## 实际入口与核对方法

复核 [RC96 构建](rc96-rc94-build-and-cli-2026-12-28.zh-CN.md)对应的 1047 个原生文件，RC102 的 `native` 树仍为 `9ed17db1a4f10236122407cbef4b2d24047bb999`。复用其 `gsw_model_export_tests` 产品对象和 `libgsw_spz.a`，只编译了无窗口探针。调用 `exportModelFile(Spz)`、`importSpzToPly`，随后用 `PlyPointCloudLoader::load` 重开。项目[内置编解码器](../../native/third_party/spz/README.gsw.md)以 Niantic SPZ `affd0ecea7fbb4c265ee119475af7ee5b2997482` 为基础，包含项目修订。实际子树为 `eff40b5ebdd5af3cb4e3fa51d09e973c62987b1f`。

- 自制 1、4、7 点的二进制小端浮点 3DGS PLY，SH 最高阶分别为 0、1、4。各跑 v3 和 v4 的紧凑、平衡、高质量模式，保留原阶数。共检查 72 个点实例。7 点样本覆盖全部 24 个非 DC 基函数的 RGB 系数，包含非平凡旋转、边界坐标和抗锯齿标记。
- Python 用 gzip 解开 v3，用 Zstandard 命令对 v4 的独立数据流逐一解压。自行解析文件头、长度、顺序、定点坐标、尺度、颜色、透明度、四元数和 SH，不调用项目的 SPZ 解码函数作预期值。逐点对照源文件和工作 PLY。相同输入与档位下，两版本的工作 PLY 有 9/9 对逐字节一致。
- RDF 到 RUB 的点坐标取 `(x,−y,−z)`。压缩旋转按 xyzw 读出最大分量位置，复原后换回 PLY 的 wxyz，以等价的正负四元数计算夹角。实 SH 用方位角反号、z 反号独立推出符号 `(−1)^(l+|m|+[m<0])`。同时检查 PLY 按颜色分组与 SPZ 按系数交错的顺序，避免双向同错互相抵消。

## 相对源文件的最大绝对误差

| 项 | 本组合成结果 | 判定 |
|---|---:|---|
| 单轴位置 | 0.0001220703125 源单位 | 12 位小数，至多 1/8192。无单位推断 |
| 对数尺度 | 0.02899981 | 至多 1/32 |
| 旋转 | 0.098273° | 本探针限 0.30° |
| DC 系数 | 0.01252300 | 半个量化间隔及浮点余量 |
| 透明度概率 | 0.001960814 | 半个 8 位间隔及浮点余量 |

| 档位 | 一阶 SH | 二至四阶 SH |
|---|---:|---:|
| 紧凑 | 0.060000 | 0.118000 |
| 平衡（默认） | 0.029000 | 0.066000 |
| 高质量 | 0.003313 | 0.003875 |

SH 另逐项核对实际整数桶。原始 opacity 为 logit，比较时先做 sigmoid。输入 ±12 在本组量化为端点，工作 PLY 使用有限的 ±20，无法据此找回原 logit。这些最大值只描述本次样本。默认平衡档 7 点源文件为 4585 字节，v3 为 232 字节，v4 为 393 字节，不外推到大模型。

## 失败保护和复跑

两版本各拒绝截短一字节和 7 点误报 8 点，另拒绝导入及导出同源同目标、合法两轴 surfel、截短 PLY、缺一个 SH 字段，共 9 组。两轴样本先由原生读入确认是 surfel。另有 4 组在导入或导出进度 99 时取消。每组核对输入、先前目标及目录内容不变，再保留两份原件、放入合法样本并在同一目标名重试。重试结果均与相同配置对照一致。探针退出 2 为拒绝，3 为取消。首版脚本曾把编解码日志当作点数，改为读取末行后在全新目录完整重跑。

复跑需同配置的可信 Linux Ninja 测试构建、Qt 6.8.2 SDK、GCC 14.2、zlib 1.3.1、Zstandard 1.5.7 库和命令、Python 3.12。本次使用 AMD64 Debian 13，以下在全新空目录执行。预先设置绝对路径 `N` 为源码的 native 目录，`B` 为已构建 gsw_model_export_tests 的目录，`SDK` 为对应 SDK 的 usr 前缀。不要使用 Python 的 -O 模式。

```sh
set -eu
Q="$SDK/include/x86_64-linux-gnu/qt6"
L="$SDK/lib/x86_64-linux-gnu"
export LD_LIBRARY_PATH="$L"
cp "$N/../docs/validation/rc104-gaussian-spz-roundtrip-2026-12-28.cpp" probe.cpp
c++ -std=c++20 -DGSW_NATIVE_LAS -DQT_CORE_LIB -DQT_GUI_LIB -DQT_NO_DEBUG -I"$N/src" -isystem "$Q" -isystem "$Q/QtCore" -isystem "$Q/QtGui" -isystem "$SDK/include" -isystem "$L/qt6/mkspecs/linux-g++" -o rc104-spz probe.cpp "$B"/CMakeFiles/gsw_model_export_tests.dir/src/*.cpp.o -L"$B" -L"$L" -Wl,-rpath-link,"$L" -lQt6Gui -lgsw_spz -lgsw_resource_budget -lgsw_runtime_components -lgsw_las_points -lgsw_quality_mip_contract -lGL -lz /usr/lib/x86_64-linux-gnu/libzstd.a -lgsw_laszip -lQt6Core
"$B/gsw_model_export_tests" spzRoundTripAndDegreeOptions spzDegreeFourMatchesCartesianBasis
python3 -B "$N/../docs/validation/rc104-gaussian-spz-roundtrip-2026-12-28.py" ./rc104-spz '新規 试样'
```

附带实跑上述原生方法 2/2，不计初始化和清理。RC96 的真实模型方法 `spzRealModelWhenRequested` 当时跳过，本次仍未验。界面项 `native_spz_interchange` 当时未选，本轮未运行。未测试 v1/v2、第三方查看器、工程重开、完整 GUI、Windows、GPU、真实模型、训练或安装。
