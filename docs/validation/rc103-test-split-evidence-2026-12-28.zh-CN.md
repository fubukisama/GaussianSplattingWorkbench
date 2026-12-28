# RC103 固定相机测试组能说明什么

**有测试组，且没有发现跨组图像文件摘要重复，仍不足以认定是独立盲测。** 本次仅改动三语界面说明。以 [RC99](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fb49803ccaa398c8973b14f4b6255e36bac439d2)为基线，保留原有训练选择、准入、指标、历史回执与批次指纹。

## 实际复现

旧版[工程面板](../../native/src/MainWindow.cpp#L6003)与[训练预检](../../native/src/TrainingDialog.cpp#L1353)共用一个摘要。它没有直接写“盲测通过”，但在训练、测试两组含有同一份图像字节时，仍显示“测试图不参与训练或增密”。分组确实排除了测试视图的记录，训练组却可能另有一份同内容的记录。旧摘要另列技术警告，无法据此确定究竟是哪两组重复。

在 Linux CPU 用合成 Blender 清单、16 × 12 RGB PNG 和固定相机对照。训练视图横坐标为 0、1，验证为 0.25，旋转相同。下表使用原始坐标单位，未声明米制。相邻距离仅用于构造对照。

| 合成情况 | 测试视点横坐标 | 跨组文件摘要重复 | 原字段 `independentTest` | 新摘要的文件检查 |
|---|---:|---|---|---|
| 原样复制第一张训练图到测试组 | 1e-8 | 训练与测试 | false | 跨组重复，核对视图 |
| 极近视点，像素不同 | 1e-8 | 无 | true | 未发现跨组摘要相同 |
| 同位姿、同像素，仅 PNG 文本元数据不同 | 0 | 无 | true | 未发现跨组摘要相同 |
| 只有训练和验证共用相同字节 | 1e-8 | 训练与验证 | false | 跨组重复，不点名测试组 |
| 未提供测试组 | — | 无 | false | 当前没有测试视图 |

[相机校验](../../native/backend/camera_dataset.py#L482-L490)按整文件 SHA-256 对所有分组检查重复。当前规则在测试组非空且该阶段无跨组重复时把 `independent_test` 置为真。[摘要](../../native/backend/camera_admission.py#L23-L35)复制为 `independentTest`，[准备合同](../../native/worker/canonical_training.py#L253-L288)保留原字段并在复用时复核。不要依据字段名推断相机之间的关系。

[新版摘要](../../native/src/CameraDatasetInfo.cpp#L126-L153)分别显示分组计数与已有记录中的摘要结论。重复警告优先。缺少标志、记录不充分或准入被阻止时，不显示“未发现重复”。锁定数据有测试视图时，明确提示不同文件也可能像素相同。测试位姿是否独立求解、是否参与联合束调整以及视点的空间分离均未核实。需要判断独立性时，请另查原始分组、位姿求解和束调整参与记录，并按事先约定的视点条件复核。界面不重新读取照片，不设空间阈值，不给旧实验补发认证。

## 核对结果

- 5/5 组通过实际 `gsw_worker.py --task import`、`training_reconstruction_summary.py` 和 CPU 准备合同核对。预检均为 `reuse_locked`，未运行 COLMAP。复用原合同后，5 份预检标准输出逐字节相同，合成源、托管数据、配置与回执等 122 份文件的 SHA-256 全部保持。
- 中文、日语、英语分别用原版与候选版 QtCore 函数和对应 QM 比较。每种语言核对 5 份导入记录、5 份预检记录和 10 份仅供显示的控制记录，共 60/60。控制记录覆盖缺字段、字符串布尔值、无警告但为假、准入受阻、矛盾标志、方向提示及求解模式的历史计数。所有准入布尔值和决定文案保持一致。用新临时目录重跑了同一探针，不重复计数。
- 现有导入回归 5/5，含字节保全、方向提示、跨组重复、移动工程与失败保全。旧合成锁定批次在原目录及迁移副本通过 `load_training_batch_plan`，18/18 个来源指纹与计划摘要不变，27/27 个文件原样保留。迁移后 `training_batch_connection.py --operation inspect` 返回 `ready`，4 个任务均未启动。
- [普通图像报告](../../scripts/measure_image_quality.py)在相同路径、相同合成输入下，改动前后均返回 0，2,104 字节完全一致，`held_out_verified=false`。将输入声明成 `test` 返回 2，无报告写出。报告含路径，因此不同临时目录间不要求普通报告的 SHA-256 相等。[固定清单掩膜诊断](../../scripts/test_check_masked_image_evidence.py)手算回放及迁移测试 2/2，迁移后诊断输出字节一致。退出 3 表示 `hold`，未认证独立性、训练准入或公平计分。
- 现有本地化测试 18/18，2,978 条界面消息，三份 QM 各 3,116 条完整译文。另对导入与批量计划对话框做 C++ 语法检查，2/2 通过。批量对话框原有缩进警告仍在。两处对话框只改说明文字，未启动窗口。
- 本次没有重新构建整套应用，也没有验证窗口布局、运行时语言切换、Windows、GPU、训练、渲染或真实场景。源码候选未发布、未安装。各类测试单列，不能据此宣称模型质量或盲测精度。

## 复跑

查看[机器记录](rc103-test-split-evidence-2026-12-28.json)、[合成流程](rc103-test-split-evidence-2026-12-28.py)和[QtCore 探针](rc103-test-split-evidence-2026-12-28.cpp)。从源码根目录运行，使用已有的 Python、Pillow、NumPy、Qt 6 开发环境和 Qt 6 的 `lrelease`。以下为 Linux 示例，实际验收使用已有 SDK 的头文件和库路径。可在最后一行追加对应 RC99 的探针路径和 QM 目录，逐项对照原决定与原提示。仅运行当前版本时只检查候选输出。

```sh
set -eu
p=docs/validation/rc103-test-split-evidence-2026-12-28
out=$(mktemp -d)
python3 -B scripts/native_i18n.py --emit-ts "$out"
for lang in zh_CN en_US ja_JP
do
  lrelease "$out/workbench_$lang.ts" -qm "$out/workbench_$lang.qm"
done
c++ -std=c++20 -fPIC -Inative/src "$p.cpp" native/src/CameraDatasetInfo.cpp \
  $(pkg-config --cflags --libs Qt6Core) -o "$out/probe"
python3 -B "$p.py" "$out/probe" "$out"
```
