# RC48 ソースの引き継ぎと Windows 受け入れチェックリスト

2026-12-27 · [简体中文](rc48-windows-handoff-2026-12-27.zh-CN.md) · 日本語

**受け入れは未完了です。** 今回確認したのは公開ソース、マニフェストと既存の記録です。RC48 の Windows クリーンビルド、実行、パッケージ作成、インストール、ロールバックは未検証です。本書にインストーラーは付属しません。各段階に個別の承認が必要です。本書は実行、ダウンロード、端末の変更を許可するものではありません。

## 1　対象の特定

- [ ] [対象コミット](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bec24667a92107fa0fdb691f66d7b4a5e6656959) `bec24667a92107fa0fdb691f66d7b4a5e6656959`
- [ ] [Git ツリー](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/bec24667a92107fa0fdb691f66d7b4a5e6656959) `8d27e6a10028137226836d7f3861d12e6229c57f`

`cloud/gsw-rc48-20261227` は参照先です。RC47 から変更したのは README 4 件のみです。本書のコミット、進捗索引、独立候補をビルド入力に使わず、コミットまたはツリーが一致しなければ中止して対象を再確認します。

[プロジェクトの版](../../native/CMakeLists.txt#L1-L19)は `0.3.9`、[マニフェスト](../../native/build_manifest.json)は `0.3.9-native-preview`、日付は `2026-10-29` です。[従来のプレビュー案内](../../README.ja.md)は `f4b5886` を指し、[ビルドスクリプト](../../scripts/build_native.ps1#L1-L17)の既定のパッケージディレクトリ名には `0.3.1` が残っています。これらの表記だけでは RC48 を特定できません。

## 2　依存関係の事前確認と承認後の記録

- [ ] **ツールチェーン。** [プロジェクト定義](../../native/CMakeLists.txt#L1-L36)は CMake ≥ 3.24、C++20、Python 3 インタープリターを要求します。[Windows ワークフロー](../../.github/workflows/native-windows.yml#L398-L440)は Windows Server 2022、MSVC 2022 x64、Qt 6.8.3（`win64_msvc2022_64`）、Python 3.12 を指定します。[ランタイム資料](../WINDOWS_NATIVE_RUNTIME.md)の 3.12.14 は参考環境の値です。実際の Windows SDK、コンパイラー、CMake、CTest、Python のパッチ版と入手元を記録します。
- [ ] **開発パッケージ。** Qt ≥ 6.8 の Concurrent、Core、Gui、Widgets、OpenGL、OpenGLWidgets、Svg、LinguistTools、基本翻訳とテスト用の [Test](../../native/CMakeLists.txt#L1262) を確認します。[コーデック関連](../../native/CMakeLists.txt#L111-L117)は zlib、zstd、libE57Format 3.x（≥ 3.2）、Xerces-C です。[Windows 構成](../../.github/workflows/native-windows.yml#L498-L525)の `x64-windows-static-md` だけでは版を特定できません。[ビルド資料](../../native/README.md#local-windows-build)に従い MSVC ツールセットが共通であることを確認し、vcpkg のリビジョンと各ポートの版も記録します。
- [ ] **テスト環境。** [検証用依存関係](../../scripts/requirements-native-checks.txt)の NumPy ≥ 1.24、plyfile ≥ 1.0、Pillow ≥ 9.5、trimesh ≥ 4.0 は下限です。moderngl 5.13.0、glcontext 3.1.0 は固定です。[構成時の確認](../../native/CMakeLists.txt#L755-L764)では CMake が選んだ Python で NumPy と Pillow を読み込みます。[LAS の独立検証](../../native/tests/las/requirements.txt)は laspy 2.6.1、lazrs 0.7.0 です。解決された版と入手元のハッシュを残します。3DGS、2DGS、外部再構成の環境は別に扱い、今回は起動しません。

## 3　クリーンビルドとデータ保護

- [ ] 承認済みの隔離環境で、変更のないソースと新しい空の出力先を使います。空き容量を確認し、古いキャッシュ、オブジェクトやパッケージがあれば中止します。権限不足でも中止します。[ローカルスクリプト](../../scripts/build_native.ps1#L640-L669)はキャッシュを再作成する場合があり、[同名のパッケージディレクトリを置き換え](../../scripts/build_native.ps1#L721-L733)、[テストも実行](../../scripts/build_native.ps1#L695-L712)します。読み取り専用の事前確認には使えません。
- [ ] ジェネレーター、アーキテクチャ、構成、最適化フラグ、依存関係の版、`GSW_RELEASE_DATE` を記録します。Windows ワークフローの VS 2022 x64 [Release](../../scripts/trace_native_ci_build.ps1#L1-L9) とローカルの既定の Ninja / RelWithDebInfo は別記します。`BUILD_TESTING=ON` を維持し、[メインターゲット](../../native/CMakeLists.txt#L161) `GaussianSceneWorkbench` を照合します。構成、コンパイル、リンク、テスト検出と実行を分けて記録します。テスト 0 件、スキップ、時間切れ、メインターゲットのみのビルドを全件合格に含めません。
- [ ] まず既存のインストールに影響しない環境で合成プロジェクトを使います。実機引き継ぎの別途承認後、利用者が編集の保存とバックグラウンド書き込みの停止を確認します。[プロジェクト](../PORTABLE_PROJECTS.md)、設定、原モデルと写真、校正情報、レポート、履歴、チェックポイントを独立してバックアップします。旧 `.gsw.json` と同名の `.files` は一組で保存します。復元先でハッシュを確認し、原本にテスト結果を書き込みません。[ハードリンク](../../native/README.md#photo-backups-and-test-splits)は内容を共有します。実行中のプロセスやローカルの学習環境は同梱されません。

## 4　既存の記録に基づく再検証項目

以下の結果は各版に固有です。RC48 の実績には算入しません。テストの別途承認後、同一の候補バイナリと事前に固定した合成入力で項目別に記録します。

- [ ] [RC26](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) の [Linux 事前確認](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a/docs/validation/rc26-clean-rebuild-2026-12-26.md)では、CMake、Qt 開発部品、E57Format の不足により構成前に停止しました。[後の独立ビルド](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a/docs/validation/rc26-linux-build-2026-12-26.md)では主プログラムのコンパイルとリンクが完了しました。Release の実際の指定は `-O0 -DNDEBUG` です。写真レビューは原版 8/12、テストオブジェクトのみ差し替えた版 12/12 です。LAS/LAZ は 2 回とも手動介入が必要でした。初回と再検証の両方を残します。
- [ ] [RC34](rc34-2026-12-27.zh-CN.md) は Linux の増分ビルドで、アプリの 14 項目を延べ 23 回確認した結果は **20/23** でした。旧 #126 の最適化なしの全体表示は 11,216 ms で、[上限 10,000 ms](../../native/CMakeLists.txt#L1676-L1683) を超えました。[全体表示の時間](../../native/src/MeshRenderingSmokeTest.cpp#L506-L515)と CTest のプロセス制限 60 秒は別記します。旧 #56 の既定保存は直接パスで 3/3、親階層にシンボリックリンクを含む場合は **0/2** です。承認済みの既存の試験データで、旧プロジェクトの保護、表示内容と終了コードを確認します。条件が整わない場合は未実施とします。
- [ ] [RC35](rc35-2026-12-27.zh-CN.md) の Linux でのプロセス監視は全 44 件中 29 件合格、失敗 0 件、Windows 専用 15 件はスキップでした。[process_supervisor](../../native/CMakeLists.txt#L2082) でプロセスツリー、永続的なプロセス識別、バッチ制御を確認します。模擬タスクのマルチバイト文字を含む分割ログ、キャンセル、最終行が `done` でも終了コードが非ゼロになる場合を確認し、誤った成功表示や既存結果の上書きがないことを記録します。未保存の合成プロジェクトの終了と復元も別途確認します。
- [ ] **Linux CPU の合成試験。** [RC44](rc44-2026-12-27.zh-CN.md) の写真準備と再読込は 17/17。[RC45](rc45-2026-12-27.zh-CN.md) の形状レポートの従来項目は 9/9 一致し、両側の抽出情報は別途確認しました。[RC46](rc46-2026-12-27.zh-CN.md) の正常応答は 36/36、上書き拒否の応答は 12/12。CP932 はパイプでの試験のみです。[RC47](rc47-2026-12-27.zh-CN.md) は統計 16/16、レポートと距離アーカイブは各 6/6 一致しました。入力ハッシュ、単位、順序、欠測を含む分母、3 言語と日本語・中国語を含むパスを確認します。学習用ソース 18 件のフィンガープリントを照合し、ロックされたチェックポイントの制約を維持します。
- [ ] [以前の Windows レビュー](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a157012f541a52be383e1ece8f83819955c9d8c9/docs/validation/rc26-windows-review-2026-12-26.zh-CN.md)は静的な確認のみです。[2 台用の計画](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cdf3aefe0e500e174692b5c2eccfb52739633c70/docs/WINDOWS_ACCEPTANCE.zh-CN.md)と[照合スクリプト](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cdf3aefe0e500e174692b5c2eccfb52739633c70/scripts/check_windows_acceptance.py)の登録対象は RC24～26 に限られ、RC48 のツリーにこのスクリプトはありません。RC48 専用の計画と独立した試験プロジェクトは別途承認が必要です。該当項目を引き継ぎ、版ごとの差分を追加し、各端末で実行ファイルと入力のハッシュを確認します。過去の 1 台 115 項目をそのまま流用できません。ウィンドウ、描画、実 GPU、実際の学習、実物に対する精度は未検証です。

## 5　引き継ぎ記録と判定

- [ ] ビルド証跡に、パッケージ内の `bin/Gaussian Scene Workbench.exe` の SHA-256、[対応ソースのマニフェスト `source-manifest.json`](../NATIVE_SOURCE_DISTRIBUTION.md)と[ファイルごとのハッシュ](../../scripts/write_native_source_manifest.ps1#L20-L35)をひも付けます。パッケージ全体、ランチャー、Setup のハッシュは区別し、該当する方針に従って署名と信頼性を確認します。不足や不一致があれば保留します。
- [ ] [管理型インストール](../NATIVE_UPDATES.md)では固定ランチャー、`current.json`、実際の EXE とロールバック可能な版を照合します。[固定ディレクトリ型 Setup](../WINDOWS_INSTALLER.md) では専用ディレクトリと EXE に直接つながる起動先を照合します。デスクトップ、スタートメニュー、既存のピン留め先を記録します。インストール、切り替え、ロールバック、[一般公開](../NATIVE_CI.md)は個別に承認を受けます。一般公開には同一の `main` コミットに対する Native Windows、Native Security、Windows Installer、Native Auto Update の全検証結果を照合し、署名と完全性の要件を維持します。

端末と構成ごとに分け、各項目に状態を一つだけ記入します。4 種類の件数の合計は計画件数と一致させます。再検証は別記し、初回の結果を残します。内部の証跡には管理番号だけを使い、個人のパス、認証情報や利用者データは公開記録に含めません。

```text
実施 ID | UTC | 承認範囲 | コミット | ツリー | 端末 ID と OS 版 | ツールと依存関係の一覧のハッシュ | 構成とフラグ
項目 | 入力と計画のハッシュ | EXE とパッケージのハッシュ（SHA-256） | 期待値 | 実測値と終了コード | 合格/失敗/スキップ/未実施 | 証跡 ID
集計 | 計画件数 | 合格 | 失敗 | スキップ | 未実施 | 保留理由 | バックアップ復元結果 | 復帰先の版 | 判定
```
