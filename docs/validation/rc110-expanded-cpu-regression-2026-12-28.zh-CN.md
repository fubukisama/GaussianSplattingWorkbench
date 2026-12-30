# RC110 · RC109 的 Linux CPU 定向回归

**冻结的 25 项 CTest 首轮全部通过，165 项未选。** 另跑两个纯 CPU 模块，计划 13/13、几何评价 39/39。QtTest 内部仍跳过 7 行。此分支只增加验收材料，没有改动程序、数据合同或门槛。

[预先固定的选测清单与未选名称](rc110-expanded-cpu-regression-2026-12-28-selection.json) · [逐项结果和退出码](rc110-expanded-cpu-regression-2026-12-28.json) · [固定 RC109 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a6a75210f92b138842f68e52e3862947af82ed94)

## 来源与方法

[RC109](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a6a75210f92b138842f68e52e3862947af82ed94) 第一父提交为 [RC107](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a9ab2d8bf7726872ce9366b58a961103914b5fcb)。两个提交的仓库根树不同，`native` 子树均为 `a9182867429d0c96402eb1be4a063a16bec19dd2`。按 RC109 的 Git 对象核对了 1,047 份原生文件和 24 份补充输入。RC109 的 Windows 交接脚本及 SPZ 档位材料没有作为本轮测试执行。

复用 [RC107 的既有构建目录](rc107-cumulative-2026-12-28.zh-CN.md)及 7 个测试目标，补编 16 个缺少的测试目标。原生主程序未重编、未重链、未启动。既有 Linux ELF 的 SHA-256 在前后均为 `ce6cfc56c5837018e53050c4f9841b836c800544c028cc3de9ecd5184a6d45c7`。复核 41 项隔离依赖，未下载或安装新依赖。测试目标构建退出 0，约 84 秒，保留两条编译警告，分别为弃用的 QString 接口与测试中忽略返回值。

先对照 CTest 注册命令和测试源码，排除需要应用窗口、图形上下文、安装或外部任务等入口。保留 [RC96 的 20 个名称](rc96-rc94-build-and-cli-2026-12-28.json)，加选 5 项，另定两个 Python 模块。先保存清单并计算 SHA-256，编译后用 `ctest --show-only=json-v1` 确认执行文件及参数 25/25 相符。清单前后摘要均为 `6c2ba52008a45996ab43f141c7b48b98f3e31c640ba7bd12b1ddf857b3edb4b1`。实际测试无失败、无重试。其余 165 项没有执行，不能据此判断它们是否通过或均需专用条件。

## 结果与边界

| 范围 | 实测 |
|---|---|
| 原 20 项 | 20/20。包括工程保存与重开、坐标定尺度、几何产品、模型导出、文本点云、E57、PTX、相机轨迹与资源预算。原 13 组 QtTest 的通过、失败及跳过行数与 RC96 逐组相同。 |
| 三语验证器 | 1/1，内部 18 条，另有原选测中的翻译目录检查。 |
| LAS / LAZ | 1/1。仅 `codec`，独立读回 25 份。沿用 [RC101 已核验依赖](rc101-las-laz-exchange-2026-12-28.zh-CN.md)，按已解包 RECORD 复核 laspy 2.6.1 的 45 个条目和 lazrs 0.7.0 的 5 个条目。没有再次验证该轮真实主程序裁剪或工程迁移流程。 |
| 导入计划、输入摘要、训练遥测 | 3/3。核对锁定相机选择、缺件拒绝、尺寸与缓存、取消和过期请求，以及 3DGS、2DGS 的合成遥测。速度和 ETA 要求完整步骤的墙钟时间。没有启动训练。 |
| CTest 总计 | 25/25，退出 0，串行 27.56 秒。16 组 QtTest 合计 417 行通过、0 行失败、7 行跳过，包含初始化和清理，不与 CTest 相加。 |
| 另测 [批次计划](../../native/backend/tests/test_training_batch_plan.py) | 13/13，退出 0。迁移不改变计划身份，变更测试像素被拒绝。来源指纹、取消、两种后端及多种种子均为合成准备检查。 |
| 另测 [几何评价](../../native/backend/tests/test_geometry_evaluation.py) | 39/39，退出 0。包括实际 CLI 的位移与单位、缺测与分母、三角面、归档和取消。提交前取消保留旧结果，恢复后可重试。 |

**七行跳过与 RC96 完全一致。** 工程文档缺真实网格与坐标样本两行，导出缺真实高斯烘焙、SPZ 和 GPU 训练模型三行，另缺 Full Mip 训练产物和外部相机包各一行。JUnit 的长标准输出被截断，汇总时取完整详细日志中的 QtTest 总计，并逐组与 PASS、SKIP 行数交叉核对。顶层状态和耗时取自 JUnit 与 CTest 日志。

本次没有发现所测范围内的新回归。仅限 Linux CPU 合成材料。没有测试真实场景、仪器、Windows、GPU、完整 GUI、渲染、训练、打包或安装。[RC98 旧程序多模型导出 0/1](rc98-rc94-ui-smoke-2026-12-28.zh-CN.md)仍保留，实际主窗口 Ctrl+E 及跨应用粘贴待验。耗时只记录本轮执行情况。

## 取得源码和复跑

在已配置本仓库 `origin` 的独立目录，可用下列命令核对固定来源。取得提交后可直接检查 Git 对象，无需切换当前工程。

```sh
git fetch --no-tags origin refs/heads/cloud/gsw-rc109-20261228
rev=a6a75210f92b138842f68e52e3862947af82ed94
git rev-parse "$rev:native" "$rev^1:native"
git show "$rev:native/CMakeLists.txt"
```

使用已授权的 Linux 隔离环境和独立临时目录，参见 [RC96 工具链](rc96-rc94-build-and-cli-2026-12-28.zh-CN.md)和 [RC107 原构建](rc107-cumulative-2026-12-28.json)。目录下 `source` 对应源根，`build` 对应同原生树配置的 CMake 测试目录。准备已有 Qt 6.8.2、CMake 3.31.6、Python 3.12.16、NumPy、Pillow、SciPy、plyfile、laspy 和 lazrs，版本见机器记录。确认导出子进程解释器可读取 plyfile，按 RC96 配置其解释器与源码根。保留官方源码中的两份 `.github/qa/las-points` 夹具。将本页相邻的选测 JSON 保存为当前目录下的 `selection.json`。以下命令对应本次复用构建，若为全新构建还需生成清单中的七个复用目标。

```sh
set -eu
Q=$(mktemp -d)
mkdir "$Q/home"
export HOME="$Q/home" XDG_CONFIG_HOME="$Q/config" XDG_DATA_HOME="$Q/data" XDG_CACHE_HOME="$Q/cache"
export TMPDIR="$Q" TEMP="$Q" TMP="$Q" GSW_LAS_QA_TMP="$Q" GSW_QUALITY_MIP_TEST_ROOT="$Q/mip"
export GSW_UNTITLED_ROOT="$Q/untitled" GSW_CAMERA_SCALE_EXPORT_ROOT="$PWD/source"
export OPENBLAS_NUM_THREADS=1 MKL_NUM_THREADS=1 OMP_NUM_THREADS=1 RAYON_NUM_THREADS=1
unset GSW_QUALITY_MIP_REAL_FUSED_PLY GSW_CAMERA_SCALE_GPU_PLY GSW_GAUSSIAN_BAKE_SOURCE GSW_SPZ_SOURCE
unset GSW_MODEL_EXPORT_FIXTURE_DIR GSW_REAL_COORDINATE_PLY GSW_REAL_MESH_FIXTURE GSW_CAMERA_BUNDLE_SAMPLE GSW_LAS_EVIDENCE
export PYTHONDONTWRITEBYTECODE=1
echo "6c2ba52008a45996ab43f141c7b48b98f3e31c640ba7bd12b1ddf857b3edb4b1  selection.json" | sha256sum -c -
python3 -B -c 'import json; print(*json.load(open("selection.json"))["ctest_commands"], sep="\n")' > "$Q/names.txt"
cmake --build build --parallel 5 --target gsw_geometry_product_tests gsw_model_scale_coordinate_tests gsw_las_codec_probe gsw_model_export_tests gsw_quality_mip_ply_tests gsw_scene_display_mapping_tests gsw_scale_constraint_report_tests gsw_resource_budget_tests gsw_dataset_import_plan_tests gsw_training_telemetry_tests gsw_training_input_summary_tests gsw_workspace_scene_format_tests gsw_smoke_settings_tests gsw_model_interaction_tests gsw_gaussian_depth_sorter_tests gsw_upload_drain_budget_tests -- -k 3
ctest --test-dir build --tests-from-file "$Q/names.txt" --output-on-failure --no-tests=error --timeout 150 -V -j 1 --output-junit "$Q/selected.xml"
(cd source && python3 -B -m unittest -v native.backend.tests.test_training_batch_plan)
(cd source && python3 -B -m unittest -v native.backend.tests.test_geometry_evaluation)
```
