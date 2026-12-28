# RC70 Linux 无窗口构建验收 · 2026-12-28

[冻结源码 ebd1117dbcb4150c50a557a4e4d502e2efc693bb](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/ebd1117dbcb4150c50a557a4e4d502e2efc693bb)  
Git tree `e80f31984ea75d3ef50a64abb93e7d3272929786`

**桌面完整构建仍待验收。** 当前环境缺少 CMake、CTest、E57Format 和部分 Qt 开发依赖。[正式入口](../../native/CMakeLists.txt) 要求 CMake 3.24+、Qt 6.8+、LinguistTools、E57Format 3.2+ 及其他组件。未进入配置或桌面链接阶段，未生成 GaussianSceneWorkbench 可执行文件。**CTest 未运行，PASS、FAIL、SKIP 均无统计值。**

## 实际完成的范围

- Debian 13 x86-64，GCC/G++ 14.2.0，GNU Make 4.4.1，pkg-config 1.8.1。开始时工作盘可用约 19 GiB，系统报告总内存 9.7 GiB、可用约 8.9 GiB。未检测到 Ninja。zlib 1.3.1 和 zstd 1.5.7 可用。
- 已有 QtCore、QtGui 头文件、运行库及 moc 6.8.2。系统有 GL 和 Qt OpenGL 运行库，未找到 GL/gl.h、可用的 Qt6 CMake 开发配置、Qt6Concurrent 或 Qt6Test 运行库。未安装任何组件。
- Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。满足[检查依赖](../../scripts/requirements-native-checks.txt)中这两个包的最低版本。未找到[3DGS](../../scripts/requirements-native-3dgs.txt) 与 [2DGS](../../scripts/requirements-native-2dgs.txt) 分别锁定的 NumPy 1.24.4、1.26.4，未验这两套训练环境。
- 从空输出目录直接编译，未复用旧目标文件。分批校验并在结束时复核 129 个分批暂存的仓库文件，Git blob 与冻结树一致。含 21 个产品 C++ 单元、11 个仓库测试或探针 C++ 单元及 miniz.c。另编译 WorkspaceDocument 的 moc 生成文件和下附临时驱动。未改变产品、构建参数文件、测试、阈值或历史记录。
- 手动选取 C++20、`-O2 -fPIC -ffunction-sections -fdata-sections`，C 文件使用 gcc 及相同优化和分段选项。用 ar 生成项目 ZIP、工程包、文本点、运行组件、资源预算、质量契约 6 个静态库。首批 31 个编译单元、6 库和 10 个程序以最多 3 路编译、顺序归档和链接，用时 58.847 秒。PLY 探针另编译 3.848 秒、链接 0.334 秒。WorkspaceDocument 与 moc 用时 12.793 秒，临时工程驱动编译链接用时 5.500 秒。时间仅对应本轮分段构建。
- 9 个仓库测试程序直接执行，**9 通过、0 失败、0 跳过**。按程序计数，表内检查数不合并。另有两个仓库探针和一个临时工程驱动。3 个探针或驱动启用链接器 `--gc-sections`，只验证可达路径。运行组件测试程序自身已编译执行，CMake 附带依赖 `gsw_runtime_component_launch_compile` 涉及主窗口等模块，未构建。
- 编译日志有两条警告。[PortableProject.cpp 第 839 行](../../native/src/PortableProject.cpp#L839) 使用 Qt 已弃用的时间重载。[SceneDisplayMappingTests.cpp 第 35 行](../../native/tests/SceneDisplayMappingTests.cpp#L35) 忽略 `observeAndMap` 的返回值。保留原状。

| 可执行文件，均正常退出 | 秒 | 实测内容 |
| --- | ---: | --- |
| `gsw_geometry_product_tests` | 0.0099 | 6 项，几何清单、坐标附件、摘要及空结果 |
| `gsw_training_request_store_tests` | 0.0172 | 10 项，请求重开、相机身份隔离及错误保存保护 |
| `gsw_scene_display_mapping_tests` | 0.0099 | 27 项，显示框架、毫米与厘米、未知单位及摘要 |
| `gsw_model_scale_coordinate_tests` | 0.2022 | 37 项，实际 Python 定尺度、Sim(3)、原件保护和原生坐标回读 |
| `gsw_ptx_tests` | 0.1240 | PTX 站位、空点、颜色、取消、变化与重试 |
| `gsw_text_point_tests` | 0.0305 | CSV / XYZ 映射、缺测、校验、单位与取消 |
| `gsw_rasterizer_pinhole_oracle` | 0.0018 | 3 组 CPU 针孔边界和梯度对照 |
| `gsw_environment_probe_tests` | 1.3007 | 22 项，实际子进程与合成预检回执，含超时 |
| `gsw_runtime_component_environment_tests` | 0.0426 | 25 项，临时运行组件清单和子进程变量传递 |
| `axis-check` | 0.0188 | 12/12，含普通 PLY、2DGS、3DGS 和重名轴拒绝 |
| `delivery-probe` | 0.9528 | 合成 Full Mip 选择、迁移和拒绝，见下文 |
| `package-smoke` | 0.039 | 本次额外链接的双图层工程驱动 |

前 11 项顺序调用共 2.7169 秒，含 Python 包装器与子进程。环境预检使用测试自带的 CPU 回执脚本，未调用实际训练或 GPU。未运行完整 Qt Test 套件、图形或离屏桌面、Windows、真实模型、硬件渲染、安装或发布。无物理精度或整体性能结论。

## 从生成交付到工程重开

1. [交付用例](../../native/tests/verify_full_mip_selection.py) 在新目录调用当前的合成 Full Mip 导出和交付代码，再调用[原生选择探针](../../native/tests/TrainingDeliveryReceiptProbe.cpp)。正确选择 7/7 组含搬移副本的完整结果，拒绝迭代错误 7/7 和附件缺失或错配 26/26。保留原件。合成宽度与模型由测试提供，没有训练、重绑定 Full Mip 定尺度或推断恢复旧结果。
2. 新驱动用 `QCoreApplication`，把三行毫米 CSV 转成工作 PLY，通过 `adoptTextPointCloud` 接入工作区，再加入上一步由 `verifiedTrainingDeliveryPath` 选中的两点 Full Mip 交付模型。原生 `WorkspaceDocument` 保存 .gsw、复制到新文件名并重开。两层 ID、文本点元数据、RGB 与强度有效计数、毫米换算、坐标边界、工作 PLY 摘要均符合预期。交付 PLY 和三个坐标、相机、质量附件逐个摘要相同，加载器保持 Full Mip 标记。
3. 重开副本后在保存中取消，保存失败且给出错误。源 CSV、原包和副本均未变，复核 522 个合成交付文件 SHA-256 一致。两个 .gsw 各 7 个 ZIP 条目，Python `ZipFile.testzip()` 均未报错。本次两包同为 `51b36ba4b528d313df14ec27e0f1942142ac5300ed306942cb6959c0ec437438`，新运行中的标识与时间可不同。

<details><summary>12 个本次 Linux 可执行文件的 SHA-256</summary>

```text
5327b0a99723a61355a32519c54df5f70a65b9745b51c27f95d22ecd2e90511b  axis-check
91ed536931ab009ff2b3d90a6afa68f17fa5e77e8547b7673f58597ec3d175a0  delivery-probe
2388aba7a73a931f732d71eeabbba15ee9707b2ae4f5a455a91ba221ff8106c7  gsw_environment_probe_tests
b3cac07ad129f125a1fb96d8b2e6eb5bfa923fed904db264f5fd95b6221c7f3f  gsw_geometry_product_tests
d7e100b910956372df0c5d1420176fec1a73b567dd5e24217f6c7b46fb9b9975  gsw_model_scale_coordinate_tests
803d0cd8538fb6d7a3316872b2c64728257727ad1e622cc4245392037f19d64d  gsw_ptx_tests
26158bb3f7b01e7659c16698b8d9f4e1fcd1545bd7a9e6c3d9e76e1b9b7a820c  gsw_rasterizer_pinhole_oracle
56b614cb9ad18f9fdf12548a6ee335045424dccef12de21e8981009d867d8aee  gsw_runtime_component_environment_tests
6f888220683d8b81cca66d66f766b339fdfdb6b838fde3420dd9f3c5bcd68d91  gsw_scene_display_mapping_tests
4c71521408fa3ea25f45c36603d30d0a7c9df1b09849314bd90e5874f2e90a8e  gsw_text_point_tests
036ebc8da513f48f4c53cb810731f18740b9b6dfbd300e493d3a144ba4adab60  gsw_training_request_store_tests
e1e8de9e0dda3033d317643efbde13f2170e3be2408a39426cf7cae8732506f4  package-smoke
```

摘要仅标识本次生成文件，未上传二进制。编译路径、工具链和链接器等变化均可能影响摘要。
</details>

<details><summary>复跑命令与范围</summary>

从冻结源码根目录使用 Bash。预先指定已有 Qt 6 的头文件根目录 `QT_HEADERS`、moc 可执行文件 `QTMOC`，以及在仓库外另存下方 `combined.cpp` 的 `DRIVER`，均用绝对路径。Python 环境须能导入所需检查依赖。选择有空间的临时目录，产物只放在新建子目录。以下为本次分步调用的顺序复跑版，已检查 Bash 语法。实际分批编译和执行结果见上表，未将该整理版计作第二次验收。

```bash
set -eu
root="$PWD"
py=$(command -v python3)
out=$(mktemp -d)
echo "$out"
cd "$out"
mkdir obj bin tmp tmp/preset-test-data tmp/Workspace
export TMPDIR="$out/tmp" TEMP="$out/tmp" TMP="$out/tmp"
export GSW_TEST_ROOT="$out/tmp/preset-test-data" GSW_UNTITLED_ROOT="$out/tmp/Workspace"
export PYTHONDONTWRITEBYTECODE=1 OPENBLAS_NUM_THREADS=1
s="$root/native"
inc=(-I"$s/src" -I"$s/third_party/miniz" -I"$QT_HEADERS" -I"$QT_HEADERS/QtCore" -I"$QT_HEADERS/QtGui")
flags=(-O2 -fPIC -ffunction-sections -fdata-sections)
gcc "${flags[@]}" -c "$s/third_party/miniz/miniz.c" -o obj/miniz.o
"$QTMOC" "${inc[@]}" "$s/src/WorkspaceDocument.h" -o obj/moc_WorkspaceDocument.cpp
for f in "$s"/src/{CameraDatasetInfo,CameraTrajectory,GeometryProductInfo,ImportEnvironmentProbe,MeshCache,ModelExport,PlyPointCloudLoader,PointCloudCache,PortableProject,PtxImport,QualityMipModelContract,RecoveryStore,ResourceBudget,RuntimeComponentEnvironment,SceneCoordinates,ScenePointEdits,TextPointImport,TrainingEnvironmentProbe,TrainingRequestStore,UntitledWorkspaceStorage,WorkspaceDocument}.cpp \
         "$s"/tests/{EnvironmentProbeTests,GeometryProductInfoTests,ModelScaleCoordinateTests,PtxImportTests,RasterizerPinholeOracle,RuntimeComponentEnvironmentTests,SceneDisplayMappingTests,TextPointImportTests,TrainingDeliveryReceiptProbe,TrainingRequestStoreTests,PlyCoordinateAxisProbe}.cpp \
         obj/moc_WorkspaceDocument.cpp; do
  g++ -std=c++20 "${flags[@]}" "${inc[@]}" -c "$f" -o "obj/$(basename "$f" .cpp).o"
done
ar rcs obj/libgsw_project_zip.a obj/miniz.o
ar rcs obj/libgsw_project_package.a obj/PortableProject.o obj/RecoveryStore.o obj/UntitledWorkspaceStorage.o obj/ScenePointEdits.o
ar rcs obj/libgsw_text_points.a obj/PtxImport.o obj/TextPointImport.o
ar rcs obj/libgsw_runtime_components.a obj/RuntimeComponentEnvironment.o
ar rcs obj/libgsw_resource_budget.a obj/ResourceBudget.o
ar rcs obj/libgsw_quality_mip_contract.a obj/QualityMipModelContract.o
g++ obj/GeometryProductInfoTests.o obj/GeometryProductInfo.o obj/SceneCoordinates.o -l:libQt6Gui.so.6 -l:libQt6Core.so.6 -o bin/gsw_geometry_product_tests
g++ obj/TrainingRequestStoreTests.o obj/TrainingRequestStore.o -l:libQt6Core.so.6 -o bin/gsw_training_request_store_tests
g++ obj/SceneDisplayMappingTests.o obj/SceneCoordinates.o -l:libQt6Gui.so.6 -l:libQt6Core.so.6 -o bin/gsw_scene_display_mapping_tests
g++ obj/ModelScaleCoordinateTests.o obj/SceneCoordinates.o -l:libQt6Gui.so.6 -l:libQt6Core.so.6 -o bin/gsw_model_scale_coordinate_tests
g++ obj/PtxImportTests.o obj/libgsw_text_points.a -l:libQt6Core.so.6 -o bin/gsw_ptx_tests
g++ obj/TextPointImportTests.o obj/libgsw_text_points.a -l:libQt6Core.so.6 -o bin/gsw_text_point_tests
g++ obj/RasterizerPinholeOracle.o -o bin/gsw_rasterizer_pinhole_oracle
g++ obj/EnvironmentProbeTests.o obj/ImportEnvironmentProbe.o obj/TrainingEnvironmentProbe.o obj/CameraDatasetInfo.o -l:libQt6Core.so.6 -o bin/gsw_environment_probe_tests
g++ obj/RuntimeComponentEnvironmentTests.o obj/libgsw_runtime_components.a -l:libQt6Core.so.6 -o bin/gsw_runtime_component_environment_tests
g++ -Wl,--gc-sections obj/TrainingDeliveryReceiptProbe.o obj/ModelExport.o obj/CameraTrajectory.o obj/PlyPointCloudLoader.o obj/SceneCoordinates.o obj/libgsw_quality_mip_contract.a -l:libQt6Gui.so.6 -l:libQt6Core.so.6 -o bin/delivery-probe
g++ -Wl,--gc-sections obj/{PlyCoordinateAxisProbe,PlyPointCloudLoader,SceneCoordinates,MeshCache,PointCloudCache}.o obj/libgsw_resource_budget.a obj/libgsw_quality_mip_contract.a -l:libQt6Gui.so.6 -l:libQt6Core.so.6 -o bin/axis-check
g++ -std=c++20 "${flags[@]}" "${inc[@]}" "$DRIVER" \
  obj/{WorkspaceDocument,moc_WorkspaceDocument,ModelExport,CameraTrajectory,PlyPointCloudLoader,SceneCoordinates,PointCloudCache,MeshCache}.o \
  obj/libgsw_{project_package,project_zip,text_points,resource_budget,quality_mip_contract,runtime_components}.a \
  -Wl,--gc-sections -l:libQt6Gui.so.6 -l:libQt6Core.so.6 -o bin/package-smoke
sha256sum bin/*
bin/gsw_geometry_product_tests
bin/gsw_training_request_store_tests
bin/gsw_scene_display_mapping_tests
bin/gsw_model_scale_coordinate_tests "$root" "$py"
bin/gsw_ptx_tests
bin/gsw_text_point_tests
bin/gsw_rasterizer_pinhole_oracle
bin/gsw_environment_probe_tests "$py"
bin/gsw_runtime_component_environment_tests "$py" "$out/tmp/runtime-component-test-data"
bin/axis-check
cd "$root"
"$py" -B -m native.tests.verify_full_mip_selection "$out/bin/delivery-probe" "$out/tmp/mip-rc70"
cd "$out"
find tmp/mip-rc70 -type f -print0 | sort -z | xargs -0 sha256sum > before.sha256
bin/package-smoke "$out/tmp/combined A" "$out/tmp/mip-rc70/auto0"
sha256sum --quiet -c before.sha256
sha256sum "$out/tmp/combined A/"*.gsw
```
</details>

<details><summary>无窗口工程验收驱动 combined.cpp</summary>

测试专用，输入仅限上一步生成的合成目录。该驱动不加入应用或测试构建图。UTF-8、LF 源文件 SHA-256 为 `544f2b6fc528d62be7439355b0e2ebdd77410e3476796c8aef5b5f4e939caa03`。

```cpp
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#include "TextPointImport.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <cstdio>
using namespace gsw;
QByteArray sha(QString path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return {};
  return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex();
}
#define OK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d %s %s\n",__LINE__,#x,qPrintable(error)); return 1; } } while(0)
int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  QString error;
  OK(argc==3);
  const QDir root(app.arguments()[1]);
  OK(!root.exists() && QDir().mkdir(root.path()));
  const auto csv=root.filePath("測量 点云.csv"), wt=root.filePath("建物 A"), pkg=root.filePath("工程 日本.gsw");
  OK(QDir().mkdir(wt));
  const QByteArray data="Z[mm],X[mm],Y[mm],R,G,B,Intensity\n3000,1000,2000,255,0,0,0\n3001,1001,2000,0,255,0,\n3002,1002,2000,0,0,255,12\n";
  QFile f(csv);
  OK(f.open(QIODevice::NewOnly|QIODevice::WriteOnly) && f.write(data)==data.size());
  f.close();
  const auto orig=sha(csv);
  const auto delivery=verifiedTrainingDeliveryPath(app.arguments()[2],64);
  OK(!delivery.isEmpty() && verifiedTrainingDeliveryPath(app.arguments()[2],63).isEmpty());
  QByteArray working;
  QJsonObject meta;
  QStringList ids;
  {
    WorkspaceDocument doc;
    OK(doc.create(wt,&error));
    auto v=textpoints::inspect(csv);
    OK(v.error.isEmpty());
    auto r=textpoints::convert(v,v.suggested,doc.rootPath());
    OK(r.stage && r.error.isEmpty());
    meta=r.metadata;
    OK(meta["sourceSha256"].toString().toLatin1()==orig && meta["pointCount"].toInteger()==3);
    OK(meta["validIntensityCount"].toInteger()==2 && meta["validColorCount"].toInteger()==3);
    OK(doc.adoptTextPointCloud(r.path,meta,true,true,&error));
    r.stage->setAutoRemove(false);
    working=sha(r.path);
    OK(!working.isEmpty() && doc.addScenePath(delivery,&error));
    for (const auto &o:doc.sceneObjects()) ids.append(o.id);
    OK(ids.size()==2 && doc.save(pkg,&error));
  }
  const auto frozen=sha(pkg);
  OK(!frozen.isEmpty());
  const auto moved=root.filePath("移動 副本.gsw");
  OK(QFile::copy(pkg,moved) && sha(moved)==frozen);
  WorkspaceDocument opened;
  OK(opened.load(moved,&error));
  const auto items=opened.sceneObjects();
  OK(items.size()==2 && ids[0]==items[0].id && ids[1]==items[1].id);
  OK(items[0].textCloud==meta && items[0].hasPointIntensity() && sha(items[0].path)==working);
  const auto cloud=PlyPointCloudLoader::load(items[0].path);
  OK(cloud.isValid() && cloud.sourceVertexCount==3 && sceneMetresPerCoordinate(cloud.coordinates).value_or(0)==.001);
  OK(cloud.coordinates.globalMinimum.x==1000 && cloud.coordinates.globalMaximum.z==3002);
  OK(items[1].path!=delivery && sha(items[1].path)==sha(delivery));
  for (const QString &suffix:QStringList{".camera-scale.json",".cameras.json",".quality.json"}) {
    auto bytes=sha(delivery.chopped(4)+suffix);
    OK(!bytes.isEmpty() && bytes==sha(items[1].path.chopped(4)+suffix));
  }
  const auto gs=PlyPointCloudLoader::load(items[1].path);
  OK(gs.isValid() && gs.sourceVertexCount==2 && gs.hasGaussianAttributes && gs.qualityMip.enabled);
  OK(!opened.isModified());
  opened.setPackageProgress([](qint64 n,qint64){return n==0;});
  OK(!opened.save({},&error) && !error.isEmpty());
  OK(sha(csv)==orig && sha(pkg)==frozen && sha(moved)==frozen);
  std::puts("PASS portable CSV + Full Mip, two layers and three sidecars, cancellation retained both archives");
}
```
</details>
