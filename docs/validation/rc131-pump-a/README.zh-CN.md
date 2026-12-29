# RC131 · Pump A 球坐标与稀疏网格核对

[RC124 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/aed8048e76e632483f119acbf96932a7128de1c3) 的原生 E57 读取器从四份公开样本中各保留 **155,201 个有效点**。稀疏文件省略的 **215,329 格** 与完整网格的无效位置逐格吻合。两轮结果一致，未发现产品缺陷，应用及测试断言均未修改。

[汇总数字与摘要](./receipt.json) · [核对脚本](./verify.py) · [原生探针](./pump_a.cpp) · [构建入口](./CMakeLists.txt)

## 来源与边界

Pump A © Copyright 2008, Carnahan-Proctor and Cross, Inc. [E57 工作组样本第 2 至 4 节及第 17 节](https://e57-3d-imgfmt.sourceforge.net/data.html)允许测试、复制和改格式，非纯二进制副本需保留版权声明，数据按现状提供且无担保。复跑请在私有目录保留来源与上述署名。只下载了以下四个工作组链接的文件，下载前记录 SourceForge 公布的 SHA-256，下载后逐一验证。版本号采用示例页标注，文件头均为 E57 1.0。

| 官方文件 | 版本 | 字节数 | 原记录 | 状态 2 | 有效点 |
|---|---|---:|---:|---:|---:|
| [pumpACartesian.e57](https://sourceforge.net/projects/e57-3d-imgfmt/files/E57Example-data/pumpACartesian.e57/download) | V2 | 5,261,312 | 370,530 | 215,329 | 155,201 |
| [pumpASpherical.e57](https://sourceforge.net/projects/e57-3d-imgfmt/files/E57Example-data/pumpASpherical.e57/download) | V2 | 5,168,128 | 370,530 | 215,329 | 155,201 |
| [pumpARowColumnIndex.e57](https://sourceforge.net/projects/e57-3d-imgfmt/files/E57Example-data/pumpARowColumnIndex.e57/download) | V1 | 6,192,128 | 370,530 | 215,329 | 155,201 |
| [pumpARowColumnIndexNoInvalidPoints.e57](https://sourceforge.net/projects/e57-3d-imgfmt/files/E57Example-data/pumpARowColumnIndexNoInvalidPoints.e57/download) | V1 | 2,596,864 | 155,201 | 0 | 155,201 |

四个文件的文件 GUID 各异，扫描 GUID 相同。均无显式位姿或坐标参考系，原生记录保持 `poseProvided=false` 和单位变换。实际样本无法检验非单位位姿。没有推断地理坐标、拟合变换或使用 ICP。本仓库未附原件、点坐标、裁剪边界或场景图像。

## 如何验证

1. **各文件内部**　调用 [readE57Stations](../../../native/src/E57Import.cpp)。核对程序另行读取 E57 分页 XML 和未缩放整数流，逐文件按原有有效记录顺序比较工作 PLY。两条路径共享 libE57Format 3.5.0 底层解码器及默认校验。参考计算独立处理字段比例、有效性和球坐标。四个文件均逐点核对位置、原始和显示 RGB、强度、有效标志、显示码及站点身份。强度以原始整数乘 1/32767。没有状态 1，也没有有效黑色或零强度实测样本。
2. **球坐标**　距离步长 10⁻⁶ m，方位角和仰角步长 10⁻⁶ rad。方位角从 +X 向 +Y，仰角从水平面向 +Z。用两次复数旋转求 XYZ，再用 `hypot` 和 `atan2` 反算并处理方位角周期。此环境下全部 155,201 个球坐标点的正算结果与工作 PLY 逐分量差为 0。距离、方位角、仰角的反算最大绝对差分别为 1.78 × 10⁻¹⁵ m、4.45 × 10⁻¹⁶ rad、2.23 × 10⁻¹⁶ rad 以内。
3. **有索引的两份文件**　用 `columnIndex × 1074 + rowIndex` 核对 345 列、1,074 行。先验证范围、唯一性和省略集合，再按格号比较。所有有效格子的 XYZ、强度和 RGB 原始整数一致，另观察到有效记录顺序相同。工作 PLY 保存有效点和站点信息，不保留完整行列网格。需要恢复无回波位置时请保留 E57 原件。
4. **无逐点索引的两份文件**　网格上下界不能替代逐点索引。仅对原始强度和 RGB 四元组在所有文件中都只出现一次的 **131,374** 条记录作跨文件核对，并要求两个有索引版本的格号相同，直角坐标原始整数也一致。剩余 **23,827** 个有效点只做文件内核验及有索引配对，不用点序推断四方身份。这里的唯一键只对这组文件成立，无法认证物理回波身份。

对上述 131,374 对，直角坐标与球坐标独立换算结果的欧氏距离中位数、P95、最大值依次约为 1.132、2.157、3.663 × 10⁻⁶ m。按每轴、距离及两个角度各留一个存储步长，弧长上界给出文件差异参考值 `(√3 + 1 + 2r) × 10⁻⁶ + 10⁻¹² m`，其中 r 取以米计的距离数值。全部落在此范围，按键顺序循环错开一条后为 0/131,374。该对照描述两份源文件的差异，不能用于推断测量精度。

## 裁剪、导出和重开

本次环境中原 RC124 桌面二进制不可用。隔离探针重新链接 [裁剪命令及其子进程](../../../native/src/SourceCropProcess.cpp)、[PLY 输出](../../../native/src/SourceCropPly.cpp) 和 [WorkspaceDocument](../../../native/src/WorkspaceDocument.cpp)。从球坐标样本的工作 PLY 按 X 低端约 1% 的闭盒导出 **1,553 点**，退出 0。已核实源摘要、逐行字节、顺序、计数和站点元数据。相同目录重试退出 2，原导出和清单未变。另存新 `.gsw` 并用新文档重开，图层 ID、站点、嵌入 PLY 字节、包摘要均符合预期。四份原件的大小、修改时间与 SHA-256 均未变。未测试写回 E57。

## Linux CPU 复跑

核验 114 个固定源码及构建文件，使用 [RC86](../rc86-e57-compatibility-2026-12-28.json) 和 [RC96](../rc96-rc94-build-and-cli-2026-12-28.json) 记录的包摘要核对八个 Debian 归档及官方编解码器来源。仅在新目录解包编译。原有 [E57FieldTests](../../../native/tests/E57FieldTests.cpp) 在独立 CTest 中 **1/1 通过**，补测了球坐标加非零平移、有效零强度与无效强度、失败清理。未构建整套桌面应用，未测 GUI、Windows、GPU、真实训练或其他设备。

以下命令在该分支根目录执行。设置 `SDK` 指向匹配的 Qt 6.8.2 开发包和 Xerces-C 3.2.4 的 usr 前缀，`E57` 指向解开的官方 3.5.0 源码，`QA` 为私有空目录，`DATA` 含表中四份文件，文件名首字母为小写 p。需要 Linux x86-64、CMake、C++20、Python 3.11+ 与 NumPy。工作 PLY 合计约 38.5 MB，脚本用临时目录，标准输出只有汇总 JSON。

```bash
set -eu
umask 077
q=docs/validation/rc131-pump-a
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
