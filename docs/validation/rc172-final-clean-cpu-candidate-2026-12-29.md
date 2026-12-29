# RC172 · Linux CPU 干净构建 / クリーンビルド / Clean build

[RC171 固定源码 / 対象ソース / Source](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/888795fbb88ee6a85cbac6f51effabf34cac8fc4) · [35 项明细与命令 / 全項目と手順 / Checks and commands](rc172-final-clean-cpu-candidate-2026-12-29.json) · [保存保护 / 保存の保護 / Save integrity](rc170-cumulative-save-integrity-2026-12-29.md) · [附件 / 付属ファイル / Companions](rc171-recorded-companion-save-integrity-2026-12-29.md)

## 中文

**本次从空目录编译了 RC171 的 Linux 主程序，35 项定向 CTest 首轮通过。** 共注册 190 项，未选 155 项。内部跳过 5 个依赖外部样本的用例。沿用已核验的 SDK，应用和测试对象全部新建。没有发布二进制或安装程序。

实际工程交接时，保留最后可用的包、同次导出的 PLY 和相机附件，停止其他写入后另存新副本。重开副本，检查相机身份、删点和图层位置。不能自动恢复已损坏的存档。Windows、可见界面、GPU、真实训练和实测精度仍需另行验收。

## 日本語

RC171 の Linux アプリを空のビルドディレクトリからコンパイルしました。登録済み 190 項目のうち、選定した 35 項目が初回で合格しました。155 項目は未実施で、外部サンプルを必要とする内部の 5 ケースはスキップしました。検証済み SDK を使用し、アプリとテストのオブジェクトはすべて新規作成しました。

最後に開けた保存版と同じ出力の原本を残し、他の書き込みを止めて別名保存します。コピーを開いてカメラ、削除記録、配置を照合してください。破損済みの保存版は復元できません。Windows、実画面、GPU、実学習、現場精度は未検証で、未導入・未リリースです。

## English

A fresh Linux build of RC171 passed the 35 selected CTest registrations on its first run. The other 155 registrations were unselected. Five nested cases skipped for lack of external samples. The SDK was reused. All application and test objects were newly compiled.

Keep the last good package and all original companions. Stop other writers, save under a fresh name and reopen to check cameras, point edits and layer placement. This cannot restore previously damaged archives. No Windows, visible GUI, GPU, training or field validation. No release or installation.

## Linux x86-64 · CPU · Synthetic

| Check | Result |
| --- | --- |
| [RC156](rc156-cumulative-clean-linux-2026-12-29.md) / [RC158](rc158-las-independent-and-paired-geometry-2026-12-29.md) / [RC160](rc160-cpu-regression-2026-12-29.md) selections on this build | 12 + 5 + 18 distinct registrations, 35 passed, 0 failed, 0 skipped at registration level, 28.14 s |
| Nested checks, already included above | 396 Qt body passes, 5 skips in 22 executables with Qt totals, 98 Python unittest passes, independent LAS/LAZ codec readback 25 |
| Portable project, included above | 33/33 Qt body cases, including in-place and Save As model/mask changes |
| New application ELF | 20/20 crop axis cases (8 accepted, 12 expected refusals), 10/10 cache and crop cases including cancellation and retry |
| Separately linked [mixed](rc170-cumulative-save-integrity-2026-12-29.cpp) / [companion](rc171-recorded-companion-save-integrity-2026-12-29.cpp) probes | Mixed failure preserved package and checkpoint. 44/44 companion cases, 40 protected retries, 12 post-preflight updates. Both outputs matched the earlier probe digests. |

**内部跳过 / 内部スキップ / Nested skips** — real Gaussian bake, real SPZ round trip, GPU-trained PLY measurement/export, real Full Mip artifact and external camera bundle. The [receipt](rc172-final-clean-cpu-candidate-2026-12-29.json) lists all 35 names, commands and results, skip reasons, tool and wheel hashes, target hashes and build instructions. The RC156 LAS failure remains in that historical record. This run used the verified offline laspy and lazrs wheels from the outset.

CMake 3.31.6 · Ninja 1.12.1 · GCC 14.2.0 · Qt 6.8.2 · Python 3.12.16. A fresh native tree plus verified supporting inputs gave 1,147 unchanged files. The build linked 31 requested executables from 326 new compiled objects. The 247 compiler warnings include 193 missing-field-initializer and 37 misleading-indentation warnings. No build type or optimization flags were added. No performance claim.

- Source commit `888795fbb88ee6a85cbac6f51effabf34cac8fc4`
- Source tree `60a6c4f4c63769d0cb16bb9097fb9d1c47e089fe`
- Native tree `0bdde2af962be5ec8481ae67e4c9afb2ea51ed58`
- Application ELF SHA-256 `5b9747569ec2bb375a8e63fa0d2899a433dd90a14d2e4549fa6cb2a1f7b838cd`
- RC153 evaluator blob `5f49e9ad99ad9e13da16318e6ea8cc7ca910f97a` · 18 training source pins unchanged
