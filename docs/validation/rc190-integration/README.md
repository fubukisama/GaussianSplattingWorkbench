# RC190 integration / 云端整合 / クラウド統合

[Snapshot and decisions / 分支与取舍 / ブランチと判断](inventory.json) · [Main](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/483c7cceffaa87a08112198d95be408fc20141b6) · [RC190](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b2d719f2ed52e855105356610bae43f9232d100c) · [Original Linux checks](../rc188-cycle6/README.md)

**English** — The audited snapshot has 307 cloud names. 233 resolve to ancestors of RC190 or RC190 itself. The other 74 add 138 distinct commits outside RC190 and main. These are history counts, not feature counts. No cloud branch is deleted. Changes are grouped by final behaviour, not by replaying all experimental patches. This is a source inventory, not an acceptance or release certificate.

**中文** — 307 个云端分支中，233 个指向 RC190 本身或它的祖先。其余 74 个分支去重后有 138 个提交不在 RC190 和主线中。按最终行为整合，不按分支数量重复应用相同改动。清单记录代码取舍，不是验收、发布或安装证明。

**日本語** — 307 ブランチのうち 233 は RC190 本体または祖先です。残り 74 には RC190 と main の外側に 138 件の固有コミットがあります。重複パッチを適用せず最終挙動で統合します。これはソースの記録であり、受入・公開・インストールの証明ではありません。

## Decisions / 取舍 / 判断

- `integrate-*` (38): retain applicable behaviour, observers or tools once. Keep RC190's stricter geometry comparator and its stdout interface. Retain the existing Windows test inputs, marker sizes, deadlines and assertions; Linux Qt prerequisites are Linux-only. Preserve full Qt hashing by default; OpenSSL 3 is an optional build-time provider only.
- `guarded-training-patch` (2): forward-only changes from RC36 and RC137 for both Gaussian backends. Conflicting explicit resolution inputs are rejected before scene construction. Initialization coverage retains float32 operation order and conservative near-plane classification. These source changes are deliberately included in the existing fingerprint scheme.
- `test-only-*` (1): keep the crop boundary and cancellation probes, not the mixed-format read-buffer experiment. `retain-*` (3): prefer the cumulative snapshot alert, the current geometry comparator and the original small-marker camera test. Do not enlarge acceptance landmarks.
- `hold-*` (4): no default switches to RC128 row parsing (11-column elapsed-time regression), RC83 PTX buffering (one out of four RC85 gates), or RC88/89 E57 synchronous full-file reads (UI cost on adoption and reopen; Linux provider does not resolve Windows latency). The original reports and sources stay linked by immutable commit in the inventory.
- `reference-only` (90): original measurements, examples, prior progress indexes and archived harnesses. Do not import previously generated logs or apply historical source patches blindly.

## Compatibility / 兼容 / 互換性

Keep the original application, data and companions. Resume locked batches only under their exact original training sources; never re-sign identities. A PLY is not a full optimizer checkpoint. Software OpenGL and CPU tests do not certify physical GPU paging, CUDA training or performance on user datasets.

保留旧版及原始资料。锁定的训练批次须在来源匹配的旧环境中恢复，不改签指纹。PLY 不含完整优化器状态。软件 OpenGL 与 CPU 检查不代表实体 GPU 分页、CUDA 训练或真实数据集性能。

旧版と元データを保存してください。固定済みの学習は元の構成でのみ再開し、識別値は書き換えません。PLY は完全な最適化状態ではありません。ソフトウェア OpenGL と CPU の検証は実 GPU のページング、CUDA 学習や実データ性能を保証しません。
