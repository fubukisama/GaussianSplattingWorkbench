# RC134 · E57 多回波导入和裁剪

[RC130 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/337cddf2795a4b793a6f5712634675c8078d00fc) 将同一格的三次观测分别保留。**要追溯网格、回波序号或扩展字段，请保留原始 E57。** 工作 PLY 有站点记录和逐点属性，缺少 `rowIndex`、`columnIndex`、`returnIndex`、`returnCount`。裁剪或重新排序后，不能靠每三行一组还原回波。

[实测数据与 SHA-256](./receipt.json) · [逐位核对脚本](./verify.py) · [原生入口](./pump_a.cpp) · [构建文件](./CMakeLists.txt)

## 实测结果

三份文件共 **776,005 / 776,005** 条记录按原顺序进入工作 PLY。逐条核对 XYZ、强度、RGB、显示码、有效标志及站点身份，坐标分量和强度的最大绝对差均为 0。三份文件均未声明位姿或坐标参考系，所有坐标状态均为有效。本次没有相同 XYZ、纯黑或零强度的实测行。

| 工作组 V1 原件 | 字节 | 保留行数 | 核查重点 |
|---|---:|---:|---|
| [§5 三回波](https://sourceforge.net/projects/e57-3d-imgfmt/files/E57Example-data/pumpARowColumnIndex3ReturnIndex.e57/download) | 8,131,584 | 465,603 | 155,201 格，每格的回波数均为 3，序号 0、1、2 各一次 |
| [§8 参考影像](https://sourceforge.net/projects/e57-3d-imgfmt/files/E57Example-data/pumpAVisualReferenceImage.e57/download) | 4,110,336 | 155,201 | 确认一个 JPEG 数据块声明，未提取或显示影像 |
| [§9 扩展字段](https://sourceforge.net/projects/e57-3d-imgfmt/files/E57Example-data/pumpARowColumnIndexWithExtensions.e57/download) | 3,067,904 | 155,201 | 三个扩展点字段分别插在 Z、强度和有效性字段之前，各有 256 个不同值，标准属性无错位 |

[工作组样本与许可](https://e57-3d-imgfmt.sourceforge.net/data.html) 第 5、8、9、17 节。Pump A © Copyright 2008, Carnahan-Proctor and Cross, Inc. 允许测试、复制及改格式，非纯二进制副本须保留版权声明，数据按现状提供且无担保。下载后逐一核对发布方 SHA-256，仓库仅含脚本和汇总信息。

**样本说明有一处差异。** 第 5 节从已有扫描生成额外回波，网页称每次偏移 20 cm。按每格原始回波序号求欧氏间距，0→1 与 1→2 的中位数均约 10 cm，0→2 约 20 cm。导入忠实保留文件值。该样本不能用于判断仪器多回波性能或测量精度。

## 如何排除错配

1. 在固定摘要下，Python 直接读 E57 文件页、XML 和 279 个数据包，按原型顺序拆解各列整数位流。全部 **9,156,859** 个整数与 libE57Format 的未缩放读取一致。独立解码限这三份样本的布局，校验和仍由官方库检查。
2. 按每份文件内部行列和回波序号验证唯一性及完整性，再按源记录顺序与[原生导入](../../../native/src/E57Import.cpp)的输出比较。同格三条 RGB 和强度相同，负对照在格内轮换序号后 XYZ 匹配 **0 / 465,603**，能识别只看总数和颜色会漏掉的错配。
3. 三份文件的扫描 GUID 和文件 GUID 均各不相同。只比较同名网格键上的数字。§5 序号 0 与 §8 的 155,201 组 XYZ、强度、RGB 整数完全一致。§8 与 §9 的原始 XYZ 在 6,112 格有差别，单分量最多 2 个存储刻度，每刻度 10⁻⁶ m。强度和 RGB 一致。未做配准，也未据此认定同一物理点。
4. 通过[原生裁剪命令和子进程](../../../native/src/SourceCropProcess.cpp)对 §5 工作 PLY 做闭盒选择，保留 **4,657** 行。按核对脚本掌握的原始对应关系，序号 0、1、2 各有 914、1,530、2,213 行。共有 683 格只留一条、616 格留两条、914 格保留完整三条。裁剪体逐字节符合预期顺序，清单源摘要、站点与有效计数正确。首次退出 0，同目录重试退出 2，已导出文件未改。经 [WorkspaceDocument](../../../native/src/WorkspaceDocument.cpp) 保存新 `.gsw`，新建文档重开后图层 ID、站点及内嵌 PLY 摘要一致。三份 E57 原件大小、修改时间和摘要不变。

按[扫描站说明](../../E57_STATIONS.md)及[源点云裁剪约定](../../SOURCE_CLOUD_CROP.md)，裁剪保留工作 PLY 已有属性。第 9 节要求读者忽略额外扩展。核对了工作 PLY 的 13 个属性及站点记录，均不包含扫描网格、回波、扩展或参考图片。未发现违背现有约定的行为，未修改产品。没有测试 E57 写回、完整桌面界面、Windows、GPU 或训练。

## Linux CPU 复跑

比对 RC130 的 114 个源码和构建相关文件，复用隔离的 Qt 6.8.2、Xerces-C 3.2.4 和 libE57Format 3.5.0，核对 [RC86](../rc86-e57-compatibility-2026-12-28.json) 与 [RC96](../rc96-rc94-build-and-cli-2026-12-28.json) 留存的依赖摘要。重新编译原生入口及 [E57FieldTests](../../../native/tests/E57FieldTests.cpp)，独立 CTest **1/1** 通过，含零强度与缺测、球坐标和失败清理。仅构建无窗口验证目标。

在本分支根目录执行。设置 `SDK` 指向匹配开发包的 usr 前缀，`E57` 指向官方 3.5.0 源码，`QA` 为私有空目录，`DATA` 含上表三份文件，按 [receipt.json](./receipt.json) 中的原名保存，首字母为小写 p。需 Linux x86-64、CMake、C++20、Python 3.11+ 与 NumPy。工作 PLY 合计约 48.1 MB，脚本使用私有临时目录，仅输出汇总 JSON。

```bash
set -eu
umask 077
q=docs/validation/rc134-pump-returns
lib="$SDK/lib/x86_64-linux-gnu"
export PATH="$SDK/bin:$PATH" LD_LIBRARY_PATH="$lib" TMPDIR="$QA"
cmake -S "$E57" -B "$QA/codec" -DCMAKE_BUILD_TYPE=Release \
  -DE57_BUILD_SHARED=OFF -DE57_BUILD_TEST=OFF -DE57_RELEASE_LTO=OFF -DE57_VALIDATION_LEVEL=1 \
  "-DXercesC_INCLUDE_DIR=$SDK/include" "-DXercesC_LIBRARY=$lib/libxerces-c.so"
cmake --build "$QA/codec" --parallel 4 --target E57Format
cmake -S "$q" -B "$QA/core" "-DGSW_NATIVE=$PWD/native" \
  "-DQT_HEADERS=$SDK/include/x86_64-linux-gnu/qt6" "-DQT_MOC=$SDK/lib/qt6/libexec/moc" \
  -DQT_CORE=/usr/lib/x86_64-linux-gnu/libQt6Core.so.6 -DQT_GUI=/usr/lib/x86_64-linux-gnu/libQt6Gui.so.6 \
  "-DCODEC_HEADERS=$E57/include" "-DCODEC_BUILD=$QA/codec" "-DXERCES_LIB=$lib/libxerces-c.so"
cmake --build "$QA/core" --parallel 4 --target pump_fields pump_a
ctest --test-dir "$QA/core" -V -R '^e57_station_fields$'
OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 python3 -I -B "$q/verify.py" --data "$DATA" --probe "$QA/core/pump_a"
```
