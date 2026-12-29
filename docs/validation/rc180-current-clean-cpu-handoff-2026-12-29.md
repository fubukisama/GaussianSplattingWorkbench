# RC180 · Linux CPU 源码交接 / ソース引き継ぎ / Source handoff

[RC179 固定源码 / ソース / Source](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/64202f9c56e2135da5a2f886083f54435c6767c4) · [155 项清单、实测与复跑步骤 / 記録 / Evidence](rc180-current-clean-cpu-handoff-2026-12-29.json) · [复核脚本 / 検証 / Checks](rc180-current-clean-cpu-handoff-2026-12-29.py)

## 中文

**建议采用 RC179 作为下一轮实机验收的源码。** RC180 增补洁净构建证据和可复跑检查。此次使用全新 Linux 构建目录，主程序、定向测试均重新编译并链接。5 项新增选测的 CTest 全部通过，另有 9 个工程用例通过。

- [RC176](rc176-source-crop-diagnostics-2026-12-29.md) 对已知的非有限坐标、掩码错误和短读分别提示。先备份原件，在副本上明确筛选后重试。取消、截短输入和已有目标保护均有实测。
- [RC177](rc177-binary-row-filter-throughput-2026-12-29.md) 优化固定宽度二进制 PLY 的按行筛选和原坐标导出。[RC179](rc179-paged-cache-throughput-2026-12-29.md) 在新建分页缓存时让仍完整留在缓冲区的叶节点直接写入。此前合成试验中，后者的冷构建耗时下降 20.2%–33.4%。本轮未重新测速，不能外推至缓存命中或实际设备。
- 在 Windows 验收时，保留上一个可用程序、工程包与配套文件。用独立副本测试三语诊断、删点另存、重开坐标和取消重试，再检查实际 GPU 视口的分页显示。未验证损坏工程的修复能力。

## 日本語

次の実機検証には RC179 の固定ソースを推奨します。RC180 は検証資料を追加しました。Linux で空のビルド先から再コンパイルし、追加の CTest 5 件と個別のプロジェクト試験 9 件が合格しました。

非有限座標やマスク不一致などで切り抜きが拒否された場合は、原本を保全し、コピーで対象行を確認してください。高速化の対象は固定長バイナリ PLY の行選択と元座標での出力、およびバッファ内に全点が残る葉のキャッシュ新規作成です。既存キャッシュの再利用や実機の速度は評価していません。

Windows では旧版と付属ファイルを含むプロジェクトを保管し、コピーで別名保存、再読込後の座標、中止と再試行、三言語の表示を照合してください。実 GPU でのページ表示は別途確認が必要です。

## English

Use the pinned RC179 source for the next device check. RC180 adds evidence and a regression driver. A fresh Linux build passed five additional CTest registrations and nine separate project cases.

Crop errors distinguish nonfinite coordinates, inconsistent masks and short reads where the cause is known. Preserve the originals and filter an explicit copy before retrying. Earlier speed measurements apply to fixed-width binary PLY row filtering and source-frame export, and to new page-cache builds for fully buffered leaves. This build was tested for correctness only.

On Windows, retain the last working program, project and companions. Check three-language diagnostics, Save As after deletions, coordinates on reopen, cancellation and retry on copies. Verify paged display separately on a real GPU.

## Linux x86-64 · Qt 6.8.2 · GCC 14.2

| Scope | Result |
|---|---|
| Source | `64202f9c56e2135da5a2f886083f54435c6767c4` |
| Native tree | `d2cf0fdbe39ee713d46662365ea3ac7c4975814e` |
| ELF SHA-256 | `c290980382d4dce6cd3ce8ae3f6e1ff0b5f67c45229a3cb7f8cb0af3426f9b8d` |
| Build | CMake 3.31.6, Ninja 1.12.1, 278 fresh objects. Application and native tests 163.3 s, four added targets 41.2 s. 243 compiler warnings, categories in JSON. |
| [RC172](rc172-final-clean-cpu-candidate-2026-12-29.md) | 35/190 registrations passed on the earlier RC171 source, with 5 nested fixture skips. |
| RC180 | 5/190 passed, 0 failed, 0 skipped. 185 unselected here. Same registration order. 150 registrations outside both selections. |
| #1 · #17 | `native_translation_catalog` checked 2,993 messages and 3,131 entries. `native_training_request_store` passed 10 persistence checks. |
| #154 · #157 · #168 | `native_coordinate_delivery_ui`, `native_viewport_locale_contract`, `training_input_summary` passed 2 + 4 + 17 body cases. Four unsupported QOpenGLWidget warnings. Hidden widgets, null context. |
| #148 partial | 8 selected `workspace_document` functions, 9 body cases with both sparse encodings. Excluded from registration totals. |
| Crop | 17 decisions × 3 languages. All 51 statuses, messages, input digests and 27 output digest entries matched RC176. |
| Filter | 8,197 rows. Exact 36-row sparse and 7,172-row dense output. Cancel at 49, retry, cancel at 99 over an existing target, truncated tail refused. |
| Cache | Page bytes and normalized index matched RC179 for dense, sparse, masked and mixed spill cases. CLI rebuild, cancel, retry returned 0, 3, 0 with the masked cache preserved. |

18 training source pins and the RC153 evaluator remain unchanged. Synthetic CPU data only. No Windows, visible GUI, GPU, training or field validation. No binaries uploaded, release or installation.
