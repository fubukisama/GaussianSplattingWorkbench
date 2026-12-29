# RC155 · 两份几何报告同版复算 / 幾何評価 2 件の再計算 / Recompute a pair

[Python 命令](../../scripts/recompute_geometry_pair.py) · [RC153 采样修正](rc153-geometry-offset-2026-12-29.md) · [比较工具](../GEOMETRY_COMPARISON.zh-CN.md) · [单份回放](../GEOMETRY_REPLAY_QA.zh-CN.md) · [复验](../../scripts/test_recompute_geometry_pair.py) · [实测记录](rc155-geometry-pair-2026-12-29.json)

## 中文

适用于两个**直接 PLY** 候选、同一参考 PLY、各自保留了 v1 报告和评价器运行声明的情况。先备份旧资料。选择两份旧报告及对应的原始 PLY，另选一个已有父目录下的全新目标名。可使用移动或改名后的原件。

- `history.json` 沿用 [运行记录工具](../../scripts/run_geometry_with_record.py)及比较工具的声明格式。应只含两个标签，如 A、B。各标签下须有原有的 `report_sha256`、`source_sha256`、`environment`。使用保存时已单独核对的清单 SHA-256 作为 `HISTORY_SHA`。标签须与命令一致。缺记录或无法确认摘要就停下，不从当前文件反填旧身份。
- `--source-sha256` 固定当前评价器源码。下例只对应[本次验证的 RC153 后端](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6447ced69d52613b4a24df170d7f9afe33a5dc37/native/backend/geometry_evaluation.py)。命令只使用本检出版本的本地代码和显式选择的文件。旧报告内的路径、旧归档和旧程序均不用于寻找或执行输入。
- **仅退出 0 并返回 `complete=true` 才读取新结果。** `new-review/pair/1` 和 `2` 分别对应命令中的第一、第二侧，各有 `report.json` 和 `distances.npz`。同级 `comparison.json` 是原比较工具的输出，`records.json` 保存新声明，`receipt.json` 关联新旧摘要。新报告含本地路径与用户来源声明，分享前需审阅。
- 错误退出 2，正常取消退出 130。可按 Ctrl+C 或向标准输入发送单独一行 `cancel`。查看 `stage` 和 `reason`。修正选错的文件后可用未占用的目标重试。若是 `remeasurement_contract_changed`，检查 ROI 边界、分母和度量定义。若需重新设计实验，请另建新条件并保留旧记录。

## 日本語

直接指定した候補 PLY 2 件と共通の参照 PLY 1 件を対象に、両方の v1 レポートと保存済み実行記録を照合します。`history.json` に各ラベルの `report_sha256`、`source_sha256`、`environment` が必要です。`HISTORY_SHA` は別途保管・確認した記録ファイルの SHA-256 です。欠落した記録を今のファイルから補わないでください。`--source-sha256` は今回使用する評価器を固定します。

旧評価器の申告が異なっても計測条件と分母が一致する場合は再計算できます。既存の出力は上書きしません。終了 0 かつ `complete=true` の場合のみ、新規ディレクトリの `pair/comparison.json` を参照してください。`pair/1`、`pair/2` は指定順です。終了 2 は不一致または失敗、130 は取消です。Ctrl+C または標準入力の `cancel` 行で取り消せます。条件変更や ROI 境界での分母変化があれば停止します。記録の真正性、参照の独立性、実測精度は保証しません。パスを含むレポートの共有には注意してください。

## English

Use two archived v1 reports, two explicitly selected candidate PLYs and one common reference PLY. Supply a two-label evaluator record file with the original `report_sha256`, `source_sha256` and `environment` for each label. Use its independently retained SHA-256 as `HISTORY_SHA`. Never backfill missing historical identities from today's files. The source pin below applies to this RC153 evaluator only. Use a trusted checkout and environment. No code or input path from an archived report is executed or followed.

Different historical evaluator declarations are allowed for recomputation when measurement conditions match. Read `new-review/pair/comparison.json` only on exit 0 with `complete=true`. Subdirectories `1` and `2` follow argument order. Exit 2 means incomplete or incompatible. Ctrl+C or a line containing `cancel` on stdin requests cancellation (130). Retry with a free output name. A changed denominator, including a changed ROI boundary count, stops the pair. Keep prior files and check reports for private paths before sharing. This cannot establish authenticity, independent ground truth or physical accuracy.

## 命令 / 実行例 / Command

```sh
python3 -B scripts/recompute_geometry_pair.py \
  --side A old-A/report.json selected/A.ply \
  --side B old-B/report.json selected/B.ply \
  --reference selected/reference.ply \
  --evaluator-records history.json --records-sha256 "$HISTORY_SHA" \
  --source-sha256 5e14a36c7b9ab0d4a3144bf3aa92e5c604184be6086c1c1f6ff1bf8dc3d957bd \
  --output-directory new-review
```

## 保护边界与 Linux CPU 实测

1. 复用比较器逐份检查已测量的报告、完整的来源声明和两侧输入摘要。允许历史评价器声明不同。再核对参考身份、框架、单位、变换、采样计划、种子、NumPy 版本、距离定义、ROI 和阈值。本入口额外要求候选变换、分位数、双向样本数、有限数及缺测数匹配。只接受主距离报告，不接收解析面片、深度清单、独立拟合诊断或尺寸测量。不会改配准、阈值或采样。
2. 开始前核对所有显式 PLY 的完整 SHA-256。两侧均复用工作进程的回放请求构造器和当前评价函数，使用同一解释器，按每侧记录恢复搜索方式。复算中校验评价器文件与入口代码，再核对两侧测量条件、原件、报告和新距离归档。两侧有效后，用新声明调用现有比较器。只有可比才在新目录内提交整组。临时目录由项目现有机制管理。建议使用独占的本地结果父目录。硬断电、强制杀进程和并发文件替换的恢复未验证。
3. **七项成对复算测试通过，另有既有报告工具 17/17 通过。** [RC151](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/ccf43353825a725d81d51be7ef65f432ebe86922) 与 RC153 真实运行的合成平行面报告，原比较器带声明退出 4。历史 A、B 覆盖数分别为 60/64 和 0/64。两侧在 RC153 同版复算后分别为 64/64 和 0/64，原比较器退出 0。普通点对点对照为 2/2 和 0/2。这里的数字只验证流程。
4. 闭合 ROI 恰好截在参考面上时，合成旧记录的参考分母为 60，本版实际为 64。工具在第一侧停止，未发布比较。错误输入、过期摘要、资料缺失、不同参考、ROI、阈值、种子、变换及目标冲突均被拒绝。还验证了命令取消，以及第一侧完成后用正常轮询回调取消或改变第二侧专用临时副本，均无半份结果且可重试。检查了历史文件内容和修改时间以及源 PLY 摘要。
5. 运行记录属于声明，完整摘要只能核对给定身份。没有回读历史 `distances.npz`、证明原始来源、认证每个查询点实际配对或给候选排名。未启动桌面界面、Windows、GPU、训练或实景测量，未安装发布。

测试环境为 Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0 和 plyfile 1.0.3。仅测试程序的 `--rc151` 需要额外指定经过核实的旧源码根目录，以便重新生成历史合成报告。省略时使用同版对照并跳过依赖旧采样行为的 ROI 用例。

```sh
python3 -B scripts/test_recompute_geometry_pair.py --rc151 "$RC151"
python3 -B -m unittest -v scripts.test_compare_geometry_reports scripts.test_run_geometry_with_record
```
