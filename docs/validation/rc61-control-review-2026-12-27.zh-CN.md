# 控制点检核 · 只读复核卡

适用范围为 [RC61 独立修复 `32fdbf69`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/32fdbf69784db70d4f8eaf27e0469b4828684f18) 上的 [复核脚本](../../scripts/review_scale_control_pairs.py)。请使用本页所在分支的完整源码和已有 Python 环境。**保留原始观测、旧报告、版本目录和匹配的旧程序。不要覆盖、改签或解锁。** 本工具不写报告，不创建版本，不启动训练。

## 选一份记录

`--input` 指定一份 `scale_only` 原始请求、完整求解报告，或含 `scale.derivation` 的旧版 `camera_dataset.json`。只检查该份请求中的独立控制点对，至少两个检核点。对历史中的每次定尺度分别核对，不能用最后一版推断全部历史。不要把摘要、CSV 或截图当成原始观测。

在本分支根目录运行，以下文件名为示例。第一条只定位，第二条提供**当时用于求解的原始锁定相机数据集**做严格复算。也可将第二条的输入换成第一条的旧清单。旧版本目录不能代替原始数据集。

```sh
python -B scripts/review_scale_control_pairs.py --input "old-version/camera_dataset.json"
python -B scripts/review_scale_control_pairs.py --input "observations.json" --dataset "original-camera-dataset"
```

脚本只向终端输出 JSON。仅供本地核对，点名、编号和摘要可能含项目信息。只给记录而不提供原始数据集时，仍可定位重名，但复算状态为 `unavailable`，退出 2。

| 结果 | 处理 |
| --- | --- |
| `label_scan=collision_review_required` | 按 `collisions[].constraint_rows` 找到原 `constraints` 数组中从 1 开始的行号，拟合行也计入。逐对核对原始编号和观测。即使复算通过，也要复核旧报告。 |
| `label_scan=no_collision_in_request` | 只说明这份请求未发现标签重名。仍看 `recheck` 和 `failed_checks`，无重名也可能超差。 |
| `recheck=fail` | 按 `failed_checks` 查看点号、残差及容差，单位为米。停止沿用旧结论。 |
| `unavailable`、`unverified` 或资料不符 | 依据 `reason`（如有）补齐原件。只有模型或没有匹配相机数据集时，本工具无法完成严格复算。 |

退出 0 表示该次复算通过、无标签重名、所给旧解摘要如有也相同。退出 1 表示有重名、超差或新旧解摘要不同。退出 2 表示不能完成判定。`recorded_status_unverified` 是旧记录的声明。`same_solution_digest` 仅比较摘要，不能证明版本、批次或实物精度。

**后续处理**　[旧例](rc61-control-pairs-2026-12-27.zh-CN.md)的 `pair:A:1:B` 对应第 2、4 行和第 3、5 行。严格复算发现 0.016 米超过 0.010 米。保留旧版和失败依据，回到原始观测核实。经授权确认后另建独立版本，重新核验结果和重开状态。不得跳过旧批次来源或版本回放检查。

## 合成复核记录

Linux CPU 共 12/12 组符合预期。原请求、旧报告、旧清单均定位同一重名并检出超差。另测正常旧清单、无重名超差、重名但合格、两份仅定位输入、来源身份不符、缺项、清单与请求不符以及误用旧失败版作原始输入。逐次对照 45 个文件的 SHA-256 与目录条目，均未改变。正常旧版仍可重开，误判旧版仍被严格重放拒绝。未验证 Windows、实际批次恢复、GUI、GPU 或实景测量。

English · Read-only review of one request. Recheck against the original locked camera dataset. Keep old versions and verify every step independently.

日本語 · 指定した一件だけを読み取り専用で確認します。元の固定カメラデータで再検証し、旧版を保持したまま各履歴を個別に確認してください。
