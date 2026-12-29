# RC144 · 只读诊断对照表 / 読み取り専用診断の見方 / Read-only diagnostic guide

**先看命令名和 JSON 状态，再看退出码。** 几何检查的 3 表示未能检查，掩膜复核的 3 表示匹配后仍需人工确认。两项都不会启动或批准训练。

**コマンド名と JSON の状態を先に確認してください。** 終了コード 3 は幾何診断では未確認、マスク照合では一致・要確認です。どちらも学習を許可したり開始したりしません。

**Read the command name and JSON status together.** Exit 3 means the geometry check could not finish, or the mask bindings match and still need review, depending on the command. Neither command authorizes or starts training.

## 运行 / 実行 / Commands

在可信源码根目录逐条执行。示例为 POSIX shell，按实际任务选择 `3dgs` 或 `2dgs` 和分辨率，`1` 保留原尺寸。第一条默认完整检查。第二条是可选的快速替代命令。第三条独立运行。  
信頼できるソースのルートで個別に実行します。実際のバックエンドと解像度を指定します。原寸は `1` です。1 番目は通常の全件確認、2 番目は任意の高速版、3 番目は独立した照合です。  
Run each selected command separately at the trusted repository root. Use a Python environment with NumPy, Pillow and any required format reader such as plyfile. Match the job backend and resolution. Use `1` for original size. Choose the first command for the default full check or the second to opt into fast mode. Run the third independently. Language options are `zh_CN`, `ja_JP`, `en_US`.

| 变量 / 変数 / Variable | 对应材料 / 指定するもの / Input |
|---|---|
| `DATASET` | 固定相机目录或 JSON 绝对路径 / 固定カメラのディレクトリまたは JSON の絶対パス / Absolute managed directory or camera manifest |
| `IDENTITY` | 原导入回执的 `dataIdentity` / 元のインポート記録の値 / Saved import identity |
| `SUPERVISION` | 当前监督清单绝对路径 / 現在の教師データ定義の絶対パス / Absolute path to the current `gsw.quality_supervision/1` manifest |
| `REVIEW` | [独立记录格式与示例](rc142-mask-binding-preflight-2026-12-29.zh-CN.md) / 別途確認済みの記録の絶対パス / Absolute path to independently reviewed `gsw.reviewed_mask_bindings/1` JSON |
| `REVIEW_SHA256` | 复核时另存的记录原始字节摘要 / 確認時に別途保存したファイルのハッシュ / Separately retained SHA-256 of the receipt bytes, 64 lowercase hex digits |

```sh
python3 -I -B scripts/check_training_initialization.py --dataset "$DATASET" --expected-identity "$IDENTITY" --backend 3dgs --resolution 1 --language zh_CN
```

```sh
python3 -I -B scripts/check_training_initialization.py --dataset "$DATASET" --expected-identity "$IDENTITY" --backend 3dgs --resolution 1 --language ja_JP --fast-diagnostic
```

```sh
python3 -I -B scripts/check_supervision_mask_bindings.py --dataset "$DATASET" --supervision "$SUPERVISION" --receipt "$REVIEW" --expected-receipt-sha256 "$REVIEW_SHA256"
```

## 如何处理 / 判断と対応 / Decisions

| 命令 / 種類 / Check | Exit · JSON | 中文 | 日本語 | English |
|---|---|---|---|---|
| Geometry | 0 · `geometry_pass_only` | 每台训练相机至少有一个初始点中心入画。训练仍未验证。 | 各学習カメラに初期点の中心が少なくとも 1 点入ります。学習可否は未確認です。 | At least one center projects into every training view. Training remains unverified. |
| Geometry | 2 · `rejected` | 查 `rejected_views`。核对相机后方、近裁剪、画幅外及位姿单位。 | `rejected_views` で背面、近クリップ、画面外を確認し、姿勢と単位を見直します。 | Inspect `behind`, `near` and `outside` reasons. Verify poses, units and bounds. |
| Geometry | 2 · `needs_input` | 补核初始化范围。缺证据时不能推断零覆盖。 | 初期化範囲を確認します。点が見えないとは断定できません。 | Check the initialization bounds. Coverage is unknown. |
| Geometry | 3 · `not_checked` | 复核导入身份及依赖。快速复核不一致时用第一条重查。 | データの識別情報と依存関係を確認します。高速版の照合不一致時は通常版で再確認します。 | Verify identity and dependencies. For `initialization_reference_mismatch`, repeat the full check. |
| Fast | 130 · `not_checked` | 已取消，勿引用部分计数。 | 中止しました。途中の数値は使いません。 | Cancelled. Discard partial counts. |
| Mask | 3 · `hold` | 绑定一致。人工核实下列来源与对齐条件。 | 対応は一致。出所と位置合わせを人手で確認します。 | Bindings match. Keep training and scoring on hold for review. |
| Mask | 2 · `rejected` | 查 `code`、`differences` 及成员缺漏，保留原件。 | エラーコード、差分、過不足を確認し、原本を保持します。 | Check the code, differing fields and missing or extra views. Preserve originals. |

参数错误、缺少 JSON 或无法解读结果时均按未核实处理。 / 引数エラーや JSON の欠落・解析失敗は未確認として扱います。 / Treat usage errors and missing or unreadable JSON as unverified.

## 复核范围与隐私 / 確認範囲とプライバシー / Scope and privacy

- **中文**　几何检查仅测点中心，沿用归一化训练单位的 0.2 近裁剪，不判定遮挡、掩膜、实测颜色或渲染质量。快速模式复算首台和所有失败相机，其余通过视图各用一个可见点复核。掩膜核对限原图网格的训练视图，额外配准或权重超出范围。请独立核实裁剪、缩放、逐像素对齐、标签定义和无效区域来源。禁止凭黑色猜测缺测。若记录与摘要一起被替换，仅能确认与新声明一致。保留旧记录，不要从待查文件直接生成期望值。输出含相对图名、视图 ID 或摘要，分享前须脱敏。
- **日本語**　幾何診断の対象は点の中心です。正規化した学習座標での近クリップは 0.2 のままです。遮蔽、マスク、実測色や描画品質は確認できません。高速版では最初のカメラと全失敗カメラを全点で、残る各カメラを可視点 1 点で再確認します。マスク照合は学習用原画像の画素配置に限定し、追加の位置合わせや重みは対象外です。切り抜き、拡縮、画素位置、ラベル定義、無効領域の根拠を原資料で確認してください。黒を欠測と決めつけないでください。記録とハッシュを同時に差し替えると出所は保証できません。照合対象から期待値を作らず、元の記録を残してください。出力を共有する前に相対画像名、ビュー ID、ハッシュを伏せてください。
- **English**　Geometry checks center projections with the existing 0.2 near plane in normalized training units. Occlusion, masks, measured color and rendering quality remain unverified. Fast mode fully rechecks the first view and all rejected views, then one visible center per other accepted view. Mask comparison covers the original training image grid only, excluding additional registration or weights. Review crop, scaling, pixel alignment, label meanings and invalid-region provenance independently. Black can be valid. A replacement receipt and matching digest cannot authenticate each other. Preserve the earlier record and avoid deriving expected values from the material under review. Redact relative image names, view IDs and digests before sharing.

## 验收 / 検証 / Evidence

[五组合成对照 / 合成テスト / Integration test](../../scripts/test_training_diagnostic_handoff.py) · [逐项记录 / 記録 / Results](./rc144-training-diagnostics-2026-12-29.json)

| 场景 / 条件 / Synthetic case | Full = fast | Mask |
|---|---|---|
| 原声明 / 元の記録 / Control | 0 · geometry_pass_only | 3 · hold |
| 掩膜互换 / 入れ替え / Swapped masks | 0 · geometry_pass_only | 2 · rejected |
| 无范围 / 範囲なし / Missing bounds | 2 · needs_input | 3 · hold |
| 几何命令引用旧身份 / 古い識別情報 / Stale geometry identity | 3 · not_checked | 3 · hold |
| B 相机画幅外 / 画面外 / Outside B | 2 · rejected | 3 · hold |

B 相机的真实准备入口仍拒绝并保留原件，未创建目标目录。 / B の実際の準備処理は出力を作成せずに拒否しました。 / Preparation refused B with `camera_no_visible_initialization` and created no output directory.

| Linux CPU · 合成 / 合成 / Synthetic | 结果 / 結果 / Outcome |
|---|---|
| Geometry CLI + inspection · mask CLI · supervision + plan | 15/15 · 13/13 · 9/9 |
| RC135 cross-check (overlap) · combined test | 8/8 · 1/1 (5 cases, 15 CLI invocations) |
| 旧回归初次 / 初回 / Original regression first run | 41/43 · 2 × `ModuleNotFoundError: plyfile` |
| 仅复测两项 / 2 件のみ再試験 / Only the two affected cases, verified plyfile 1.0.3 | 2/2 |
| 来源指纹 / ソース識別 / Source pins | 18/18 · RC135 ↔ RC144 · same plan, camera contract and 3DGS/2DGS checkpoint identities |

[RC139 既往实测 / 前回の測定 / Earlier timings](rc139-inspection-only-optimization-2026-12-29.zh-CN.md) · 262,147 × 32, median 1,672.60 → 608.74 ms (6 pairs). RC144 未重测耗时，小样本或全失败可能变慢。 / RC144 では再計測していません。小規模や全件失敗時には遅くなる場合があります。 / No RC144 timing claim. Small or all-rejected workloads may run slower.

无真实训练、Windows、GUI、GPU、安装或发布验收。 / 実学習、Windows、GUI、GPU、インストール、リリースは未検証です。 / No real training, Windows, GUI, GPU, installation or release testing.

[RC135](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/77aae604ef0775f693f412e0b8f481edef70dbf5) · [RC139](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5a9537d15bbb2d10f09f8fa2d8a436ceafa9e466) · [RC142](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/f4c5caca3ca3c3c55c1f9a1ac186d0072fe031fb)
