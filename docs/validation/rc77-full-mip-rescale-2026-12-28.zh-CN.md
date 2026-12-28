# RC77 Full Mip 留存包与相机定尺度

**结论**　完整包可核对既有米制交付。有同一身份的原始锁定相机数据、照片和初始化资料时，可以从它们另建尺度数据集。只有交付 PLY 或只有训练输出目录时，停在预检。保留原始质量附件、原计划和检查点。单模型创建新版继续被拒绝，本分支没有创建或认证新 Full Mip 模型。

基于 [RC77 固定源](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/539d239757ddff70edfac0067c9592ea7f695509)。只新增[无窗口只读检查器](rc77-full-mip-rescale-2026-12-28.cpp)、[合成验收](rc77-full-mip-rescale-2026-12-28.py)及记录。不修改桌面、求解器、训练、选用条件或既有回执。

## 从保留资料开始

1. 暂停写入，保留整份独立副本。按[完整布局](rc68-full-mip-selection-2026-12-28.zh-CN.md)核对同一迭代的原始模型、`mip-…` 目录、交付四件及回执。使用本页末尾编译的 `mip-source`，传入已知的正整数迭代与训练输出根目录。它调用[桌面原生选择器](../../native/src/ModelExport.cpp)，并限定锁定位姿、Full Mip 和可读取的数据集身份。返回 2 或 `unverified_or_incomplete` 就停止，从同次备份找回缺件。不要跨包拼接、改摘要或将原始模型当融合模型。
2. 只有返回 0 和 `selected_existing_delivery` 才继续。取结果中的 `input_data_identity` 为 `ID`。它与模型身份、PLY 摘要、计划及内核摘要用途不同。令 `DATA` 指向保留的原始受管相机目录，`R` 为另建的空报告目录，`DEST` 为尚不存在的新目录。后两者互相分开，均在所有原件、旧工程和训练输出之外。路径均为绝对路径，每步单独执行，遇错停止。
3. 在仓库根目录使用以下命令。先执行前两行。身份匹配后才根据[请求格式](../CAMERA_SCALE_P1.md)在 `R` 下准备 `request.json`。其 `input_data_identity` 为 `ID`，距离端点须在原相机数据的 source 坐标中，参考值须有明确单位和来源。不要直接抄用训练坐标、显示坐标或示例的数值。本流程仅检验距离约束。控制点同名冲突的独立修复未合入。

```sh
"$NEW/mip-source" "$ITERATION" "$PACK"
python3 -B native/worker/scale_constraints.py --operation inspect --dataset "$DATA" \
  --expected-identity "$ID" --report "$R/input.json"

python3 -B native/worker/scale_constraints.py --operation solve --dataset "$DATA" \
  --expected-identity "$ID" --request "$R/request.json" --report "$R/solution.json"
```

4. 核对 `source_to_metric`、`fit` 与 `independent_checks`。缺独立检核只能说明拟合，失败要停止。确认需要另建版本后，令 `SOLUTION` 等于解文件内部的 `solution_sha256`，勿用回执的文件摘要 `reportSha256`。执行以下命令。

```sh
python3 -B native/worker/scale_constraints.py --operation create-version --dataset "$DATA" \
  --expected-identity "$ID" --request "$R/request.json" --expected-solution-sha256 "$SOLUTION" \
  --report "$R/created.json" --output-directory "$DEST"
```

5. 目录冲突时先核查是否已有上次成功产物。保留所有结果，用未占用的新名称重试。身份或解冲突则回到源资料核查。新版本须能由[锁定数据准入](../../native/backend/camera_admission.py)重放，检查新清单的 `scale.derivation.input_manifest.data_identity` 等于 `ID`、解摘要一致、图片和源位姿未变。需要退回时选用原目录和原批次。若要使用新身份生成完整模型，需要另建计划和独立输出，按正常流程生成融合包并另行验收。不能把新身份写回旧任务或借用旧质量结论。

## 为什么保持拒绝

- [生成器](../../native/worker/quality_export.py)绑定原始 PLY、滤波列值、相机基准、计划与内核。清单核对七个文件，包含训练坐标的 `f.npy`。米制坐标记录的直接输入是融合 PLY，质量记录另指向原始 PLY 和宽度文件摘要。现有自动选用限定一次未编辑、未删点的 v2 交付。[坐标导出](../../native/backend/camera_scale_export.py)能换单位并保留旧证据，[单模型另存](../../native/backend/model_scale_version.py)没有新融合所需的来源合同。
- 在**同一坐标系**中，[三维滤波](../../native/worker/quality_mip.py)对每轴用 `σ′ = sqrt(σ² + w²)`，透明度乘以三轴 `σ/σ′` 的乘积。对数尺度与 logit 透明度需先还原。若所有长度和宽度同时乘以正数，补偿比不变。二维滤波的 0.3 是像素方差，不是长度。宽度取决于可见训练视图、投影雅可比和采样设置，[运行时](../../native/worker/quality_training_runtime.py)按间隔及拓扑变更更新。末次保存的点位不能证明上次更新状态。
- 例中四个视图的相机中心规范坐标 Z 从 −4 m 到 −2 m，规范坐标至训练坐标的比例从 0.4125684985 到 0.8251369970。四个训练坐标位姿保持一致。这里把训练宽度也减半会出错。归档中的 `quality_accepted` 为 `false`。[PSNR 与 SSIM](../../native/worker/image_quality_measurement.py)需要实际参考和渲染图对，文件链及解析公式不能产生这些测量。不能据此证明画质、物理精度、声明真实性或优化器状态。检查器需要静止副本，无并发快照保证。

## Linux CPU 验收与复跑

[机读结果](rc77-full-mip-rescale-2026-12-28.json)记录此轮合成摘要。合成控制器显式给出两个点的解析宽度和预览、虚构的计划和内核标识，调用真实相机准备、`export_mip_checkpoint`、`publish_training_delivery`、坐标导出和定尺度 CLI。无实际训练、渲染、Windows、GPU、GUI 或安装测试。

| 核对 | 结果 |
| --- | --- |
| 原生预检 | 两组完整包及整组迁移副本 3/3 通过。错迭代 1/1、缺清单或宽度或交付质量或原始快照 4/4、异包相机或质量 2/2 拒绝。末尾复核原包相同。另有早期合成包回执为 ready，缺清单，仍拒绝，15 文件未变 |
| 数值 | 两个点的 Z 距离 0.25 m 对应 25 cm。两次导出分别核对四个相机、裁剪近面、三轴尺度、透明度、旋转、颜色 DC 及标签。验证视图与测试视图均未计入宽度 |
| 模型 CLI | 原始、融合和交付 PLY 均可估算因子，另存 3/3 返回 `model_scale_unsupported_sidecar`。另建的缺质量记录样本 1/1 返回 `quality_mip_sidecar_required`。无失败目标或失败报告 |
| 数据集 CLI | 合成测距端点相隔 4 个源单位，参考 2 m，求解因子 0.5。其他相机资料及拿旧身份检查新版本 2/2 拒绝。相同因子但来自模型的解摘要、已占目标各拒绝 1/1。新名成功，搬移重放及 CPU 准备通过。4 张照片、K、源位姿和分组不变。状态为 `constraint_derived`，独立检核为 `not_provided` |
| 保全及回归 | 合成入口 19 次定尺度 CLI，其中 11 次成功、8 次预期拒绝。原始及各对照目录 150 文件 SHA-256 不变。另选 [4 项已有测试](../../native/backend/tests/test_quality_mip_export.py) 全部通过 |

在仓库根目录，令 `QT_INCLUDE` 指向 Qt 6 头文件根目录，`NEW` 指向独立的空构建目录。使用已有 Qt 库、GCC 14.2、Qt 6.8.2、Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3。以下仅构建无窗口检查器。脚本仅接受自建检查器和全新演示目录，保留演示输出。

```sh
g++ -std=c++20 -O2 -fPIC -ffunction-sections -fdata-sections \
  -Inative/src -Inative/third_party/miniz -I"$QT_INCLUDE" -I"$QT_INCLUDE/QtCore" -I"$QT_INCLUDE/QtGui" \
  docs/validation/rc77-full-mip-rescale-2026-12-28.cpp \
  native/src/ModelExport.cpp native/src/CameraTrajectory.cpp native/src/PlyPointCloudLoader.cpp \
  native/src/SceneCoordinates.cpp native/src/QualityMipModelContract.cpp \
  -Wl,--gc-sections -l:libQt6Gui.so.6 -l:libQt6Core.so.6 -o "$NEW/mip-source"
python3 -B docs/validation/rc77-full-mip-rescale-2026-12-28.py "$NEW/mip-source" "$NEW/example"
```

已有测试可另行运行。

```sh
T=native.backend.tests.test_quality_mip_export.QualityMipExportTests
GSW_QUALITY_MIP_EXPORT_TEST_ROOT="$NEW" python3 -B -m unittest -v \
  "$T".test_public_cli_publishes_a_reopenable_full_mip_bundle \
  "$T".test_fused_metric_crop_is_not_the_automatic_delivery \
  "$T".test_fused_metric_crop_rebinds_quality_without_reapplying_3d_filter \
  "$T".test_legacy_backends_do_not_gain_quality_metadata
```
