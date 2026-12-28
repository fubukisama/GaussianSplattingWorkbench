# 控制点检核后另建批次

2026-12-28 · 基于 [RC62 `682e83863c9ed8a8ce1d01298c4417940a4faa44`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/682e83863c9ed8a8ce1d01298c4417940a4faa44) 的独立候选。采用[已验证的求解器修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/32fdbf69784db70d4f8eaf27e0469b4828684f18)，保留全部来源和旧批次检查。只在 Linux CPU 上用合成数据准备计划，未运行训练、安装或发布。

**新批次可行，旧批次不能在这里续训。** 旧队列的 `ready` 是保存时的状态。新程序严格打开时，普通旧计划会因来源指纹不同而停止。受影响的定尺度版本还可能更早在数据集重放时停止。即使复算前后都合格，点对明细改变也可能使旧解无法重放。

## 从原始资料准备新批次

1. 保留原工程、锁定相机原件、原始观测、尺度版本、批量请求、计划、结果、检查点及匹配的旧程序。只在独立的新工作区操作。不要改写 `plan.json`、`state.json`、配置、旧解、来源摘要或检查点。旧版误判不能作为合格依据。缺少原件时先停止，见[旧记录只读复核卡](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c4fe6952834b952e4080f68e8512d46c85e98b6/docs/validation/rc61-control-review-2026-12-27.zh-CN.md)。
2. 在本候选源码根目录，用配套 Python 环境执行[定尺度入口](../../native/worker/scale_constraints.py)。下列大写词为待替换参数，路径用绝对路径，输出文件和版本目录都必须是新名称。每步遇错停止。先用原始锁定数据集和原始约束求解。

```text
python -B native/worker/scale_constraints.py --operation solve --dataset ORIGINAL --expected-identity INPUT_ID --request OBSERVATIONS --report SOLVE_JSON
```

3. 退出 0 也可能只是成功写出超差报告。核对 `fit.accepted`、`independent_checks.status` 和每对的 `control_ids`。本流程要求拟合通过、独立检核为 `pass`。若为 `fail`，停止并回查观测。若未核实，不得当作通过。不要删点、改名或放宽容差来改变结论。用这份解中的 `solution_sha256` 创建全新的数据版本。

```text
python -B native/worker/scale_constraints.py --operation create-version --dataset ORIGINAL --expected-identity INPUT_ID --request OBSERVATIONS --expected-solution-sha256 SOLUTION_SHA --output-directory NEW_DATASET --report NEW_VERSION_REPORT
```

4. 只复用单独保存的 `gsw.training_batch_plan/1` **请求副本**，或另用[空白请求示例](../examples/camera-scale-p1/training-batch-request.json)配置。不要传入已锁定的持久计划。逐个核对数据集 ID，更新副本中的 `datasets[].path` 和 `data_identity`，取上一步返回的 `datasetPath` 和 `summary.dataIdentity`。逐项核对后端、随机种子、试验编号、参数轴、质量、初始化、评估及运行策略。原项目文件仍保留。桌面入口可在新工程的“批量训练”中导入请求副本，重新选择新数据集并预览核验，再以新文件名保存请求。桌面步骤只核对了[源码](../../native/src/TrainingBatchDialog.cpp)。
5. 对这份**已经固定新身份**的请求运行[预览和创建](../../native/worker/training_batch.py)。检查预览中的数据身份、划分和任务组合后再单独创建。使用当前候选作为 REPO，新工程数据目录作为 NEW_WORKSPACE。不要指定旧程序目录。

```text
python -B native/worker/training_batch.py --operation preview --repository REPO --workspace NEW_WORKSPACE --request NEW_REQUEST --report PREVIEW_JSON
python -B native/worker/training_batch.py --operation create-plan --repository REPO --workspace NEW_WORKSPACE --request NEW_REQUEST --report CREATE_JSON
```

6. 从创建回执取得 `planPath`。只读核对前请保持计划未启动、文件静止。每个数据集提供一个 `--solution 数据集ID 完整解报告`，此处以 `example-capture` 为例。PREVIEW_JSON 是上一步的预览，SOLVE_JSON 是第 2 步核过的解。不要用摘要、版本说明或创建回执代替。

```text
python -B scripts/check_fresh_scale_batch.py --plan PLAN_PATH --preview PREVIEW_JSON --solution example-capture SOLVE_JSON
```

[只读命令](../../scripts/check_fresh_scale_batch.py)调用现有严格加载器，按当前程序重放数据集、来源、配置和状态，再比较预览、各数据集的解及未执行状态。只适用于直接由尺度解生成且独立检核通过的新相机版本。未核实的合法版本可用于其他既有工作流，本核对不会将它标记为已检核。预览与当前计划的完整内容须对应，迁移目录后旧预览的路径可能不再相符。

- 退出 0、`matched` 只表示本次核对一致。留存 `batch_id`、`plan_sha256` 和 `plan_file_sha256`。同参数、同数据身份的不同批次可能复用任务 ID，不能只凭它确定输出目录。
- 退出 2、`refused` 时检查 `code` 与可能的 `cause`。遇到旧来源、旧解重放失败或身份变化必须停止。遇到已有输出或执行记录时保留原件，不清空目录。
- 核对不加调度锁，不授权启动或恢复，不证明物理精度、外部独立性或软件真实性。它没有运行或续训选项。正式执行仍须经过原批次校验。

## 合成验证

相机使用四张 16 × 12 的生成图片，训练／验证／测试划分为 2／1／1。4 个源单位对应 1 米。检核点源坐标为 `(4i,1,0)`，参考坐标为 `(x,0,0)` 毫米，容差 10 毫米。后两行依次使用 `A`、`A:1`、`1:B`、`B`。两对显示标签都是 `pair:A:1:B`。原逻辑按标签查找残差，改为按计算顺序保留每对结果。阈值、拟合和报告格式不变。

| 参考 x（毫米） | RC62 不同点对数、最大残差 | 新程序复算 | 新建结果 |
| --- | --- | --- | --- |
| 0、1000、2000、3000，普通编号 | 6 对，0 mm | 6 对，0 mm | 通过，4 个待执行任务 |
| 0、1004、2000、2996 | 5 对，4 mm | 6 对，8 mm | 通过，4 个待执行任务 |
| 0、1008、2000、2992 | 5 对，8 mm，误判通过 | 6 对，16 mm，失败 | 创建版本返回 2 和 `camera_scale_independent_checks_failed`，未产生版本或计划 |

在两个隔离源码目录依次调用真实 worker。RC62 的 3 份原计划在新程序的轻量 `inspect` 中均显示原有 `ready`。严格核对普通旧计划得到 `batch_source_fingerprint_changed`，其余两份得到 `batch_dataset_invalid`，具体原因为 `camera_scale_derivation_replay_failed`。三份回到原程序仍可读取，旧工程 71 个文件的 SHA-256 和目录项均未变。旧版可读不证明旧结论正确。

新请求从保存的副本只更新数据路径和身份，沿用 3DGS 和 2DGS、种子 17 和 23、试验编号 1。把旧身份填到重名合格案例的新数据路径时，预览报 `batch_dataset_identity_changed`。正确固定后两批独立创建并重开，各 4 项均为 pending、0 次尝试。普通案例的任务 ID 相同，重名案例因新数据身份而改变。两批的来源均为 18 项，仅求解器 1 项变化。未改来源清单、归一化规则、训练或检查点代码。

| text-lf-v1 | 求解器 SHA-256 |
| --- | --- |
| RC62 | `9c02e237b4efeaeeec7cbdb3a9b0482d646ab2bd0cde053d576686256c23d3b1` |
| 候选 | `8be8b389411cba9248a560e4970e0b520849f2ba4a235e9b353487a8bace2385` |

只读命令对上述 5 份计划逐一核查，3 份旧计划拒绝、2 份新计划匹配。每次前后核对合成目录中全部 116 个文件及目录项，未改变。新旧来源分别核实本次所需的 29 个文件，包含全部 18 项指纹来源。

### 定向复跑

Linux CPU，Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0。[新增 CLI 集成](../../scripts/test_fresh_scale_batch.py) 4/4，包括多数据集报告对应、超差拒绝后另用合格样本、保留已有输出、未核实状态。求解与计划选测 11/11。合计 15 个不同测试方法，0 失败、0 错误、0 跳过。上述跨版本实测单列。未运行真实训练、实际检查点恢复、Windows、GUI、GPU 或完整构建。

```sh
python3 -B scripts/test_fresh_scale_batch.py -v
python3 -B -m unittest -v \
  native.backend.tests.test_scale_constraints.ScaleConstraintsTests.test_partial_check_set_cannot_hide_failed_independent_pair_or_invent_failure \
  native.backend.tests.test_scale_constraints.ScaleConstraintsTests.test_sim3_and_scale_only_controls_have_separate_heldout_checks \
  native.backend.tests.test_scale_constraints.ScaleConstraintsTests.test_numeric_replay_preserves_original_identity_but_never_changes_a_check_verdict \
  native.backend.tests.test_scale_constraints.ScaleConstraintsTests.test_one_known_distance_only_sets_scale_and_never_model_accuracy \
  native.worker.test_scale_constraints.ScaleVersionTests.test_create_version_preserves_source_holdouts_and_replays_internal_evidence \
  native.worker.test_scale_constraints.ScaleVersionTests.test_conflicting_report_path_and_stale_estimate_fail_before_publication \
  native.backend.tests.test_training_batch_plan.TrainingBatchPlanTests.test_two_backends_and_two_seeds_expand_without_mutating_calibration_or_holdouts \
  native.backend.tests.test_training_batch_plan.TrainingBatchPlanTests.test_relocation_preserves_plan_identity_but_changed_test_pixels_are_refused \
  native.backend.tests.test_training_batch_plan.TrainingBatchPlanTests.test_cancellation_and_source_fingerprints_are_public_and_durable \
  native.backend.tests.test_scale_constraints.ScaleConstraintsTests.test_scale_only_checks_keep_distinct_control_pairs_with_the_same_label \
  native.worker.test_training_batch.TrainingBatchWorkerTests.test_preview_does_not_launch_or_persist_training_and_create_plan_requires_pins
```

**English** · Keep the old software, data and plans intact. Recheck the original observations. Only after a pass, create a new version and a fresh pinned request in a separate workspace. Preview it, create a new plan and compare each approved solve report using the read-only command above. Stop on a mismatch. No training or resume is authorized.

**日本語** · 旧ソフト、元データと計画を保存し、元の観測値から再検証してください。合格後に別の作業領域で新しいバージョンと入力 ID を固定した要求を作成します。プレビューを確認して新規計画を作り、上記の読み取り専用コマンドで各計算結果を照合します。不一致なら停止してください。学習の開始や再開は行いません。
