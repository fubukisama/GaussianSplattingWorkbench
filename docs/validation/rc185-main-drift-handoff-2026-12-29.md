# RC185 · 保留 main 的外部更新 / 変更の保全 / Preserve upstream work

[核对清单与散列 / 検証記録 / Evidence](rc185-main-drift-handoff-2026-12-29.json) · [两端提交关系](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/d51ca03c9a99b4570d65c6a1cef5071344114498...483c7cceffaa87a08112198d95be408fc20141b6)

|固定快照 / 固定点 / Snapshot|Commit|独有提交 / 固有コミット / Unique commits|仅单侧路径 / 片側のみ / Exclusive paths|
|---|---|---:|---:|
|共同祖先 / 共通祖先 / Base|[`8ef45bb5b224fb339f3739cac0c34e308ebe1166`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/8ef45bb5b224fb339f3739cac0c34e308ebe1166)|—|—|
|main|[`483c7cceffaa87a08112198d95be408fc20141b6`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/483c7cceffaa87a08112198d95be408fc20141b6)|3|7|
|RC184|[`d51ca03c9a99b4570d65c6a1cef5071344114498`](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/d51ca03c9a99b4570d65c6a1cef5071344114498)|227|782|

## 中文

**不能直接快进，也不要用 RC184 整树覆盖 main。** 相对共同祖先，main 改动 12 个路径，RC184 改动 787 个。5 个重叠文件中有 4 个文本冲突。这里仅记录核对结果。未来整合、构建及验收须另行授权。

- [ ] 先复核两端 SHA。任一端变化都要重算。保留 main 单侧的 7 个文件，包括[工作流](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7827379f039f52aa0096afd6668f8cbbdb199dd9)、[首次安装及其测试](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bd0a087124780e9410d67ae119b40a9c1eb778b1)、准备脚本和更新器 CMake。保留最后重命名前的重新校验、有限重试与不覆盖保护。RC184 单侧也有安装准备脚本改动，后续需一起验收。
- [ ] 三份 `CHANGELOG*.md` 各有一处冲突。两方都在同一位置新增 2026-12-29 条目。每种语言保留一个日期标题，同时保留 [main 的首次安装修复和两个链接](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/483c7cceffaa87a08112198d95be408fc20141b6)及 RC 条目。
- [ ] [窗口测试程序](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d51ca03c9a99b4570d65c6a1cef5071344114498/native/tests/NativeUpdateApplicationFixture.cpp#L48-L67)存在第四处冲突。main 提取了[原子写入与有限重试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/483c7cceffaa87a08112198d95be408fc20141b6/native/tests/NativeUpdateFixtureMarker.h)，RC184 将已显示窗口的正常退出写入独立 `.exit.json`。人工整合时须同时保留两种行为，核对[观察端](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d51ca03c9a99b4570d65c6a1cef5071344114498/scripts/test_native_update_end_to_end.py#L40)、打开前退出、已显示与正常退出三种状态。不能拿显示成功代替退出成功。
- [ ] `scripts/test_native_bootstrap_fixture.py` 文本无冲突，仍须联验 main 的提交、树和父提交约束与 RC184 的磁盘前后记录。后续另行批准后再验证 Windows 安装争用、超时、退出标记和工程数据保护。
- [ ] 保留 RC176 裁剪诊断、RC177 二进制筛选、RC179 分页及 RC183 读取定位。RC177 的筛选函数在 RC184 仍逐字节一致。RC153 评估器沿用 `5f49e9ad99ad9e13da16318e6ea8cc7ca910f97a`。RC184 的 18 个训练源与 RC135、RC153 一致，其中 **10 个与 main 的 Git 文件对象不同**。保留原指纹，勿重签或假定旧批次可直接回放。

## 日本語

- [ ] 両端の SHA を再確認し、変更時は再調査する。main 固有の 7 ファイルを保持し、ワークフロー、初回インストールの再検証、再試行の上限、既存先の保護を確認する。
- [ ] 三言語の変更履歴で日付を一本化し、両方の記載とリンクを残す。残る競合は C++ テストの記録処理。原子的な書き込みと、画面表示後の正常終了を示す別ファイルの両方が必要。Python のテストは競合なしでも、ソース固定とディスク記録を併せて検証する。
- [ ] RC176、177、179、183 と RC153 の評価器を保持する。訓練対象の 18 ファイル中 10 件は main と異なる。再署名しない。今回は読み取り調査のみ。実際の統合、ビルド、Windows 検証には別途承認が必要。

## English

- [ ] Recheck both tips. Recompute on drift. Preserve the seven main-only paths, including the workflow, first-install checks, bounded rename retries and destination protection.
- [ ] Resolve the three changelogs with one date heading per language and retain both histories and links. The fourth conflict is the C++ fixture. Preserve atomic retries and the separate post-window exit marker. Verify observers for pre-window exit, shown and normal exit. The Python fixture merges textually but still needs joint checks of source pins and disk observations.
- [ ] Preserve RC176/177/179/183, the RC153 evaluator and the 18 RC training inputs. Ten differ from main by Git blob. Do not re-sign historical records. Integration, builds and Windows acceptance require separate authorization.

Git 2.56.1 · GitHub 双向比较及完整树 · `git merge-file --stdout` 按文件检查，默认、histogram、diff3 冲突数一致。未生成合并树，未执行安装、构建、工作流或测试。No integrated build or runtime acceptance.
