# RC147 · 可选命令 / 任意コマンド / Optional tools

[扫描追溯 / スキャン記録 / Scan commands](./STRUCTURED_SCAN_TOOLS.md) · [几何与掩膜 / 幾何とマスク / Diagnostic commands](./validation/rc144-training-diagnostics-2026-12-29.md) · [本轮验收 / 今回の検証 / Test results](./validation/rc147-opt-in-tools-2026-12-29.json)

| 目的 / 用途 / Goal | 入口 / コマンド / Entry | 选项 / 設定 / Option |
|---|---|---|
| E57 | [`gsw-e57-structure`](../scripts/e57_provenance/README.md) | [`-DGSW_STRUCTURE_CROP=ON`](../scripts/e57_provenance/CROP.md) |
| Cyclone PTX | [`gsw-ptx-structure`](../scripts/ptx_provenance/README.md) | [`-DGSW_PTX_CROP=ON`](../scripts/ptx_provenance/CROP.md) |
| 3DGS / 2DGS | [`check_training_initialization.py`](../scripts/check_training_initialization.py) | `--backend 3dgs` / `--backend 2dgs` · `--fast-diagnostic` |
| 掩膜 / マスク / Masks | [`check_supervision_mask_bindings.py`](../scripts/check_supervision_mask_bindings.py) | [`--receipt` + `--expected-receipt-sha256`](./validation/rc142-mask-binding-preflight-2026-12-29.zh-CN.md) |

### 简体中文

按需独立使用。桌面程序沿用 RC135。Linux 扫描工具单独构建，默认只处理整站。保留原扫描、站号、未编辑的整站工作 PLY 和独立保存的摘要。先 `export` 和 `verify`。启用裁剪后，明确提供已保存的删点记录及摘要，或用 `--no-edits` 包含原始点。在已有父目录下新建 `--bundle`，用 `crop-create` 生成并另存 `lineageSha256`，再按原条件 `crop-verify`。旧裁剪无法补证。

几何命令默认全量检查，快速模式需显式开启。`geometry_pass_only` 仅说明每个训练视图都有初始点中心入画。几何退出 3 为 `not_checked`。独立掩膜命令退出 3 为 `hold`，绑定虽匹配，仍需人工确认来源、像素对齐和标签。退出 2 请检查缺项或冲突。两条命令均不应用掩膜、不批准训练或计分。

### 日本語

必要なコマンドだけを選びます。デスクトップは RC135 のままです。Linux 用のスキャンツールは個別にビルドし、既定ではスキャン全体のみを扱います。原本、スキャン番号、未編集の作業用 PLY、別途保管したハッシュで `export` と `verify` を行います。切り抜きを有効にした場合は保存済み削除記録とハッシュ、または元の全点を対象にする `--no-edits` を明示します。既存の親ディレクトリに新しい `--bundle` を指定し、`crop-create` の `lineageSha256` を別途保管して同じ条件で `crop-verify` を実行します。過去の切り抜きの来歴は証明できません。

幾何診断は既定で全件確認し、高速版は任意です。`geometry_pass_only` は各学習画像内に初期点の中心があることだけを示します。終了 3 は幾何診断では `not_checked`、独立したマスク照合では一致・要確認の `hold` です。出所、画素位置、ラベルを人手で確認してください。終了 2 は不足や不一致を確認します。どちらもマスクを適用せず、学習や採点を許可しません。

### English

Choose each tool independently. The desktop stays at RC135. Build the Linux scan tools separately. Cropping defaults to off. Keep the original scan, station number, unedited full station PLY and independently retained hashes. Run `export` and `verify`. With cropping enabled, supply saved deletions and their digest or explicitly choose `--no-edits` to include all original points in the selection. Use `crop-create` with a new `--bundle` under an existing parent. Keep `lineageSha256` separately and run `crop-verify` with the same inputs and selection. Historical crops cannot be certified retroactively.

Geometry defaults to full inspection. Fast mode is optional. `geometry_pass_only` means a point center projects into every training view. Exit 3 means `not_checked` for geometry. For the independent mask command, exit 3 means `hold` even when bindings match. Check origin, pixel alignment and labels manually. For exit 2, review missing inputs or conflicts. Neither diagnostic applies masks or authorizes training or scoring.

[RC135](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/77aae604ef0775f693f412e0b8f481edef70dbf5) · [RC145](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5b32ea82ffc5e7dd372853913f77e67dde7d7e38) · [RC144](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fc4b1775d20c074605ae0703221c5eec138372cc) · Linux CPU · CTest E57 3/3 + PTX 3/3 · [3DGS 5/5](../scripts/test_training_diagnostic_handoff.py) · [2DGS 5/5](./validation/rc147-opt-in-tools-2026-12-29.py)

Windows / GUI / GPU / 真实训练与实测精度 / 実学習・実測精度 / Real training and field accuracy · 未验证 / 未検証 / Untested
