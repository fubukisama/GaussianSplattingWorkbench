# SPZ · 局部坐标与地理配准 / 座標軸と地理参照 / Local axes and georeferencing

**RC149 · [固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/1b24d69e60ddc593627b1ff943387966ba1912d8) · RC151 兼容性实测**

## 中文

**场地或 BIM 交接时，请保留原始 SPZ 和独立的坐标资料。** Workbench 可以读取本次验证的普通 v3、v4。带地理配准、存储轴向或同时带两种扩展的 v4 都会被拒绝。三类文件显示相同的“不受支持的扩展或标志”提示，仅凭提示无法确定具体扩展。

- 普通 SPZ 默认按右、上、后（RUB）存储。工作 PLY 使用右、下、前（RDF）。本地坐标按 `(x, −y, −z)` 转换。这个变换没有确定米制比例、坐标参考系或高程基准。
- 出现上述提示时停止导入。不要删标签、清标志位或凭外观对齐。请提供方在支持扩展的软件中核对存储轴、局部到地心的变换、坐标参考系、坐标历元以及场地或 BIM 基准。需要本地预览时，另取有明确坐标约定的局部副本，并单独保存经核对的配准记录。局部副本不能证明放样位置或测量精度。

## 日本語

**現場座標や BIM の受け渡しでは、元の SPZ と座標資料を保管してください。** 今回の標準 v3・v4 は読み込めました。地理参照、格納座標軸、または両方の拡張を持つ v4 は拒否されます。共通の「未対応の拡張またはフラグ」という表示だけでは拡張の種類を特定できません。

標準 SPZ の右・上・後（RUB）から作業用 PLY の右・下・前（RDF）へは `(x, −y, −z)` と変換します。この変換だけでは縮尺、座標参照系、高さの基準は確定しません。拒否されたらタグやフラグを消さず、提供元に対応ソフトで格納軸、地心座標への変換、座標参照系、座標元期、現場や BIM の基準を確認してもらってください。表示用のローカルコピーと確認済みの地理参照記録は別々に保管します。表示結果だけで位置や測量精度は保証できません。

## English

**Keep the original SPZ and independent survey records for site or BIM handoff.** Standard v3 and v4 controls imported. Workbench refused v4 with a georeference, a storage-axis declaration or both. Its shared “unsupported extensions or flags” message cannot identify which record is present.

The default right/up/back (RUB) frame maps to right/down/forward (RDF) in the working PLY as `(x, −y, −z)`. This establishes neither metric scale nor a coordinate reference system or height datum. On refusal, leave the tags and flags intact. Have the provider verify storage axes, the transformation to geocentric coordinates, CRS, coordinate epoch and site or BIM datum with an extension-aware tool. Keep a documented local preview copy separate from validated placement records. A preview alone cannot establish surveyed position or accuracy.

## RC151 · 可复核结果

[写入器](validation/rc151-spz-georeference-2026-12-29-writer.cpp) · [导入适配器](validation/rc151-spz-georeference-2026-12-29-reader.cpp) · [检查脚本](validation/rc151-spz-georeference-2026-12-29.py) · [全部样本、摘要与逐次结果](validation/rc151-spz-georeference-2026-12-29.json)

[Niantic PR 105](https://github.com/nianticlabs/spz/pull/105) 于 2026-11-02 合入，GitHub 报告合并提交 [83980b75](https://github.com/nianticlabs/spz/commit/83980b75bc008dda571fd2f98fed36fac6c6052e) 签名验证通过。按[扩展规范](https://github.com/nianticlabs/spz/blob/83980b75bc008dda571fd2f98fed36fac6c6052e/extensions/README.md)、[官方编解码](https://github.com/nianticlabs/spz/blob/83980b75bc008dda571fd2f98fed36fac6c6052e/src/cc/load-spz.cc)、[轴向记录](https://github.com/nianticlabs/spz/blob/83980b75bc008dda571fd2f98fed36fac6c6052e/extensions/cc/coordinate-system-adobe.cc)及[地理配准记录](https://github.com/nianticlabs/spz/blob/83980b75bc008dda571fd2f98fed36fac6c6052e/extensions/cc/georeference-niantic.cc)核对。独立程序用该提交的原版库开启扩展，实际调用 `saveSpz`、`loadSpzPacked` 和 `loadSpz`。五个合成文件都能按 RUB 和 RDF 读回预期局部坐标，没有跳过扩展。未把此库链接进 Workbench。

| 合成文件 | 存储轴 | 地理配准 | 字节 | Workbench 核心 |
|---|---|---|---:|---|
| standard3.spz | 默认 RUB | 无 | 101 | 导入并重开 |
| standard4.spz | 默认 RUB | 无 | 256 | 导入并重开 |
| geo4.spz | 默认 RUB | 有 | 349 | 拒绝 |
| axis4.spz | 显式 RDF | 无 | 281 | 拒绝 |
| combined4.spz | 显式 RDF | 有 | 374 | 拒绝 |

五个文件来自相同的三个非对称局部高斯，SH 一阶，开启抗锯齿。脚本直接检查头、目录偏移和逐条扩展载荷。v4 两组对照中，仅增添地理配准的文件与各自对照从目录起至文件末尾逐字节相同。改变存储轴后这些字节不同。全程未剥离扩展或将改写的文件交给导入器。

**两个变换需要分开处理。** `SPZ_ADOBE_coordinate_system`（`0xADBE0003`）说明存储轴向，官方库按读取请求转换一次。`SPZ_NIANTIC_georeference`（`0x4E530001`）以局部 RUB 为输入，与存储轴无关。官方读取器返回局部数据和元数据，不自动执行世界变换。

本例单独按双精度计算 `origin + scale × (q p_RUB q⁻¹)`。合成目标为 EPSG:9988（ITRF2020 地心 XYZ，米），坐标历元 2026.5。原点 `(4194304.03125, −3145728.0625, 3620000.125)`，尺度 1.125 米/局部单位，主动 Hamilton 旋转 xyzw 为 `(0.5, 0.5, 0.5, 0.5)`，对应 `(z, x, y)`。第一点 RUB `(1.25, −2.5, 3.75)` 的手算结果为 `(4194308.25, −3145726.65625, 3619997.3125)` 米。这里只校对声明和算式，未查询 CRS 注册表、投影到工程坐标或检验实地定位。

### 实际入口与保护范围

- [桌面入口](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1b24d69e60ddc593627b1ff943387966ba1912d8/native/src/MainWindow.cpp#L4025-L4072)在临时目录中调用 [importSpzToPly](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1b24d69e60ddc593627b1ff943387966ba1912d8/native/src/SpzIO.cpp#L244-L271)。本轮用 QCoreApplication 直接调用相同函数，成功后用 `PlyPointCloudLoader::load` 重开。应用菜单和窗口未执行。
- [现有检查](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1b24d69e60ddc593627b1ff943387966ba1912d8/native/src/SpzIO.cpp#L86-L101)只放行抗锯齿标志。普通样本的 flags 为 1，带扩展的为 3。后者在进入内置解码器、打开目标之前拒绝，最后收到的进度为 0。未改变[内置编解码器](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1b24d69e60ddc593627b1ff943387966ba1912d8/native/third_party/spz/README.gsw.md)、原生源码或训练逻辑。
- **22/22 次符合预期。** 适配器退出 0 共 4 次（两次普通导入、两次取消后原目标重试），均重开 3 个 3D 高斯。RDF 坐标逐点一致、23 个浮点字段均有限，四份 PLY 的 SHA-256 均为 `06ebd83651ebb36f813e8e891e01db33a55988f76f597ac9c156092c831c9e53`。
- 退出 2 共 14 次。三种扩展组合 × 三种实际 QM 语言共 9 次核对完整提示并确认无新结果。另 3 次已有合法 PLY 保持原样，2 次普通文件同源同目标被拒。退出 3 共 4 次，两版本各在进度 99 分别对新目标和原有目标取消。对照了输入和旧目标的 SHA-256、修改时间、文件标识及目录内容，没有残留半成品。测试未覆盖成功写入一个无关的已有目标，也不承诺任意磁盘故障下的结果。这些退出码属于测试适配器。
- [RC104 历史验证](validation/rc104-gaussian-spz-roundtrip-2026-12-28.zh-CN.md)覆盖普通 v3/v4 的三个质量档和 SH 0、1、4，18 组往返、13 组保护和 13 次重试。[既有单元测试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1b24d69e60ddc593627b1ff943387966ba1912d8/native/tests/ModelExportTests.cpp#L2280-L2297)也有手改标志位的拒绝用例。本次新增官方写出的实际扩展文件，未重跑或累计旧分母。

### Linux CPU 复跑

GCC 14.2.0、Qt 6.8.2、zlib 1.3.1、Zstandard 1.5.7、Python 3.12.16。实测使用现有 CMake/Ninja 的 `gsw_model_export_tests` 产物，重新编译 RC149 的 `SpzIO.cpp` 和适配器。复用源文件一致的其他对象、内置库、RC146 对应的点云库和三语 QM。静态翻译校验通过，2987 条界面消息、3125 个目录项。

在新的空目录使用 Bash。将 `U` 设为以上固定 Niantic 源码目录，按 JSON 记录核对编译输入。将 `N`、`D` 分别设为本候选的 `native` 和 `docs/validation` 绝对目录，`B` 为已构建该原生树的测试目标与翻译的构建目录，`SDK` 为对应 Debian Qt 前缀。默认在 `B` 中取点云库，增量构建可用 `LAS` 明确指定同源静态库。只使用核实过的构建输入。脚本在新临时目录生成合成文件，不接受现场模型路径。

```bash
set -eu
Q="$SDK/include/x86_64-linux-gnu/qt6"
L="$SDK/lib/x86_64-linux-gnu"
export LD_LIBRARY_PATH="$L"
F="$D/rc151-spz-georeference-2026-12-29"
c++ -std=c++20 -pthread -DSPZ_BUILD_EXTENSIONS \
  -I"$U/src/cc" -I"$U/extensions/cc" "$F-writer.cpp" "$U"/src/cc/*.cc \
  "$U"/extensions/cc/*.cc -lz -lzstd -o writer
objects=()
for obj in "$B"/CMakeFiles/gsw_model_export_tests.dir/src/*.cpp.o; do
  [[ "$obj" == */SpzIO.cpp.o ]] || objects+=("$obj")
done
c++ -std=c++20 -DGSW_NATIVE_LAS -DQT_CORE_LIB -DQT_GUI_LIB -DQT_NO_DEBUG \
  -I"$N/src" -I"$N/third_party/spz/src/cc" -isystem "$Q" -isystem "$Q/QtCore" \
  -isystem "$Q/QtGui" -isystem "$SDK/include" -isystem "$L/qt6/mkspecs/linux-g++" \
  "$F-reader.cpp" "$N/src/SpzIO.cpp" "${objects[@]}" -L"$B" -L"$L" -Wl,-rpath-link,"$L" \
  -lQt6Gui -lgsw_spz -lgsw_resource_budget -lgsw_runtime_components \
  "${LAS:-$B/libgsw_las_points.a}" -lgsw_quality_mip_contract -lGL -lz \
  /usr/lib/x86_64-linux-gnu/libzstd.a -lgsw_laszip -lQt6Core -o reader
python3 -B "$F.py" ./writer ./reader "$B/i18n" "$N/i18n/catalog.json"
```

另在空目录按上述步骤复编两个适配器，脚本输出与首轮 JSON 逐字节相同。此复跑未重复计入分母。最后一条命令打印 JSON，可与记录中的 `results` 比较。压缩库、工具链或构建路径变化时，文件及程序摘要可能不同。此次没有完整重编桌面应用，未验真实工程、仪器精度、第三方 BIM 软件、Windows、硬件 GPU、训练或安装。
