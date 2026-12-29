# RC190 · 源码候选索引 / ソース候補一覧 / Source candidate

**[RC188 固定源码 · 固定ソース · Pinned source](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/c18f35400869e0b11ca7604da628581dbb999b19)** · [机读清单 · 検証データ · Manifest](manifest.json)

| Git | SHA |
|---|---|
| Commit | `c18f35400869e0b11ca7604da628581dbb999b19` |
| Tree | `b0a605459c0d23d8bb965cc55b05417eff04155e` |
| native | `f6e90b4238c7fa466b44c9fa16e0ec9e0e27431f` |

## RC190 · 工程保全 / プロジェクト保全 / Project integrity

[RC189 · 核对版本 / 確認した版 / Verified revision](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/02936eda61490336d595395d243e83b9efdf2165) · `02936eda61490336d595395d243e83b9efdf2165`

**中文**　Linux CPU 首轮 CTest **4/4 通过**，耗时 7.42 秒，其余 186 项未选。覆盖另存与重开、打包途中模型或掩码变化、裁切属性保留和导出失败时保护已有文件。沿用 RC189 构建目录和主程序，仅补编三个测试目标（20.209 秒）。主程序哈希未变。

**日本語**　Linux CPU で選んだ CTest **4 件すべてが初回合格**（7.42 秒）。残り 186 件は未実行です。別名保存と再読込、保存中のモデルやマスクの変更、切り出した属性の保持、出力失敗時の既存ファイル保護を確認しました。RC189 のビルド先でテスト 3 本のみを追加ビルドし（20.209 秒）、本体のハッシュは変わっていません。

**English**　All **4/4 selected CTest registrations passed** on the first Linux CPU run in 7.42 s. The other 186 were unselected. Checks covered Save As and reopen, model or mask changes during packing, cropped attributes and existing output protection on export failure. Only three additional test targets were built in the RC189 directory (20.209 s). The app hash was unchanged.

| # | CTest | 函数通过 / 関数合格 / Functions passed | 用例通过 / ケース合格 / Rows passed | 失败 / 失敗 / Failed | 跳过 / スキップ / Skipped |
|---:|---|---:|---:|---:|---:|
| 148 | `workspace_document` | 80 | 117 | 0 | 2 |
| 152 | `model_export` | 60 | 71 | 0 | 3 |
| 170 | `workspace_scene_format` | 10 | 10 | 0 | 0 |
| 190 | `native_portable_project` | 19 | 33 | 0 | 0 |
| | **合计 / 計 / Total** | **169** | **231** | **0** | **5** |

- 中文　同一函数的多组参数分别计入用例。Qt 原始通过数 239 含 8 项初始化与清理。未提供真实网格、坐标 PLY、高斯 PLY、SPZ 和 GPU 训练输出，相关 5 项跳过。
- 日本語　引数別のケースを個別に数えました。Qt の合格 239 件には初期化と後処理の 8 件が含まれます。実メッシュ、座標 PLY、ガウシアン PLY、SPZ、GPU 学習出力を使う 5 件は資料がないためスキップしました。
- English　Rows count each parameter set. Qt's 239 passes include eight setup and teardown calls. Five checks skipped for absent real inputs (mesh, coordinate PLY, Gaussian PLY, SPZ and GPU training output).

## RC189 · 构建时记录 / ビルド時の記録 / At build time

**中文**　RC189 在 Linux 上从空目录构建了上表 RC188 源码。RC188 与 RC187 的原生树相同。配置 1.729 秒，编译与链接 159.985 秒，243 条编译器警告。只对下列三组小型合成数据做了直接检查。RC189 当时仅列出 190 项 CTest，后续 RC190 单列在上表。未上传程序，未发布或安装。Windows、可见界面、GPU 和真实训练仍待实机验收。

**日本語**　RC188 の固定ソースを Linux の空のディレクトリからビルドしました。RC187 と同じネイティブツリーです。構成 1.729 秒、コンパイルとリンク 159.985 秒、警告 243 件。合成データによる下記 3 組のみを直接確認しました。RC189 での CTest 190 件は一覧取得のみで、後日の RC190 は上表に記載しました。実行形式の配布、リリース、インストールは行っていません。Windows、実画面、GPU、実学習は未確認です。

**English**　RC189 built the pinned RC188 source in an empty Linux build directory. The native tree matches RC187. Configuration took 1.729 s and compilation and linking took 159.985 s, with 243 compiler warnings. Only the three synthetic checks below ran directly. RC189 only listed the 190 CTest registrations. The table above records the later RC190 run. No binary upload, release or installation. Windows, visible UI, GPU and real training remain unverified.

## 构建归属 / ビルドの対象 / Build provenance

| 证据 / 記録 / Report | 对应源码 / 対象 / Source | Linux ELF SHA-256 |
|---|---|---|
| RC189 洁净 / クリーン / Clean | RC188 · current native `f6e90b4238c7` · 221 new objects | `b72e763aba4e9ac9d46e3ec632479d00cd3ea26b2a00bacf045f097be6e9dda4` |
| [RC180](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1d5103e09b66dea51aa64968fe49aed6e242fe11/docs/validation/rc180-current-clean-cpu-handoff-2026-12-29.md) 洁净 / クリーン / Clean | RC179 · old native `d2cf0fdbe39e` · CTest 5/190 passed, 185 unselected | `c290980382d4dce6cd3ce8ae3f6e1ff0b5f67c45229a3cb7f8cb0af3426f9b8d` |
| [RC183](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/967f38182901ff34dd3961b4e7cd61572c1c3e6f/docs/validation/rc183-ply-read-diagnostics-2026-12-29.md) 增量 / 差分 / Incremental | RC183 · current native `f6e90b4238c7` · PLY + i18n · CLI 6/6 | `18b389b5d606d6109510e812512b416de6dd523927c65d1d4674714905294dbf` |

## RC189 · 直接复核 / 個別確認 / Direct checks

| 入口 / 対象 / Entry | 中文 | 日本語 | English |
|---|---|---|---|
| RC183 · `--rebuild-point-cache` | 坏值、取消、重试退出 1、3、0。原生加载和 CSV 指向第 3 个顶点 y。完整副本两次重开 CSV 一致。 | 不正値・取消・再試行は 1・3・0。頂点 3 の y を特定し、正常な複製を再度開いて CSV 一致。 | Bad value, cancel, retry returned 1, 3, 0. Probe identified vertex 3, property y. Two reopens produced identical CSV. |
| RC184 · 2DGS / 3DGS | 新编探针对照已核验的 RC182 探针。3 份样本，6 对输出一致，5,472 项球谐对照。 | 新規ビルドと RC182 の比較で 3 試料、6 組の出力が一致。球面調和関数 5,472 項を確認。 | Fresh probe against the verified RC182 control. Three fixtures, six matched output pairs and 5,472 SH checks. |
| RC187 · PSNR | 3/3 通过，3 个待复核结果、17 个拒绝。 | 3/3 合格。保留 3 件、拒否 17 件。 | 3/3 passed. Three hold results and 17 refusals. |

## 按任务核查 / 用途別の記録 / Evidence by task

| 固定记录 / 記録 / Reports | 中文 | 日本語 | English |
|---|---|---|---|
| [RC146](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/83751818e086e62d0726502e746956684ba491aa/docs/validation/rc146-layer-transform-2026-12-29.zh-CN.md) | 裁剪子层补偿枢轴变化，旧层须从正确父层重裁 | 切り出し時の中心補正。旧レイヤーは親から再作成 | Crop pivot correction. Re-crop old layers from a verified parent. |
| [RC153](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6447ced69d52613b4a24df170d7f9afe33a5dc37/docs/validation/rc153-geometry-offset-2026-12-29.md) | 等高面采样修正，闭阈值例 60/64 → 64/64，分母不变 | 等高面の抽出を修正。分母を維持し同じ版で再評価 | Constant component preserved. Re-evaluate both sides with one evaluator. |
| [RC162](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6f5a7275f20da54e329a3ad7a81f5d38b7408031/docs/validation/rc162-resident-preview-2026-12-29.md) | 仅常驻预览预定行全落空时回退 | 常駐プレビューで予定行が全滅した場合のみ補完 | Fallback only when no scheduled resident sample is valid. |
| [RC166](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/77ab1806ebe836f4d1a099a42f8d087e65fc4988/docs/validation/rc166-recorded-roundtrip-2026-12-29.md) · [RC168](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9ecd4969e993794d981b83eeed0ea8d065cc4b7e/docs/validation/rc168-portable-asset-packing-2026-12-29.md) | 记录式 PLY 缺件拦截，写包核对绑定模型及删点字节 | 関連ファイルの欠落と保存時の本体・削除マスクの変化を検出 | Missing companions and altered bound model or deletion-mask bytes stop save. |
| [RC170](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0f8058efea10dcaca004e5020f28c2a8d8f1a9a7/docs/validation/rc170-cumulative-save-integrity-2026-12-29.md) · [RC171](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/888795fbb88ee6a85cbac6f51effabf34cac8fc4/docs/validation/rc171-recorded-companion-save-integrity-2026-12-29.md) | 合并验证，附件异常或取消后 40/40 可重试 | 保存失敗・取消後の再試行は 40/40 成功 | Combined guards. All 40 refused or cancelled cases retried successfully. |
| [RC176](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6be29b2ac6e2c3e76137228cf3d3d592bc130f65/docs/validation/rc176-source-crop-diagnostics-2026-12-29.md) | 三语区分非有限坐标、掩码和读取错误，不自动删点 | 非有限座標・マスク・読取エラーを区別。自動削除なし | Separate XYZ, mask and read errors. No automatic pruning. |
| [RC177](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3d217bccd8e4cf1884fbe9960aed9acb444d4d75/docs/validation/rc177-binary-row-filter-throughput-2026-12-29.md) · [RC178](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d1d65630ffc0dadddda3c866e9aad1eaed0f2ab0/docs/validation/rc178-large-filter-integrity-2026-12-29.md) | 定长二进制按行筛选，千万行例输出 8/8 逐字节一致 | 固定長バイナリの行抽出。8/8 バイト一致 | Fixed-width binary filtering without transforms. 8 exact outputs from 10,000,001 rows. |
| [RC179](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/64202f9c56e2135da5a2f886083f54435c6767c4/docs/validation/rc179-paged-cache-throughput-2026-12-29.md) | 三种合成样本冷建缓存中位耗时降 20.2%–33.4% | キャッシュ新規作成のみ。実機速度は未確認 | Cold cache builds only. Cache hits use the old path. |
| [RC182](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ae0538d819fe570cab34dd23b8184908bd4bda2d/docs/validation/rc182-ascii-ply-readback-validation-2026-12-29.md) · [RC183](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/967f38182901ff34dd3961b4e7cd61572c1c3e6f/docs/validation/rc183-ply-read-diagnostics-2026-12-29.md) | 可选工具查小型 ASCII 顶点文件行号。原生提示为元素记录序号 | 任意ツールは行番号、アプリは要素内の番号 | Optional small ASCII check gives file lines. Native errors use element records. |
| [RC184](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d51ca03c9a99b4570d65c6a1cef5071344114498/docs/validation/rc184-gaussian-reader-regression-2026-12-29.md) | 2DGS、3DGS 读取与变换导出，6 对输出相同 | 読込と変換出力を照合。描画は未検証 | Six matching output pairs. No rendering test. |
| [RC185](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b8be6f25912bbdf812ce8de0755f3a5450aab8f6/docs/validation/rc185-main-drift-handoff-2026-12-29.md) · [RC186](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/96991c06fb33580c836ba5348c77e96f20b4314f/docs/validation/rc186-training-fingerprint-handoff-2026-12-29.md) | 主线分歧及批次指纹。18 项中 10 项不同 | main との差分とバッチの照合。10/18 が異なる | Main divergence and batch fingerprints. 10 of 18 differ. |
| [RC187](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/f9bd1f8603be9fb0aa82c5e8861e942bafe583ea/docs/validation/rc187-psnr-metric-handoff-2026-12-29.md) | 完整 RC100 组按通道数汇总 MSE 后转 dB。旧平均值无法反推 | 完全な組のみ集計。平均 dB からは復元不可 | Complete RC100 groups only. Mean dB alone cannot recover pooled PSNR. |

## 采用前停手点 / 作業を止める条件 / When to stop

- **中文**　先备份可用程序、工程和同次导出的全部附件，另存副本重开核对。缺件、摘要或坐标不符即停。旧批次只在原环境通过核对后续跑，勿重签。RC185 的四处冲突属于 RC184 对当时 main 的检查。当前仍有 5 个重叠路径，整合须另获授权、重新比对并保留工作流、首次安装保护与三语日志。Windows 洁净构建、回滚、实际 GPU 分页和可见界面验收前，保留原程序。
- **日本語**　動作する版、プロジェクトと同時出力の付属ファイルを退避し、複製を再度開いてください。欠落、ハッシュ・座標の不一致は中止条件です。旧バッチは元環境で照合し、再署名しません。RC185 の競合 4 件は RC184 時点の記録です。現在の重複 5 パスは別途承認後に再確認し、ワークフロー、初回導入の保護と三言語の履歴を保持してください。Windows のクリーンビルド、復元と GPU 実画面のページングを確認するまで旧版を残してください。
- **English**　Back up the working app, project and matching companions. Reopen a separate copy. Stop on missing files, hash drift or misplaced layers. Resume old batches only after verification in their original environment. Never re-sign. RC185 found four conflicts against RC184. Recheck today's five overlapping paths under separate authorization before integrating. Preserve workflows, first-install safeguards and all three changelogs. Keep the old app until a clean Windows build, rollback and visible GPU paging pass.

[main 核对快照 · 比較対象 · Main snapshot](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/483c7cceffaa87a08112198d95be408fc20141b6) · `483c7cceffaa87a08112198d95be408fc20141b6`
