# RC73 累计验收 · 模型定尺度输出与工程保存

[RC72 累计基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a4d2f8a8f92af43249aaa501fac2691571983031) · [独立路径修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/cca89717b54bf2693ab81a1df336cbc373be7c25) · [12 组原始对照](rc73-scale-sidecar-2026-12-28.json) · [本轮数据与摘要](rc73-cumulative-2026-12-28.json)

**建议将报告放进专用空目录，版本另选全新目录。** 例如选择 `外墙.ply` 时，可用 `reports/外墙.scale.json` 和 `versions/外墙-01`，先备好父目录，实际命令使用绝对路径。请保留模型、坐标、相机、质量和纹理整组文件。以前输出若已混入原包，保留冲突包和历史结果，从可信原资料另建副本并核对绑定。程序不会删除、改名或修复旧文件。

## 命令行与桌面的区别

- [定尺度命令](../../native/worker/scale_constraints.py)的 `--model` 与[模型版本创建](../../native/backend/model_scale_version.py)共用路径检查。`--report` 和 `--output-directory` 都不得占用所选 PLY 同目录同名的 `.camera-scale.json`、`.quality.json`、`.cameras.json`。若同名坐标和相机文件均不存在，还保留该目录的旧式 `cameras.json`，因为[可移植工程保存](../../native/src/PortableProject.cpp#L188-L207)会回退到[共享相机文件](../../native/src/CameraFileLookup.h)。其他目录仍可使用同名报告。未扫描父目录或为其他模型预留文件名。
- [桌面默认流程](../../native/src/ScaleConstraintsDialog.cpp#L623-L652)使用 `.gsw/scale/request-XXXXXX/solution.json` 和同级独立 `dataset-<uuid>` 版本目录。本轮按此规则运行真实命令，未发现默认流程指定上述冲突路径。
- [手动另存](../../native/src/ScaleConstraintsDialog.cpp#L573-L589)直接调用 `writeFresh`，建议文件名是 `scale-constraints.json`、`scale-solution.json`。源码中[模型路径检查](../../native/src/ScaleConstraintsDialog.cpp#L164-L171)只预留了同名坐标文件。**手动另存请避开所有上述名称**。未改桌面代码，未实测 GUI。旧式共享相机还可能位于上级目录，勿将报告取名为 `cameras.json` 放在模型上方的共享目录。

## 实际复现与修复

1. 使用[独立脚本](rc73-scale-sidecar-2026-12-28.py)从累计 RC72 与本版各跑 12 组。普通点、2DGS、3DGS 米制包分别用检查、求解、创建版本报告以及版本目录占用原本没有的质量旁文件。RC72 全部返回成功，随后 12/12 原包重新校验失败。本版在写入前拒绝 12/12，报告 9 次返回 `camera_scale_cannot_overwrite_input`，目录 3 次返回 `model_scale_unsafe_destination`，退出均为 2。未新增文件，原包复核、另名重试均为 12/12。逐行结果与独立证据一致。
2. 对没有相机绑定的三点 PLY，独立修复仍允许把检查报告或版本目录命名为同名 `.cameras.json`。两次命令都返回 0，随后两次原生保存均失败。另测直接使用共享名 `cameras.json`，报告被逐字节收入工程内的相机位置，目录导致保存失败。两种同名报告放在独立子目录时，工程均正常保存和重开。
3. 本版两类相机名称的 4 次原生配套检查均先由命令拒绝，4 次工程保存及重开成功，两个独立目录对照仍成功。对旧式相机文件另查工程 ZIP，未再夹带报告。所有 PLY 摘要未变。[单元测试](../../native/backend/tests/test_model_scale_version.py)另覆盖两类名称各 4 条输出路径，拒绝后均可在新位置创建版本。已有坐标及相机绑定的样例不触发共享名规则。已有 Full Mip 的三个旁文件分别作为报告目的地均拒绝覆盖，整组文件不变。
4. 同一合成输入分别调用两版 `inspect`、`solve`、`create-version`，使用检查返回的身份、求解报告的 `--expected-solution-sha256`。2 个源坐标单位对应 6 m。普通点、2DGS、3DGS、普通三角网格的身份一致，XYZ 均变为 3 倍，12 份报告及 38 个版本文件按相对路径逐字节一致。网格另核对三角面序、红色通道，测试模块覆盖材质、UV 和纹理。

## 兼容性

- 新建一份 RC72 合成锁定计划，另用 RC62 至 RC68 和 RC70 的已存合成计划。原位 9/9、整组搬移后 9/9 严格重开，每份 18 项来源指纹、计划摘要和 4 个待执行任务不变，尝试次数 0。异源求解器、错误派生及照片变化 3/3 仍拒绝。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)仍独立，旧成对标签需从原始资料复核，不得改写指纹或检查点。
- 普通 2DGS、3DGS 历史合法交付 6/6 复用，8/8 错配拒绝后在副本中整组备份再试通过。新交付及再次复用各 14/14。原合成资料 578 份不变。两种归档整组搬移后均能重导出，坐标与相机源件字节、视图一致。
- 无窗口原生 Full Mip 正确选择 7/7，错迭代 7/7 和缺失或错配 26/26 均拒绝，522 文件摘要未变。CSV 与 Full Mip 双图层工程重开、取消保留旧档案通过。仅模型定尺度仍拒绝 Full Mip 重新绑定，保留全部附件。
- 此版未更改评价器、训练来源或原生实现。[RC72 网格内存与取消数据](rc72-cumulative-2026-12-28.zh-CN.md)沿用原测量。本轮实跑 4 项几何相关测试，覆盖分批读网格、搜索、取消和同目标重试，未重测峰值。发布前最后检查与重命名之间的竞争窗口仍在。

## 复跑与限制

Linux x86-64 合成数据，Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3、Pillow 13.0.0、SciPy 1.17.0。定尺度模块 39/39，关联 worker 4/4，几何选测 4/4，共 47/47，无跳过。场景数单列，不再累加。复跑命令见[原脚本说明](rc73-scale-sidecar-2026-12-28.zh-CN.md#复核命令)，另加下列选测。

```sh
python3 -B -m unittest \
  native.backend.tests.test_geometry_evaluation.GeometryEvaluationTests.test_binary_triangle_lists_keep_order_across_batches_and_reject_invalid_tail \
  native.backend.tests.test_geometry_evaluation.GeometryEvaluationTests.test_cancel_staged_report_before_publication_and_retry \
  native.backend.tests.test_geometry_evaluation.MeshSearchTests.test_random_mesh_parity_with_odd_leaf_sizes_and_large_origin \
  native.backend.tests.test_geometry_evaluation.MeshSearchTests.test_search_budget_and_cancellation_stop_without_partial_distances
```

已核对本次 87 个选用文件与 77 个原生源码文件。复用 [RC70 无窗口构建](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)的交付探针、工程驱动和对象文件。另用 GCC 14.2、Qt 6.8.2 链接下面的工程保存探针。环境缺完整 CMake、CTest、E57Format 和部分 Qt 开发组件。未做完整桌面构建、Windows、GUI、硬件 GPU、真实数据、训练、安装或发布，未验证并发写入与断电恢复。

<details>
<summary>无窗口工程探针源码与使用条件</summary>

仅用于新的合成目录。将下方代码保存为 `portable.cpp`，以 C++20、`-O2 -fPIC` 编译，链接项目的 WorkspaceDocument 及其 moc 对象、项目包与 ZIP 静态库、Qt6Gui、Qt6Core。调用 `portable 输入模型 新目录`，在运行定尺度命令前后各给一个未使用的目录。返回 0 表示保存和重开成功，4 表示保存被拒、原件未变且未生成工程。另用标准库 `zipfile` 对照归档中以 `/cameras.json` 结尾的条目和普通报告字节。

```cpp
// CPU only. MODEL must be an isolated synthetic input, ROOT a new directory.
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <cstdio>

static QByteArray digest(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 3) return 2;
  const auto input = app.arguments()[1];
  const auto original = digest(input);
  const QDir root(app.arguments()[2]);
  if (original.isEmpty() || root.exists() || !QDir().mkdir(root.path()) || !root.mkdir("working")) return 2;
  auto output = root.filePath("portable.gsw");
  QString error;
  {
    gsw::WorkspaceDocument doc;
    if (!doc.create(root.filePath("working"), &error) || !doc.addScenePath(input, &error)) return 3;
    if (!doc.save(output, &error)) {
      std::fprintf(stderr, "save refused: %s\n", qPrintable(error));
      return !QFile::exists(output) && original == digest(input) ? 4 : 5;
    }
  }
  gsw::WorkspaceDocument reopened;
  if (!reopened.load(output, &error)) return 6;
  const auto layers = reopened.sceneObjects();
  if (layers.size() != 1 || layers[0].path == input || digest(layers[0].path) != original ||
      digest(input) != original || reopened.isModified()) return 7;
  std::puts("PASS save, reopen, PLY identity");
  return 0;
}
```

</details>
