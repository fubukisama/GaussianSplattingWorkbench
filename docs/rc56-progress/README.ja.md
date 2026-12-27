# RC56｜形状評価の記録を残し、Excel で比較する

[RC56 のソース](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/33973a649fc09af959c3d87b0f1b551335f23db1) · [コマンドと保存例（中国語）](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/GEOMETRY_COMPARISON.zh-CN.md) · [進捗一覧（中国語）](README.zh-CN.md)

同じ参照データに対して作成した評価リクエスト `A.json` と `B.json` を例にします。RC56 のリポジトリのルートで実行します。手順を先に確認したい場合は、[合成データの例](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/examples/geometry_comparison.py)を参照してください。

## 1．評価結果と実行記録を一緒に保管する

出力先には未使用のディレクトリ名を指定します。短い公開用ラベルを使い、個人名やパスは含めません。

```sh
python3 -B scripts/run_geometry_with_record.py A --config A.json --output-directory A
python3 -B scripts/run_geometry_with_record.py B --config B.json --output-directory B
```

各回のリクエスト、`report.json`、`distances.npz` と、[記録用コマンド](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/scripts/run_geometry_with_record.py)の標準出力を別々に保存します。両方の終了コードが 0 なら、[保存例の `collect_records`](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/GEOMETRY_COMPARISON.zh-CN.md) で標準出力の JSON をラベル別にまとめ、新しい `records.json` として保存します。報告書と評価コードの SHA-256、依存関係の記録は変更しません。終了コード 3 は評価が完了しても記録に不明な項目がある状態です。出力先を保管し、推測で補わないでください。

## 2．同じラベルで照合し、CSV を取り込む

```sh
python3 -B scripts/compare_geometry_reports.py --csv --evaluator-records records.json --report A A/report.json --report B B/report.json
```

[照合コマンド](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/scripts/compare_geometry_reports.py)の標準出力は UTF-8 です。標準エラーと分け、終了コードが 0 のときだけ新しい CSV に保存します。[保存例](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/docs/GEOMETRY_COMPARISON.zh-CN.md)では `open("xb")` で上書きを防ぎます。Excel の **データ → テキストまたは CSV から** を選び、UTF-8、区切り記号はコンマ、小数点は `.` に設定します。`label_text` と SHA-256 の列はテキストに指定します。先頭の `Label ` は表示用です。

| 照合の終了コード | 読み方 |
|---|---|
| 0 | 記録上の条件が一致。入力順に 1 件 1 行。 |
| 3 | 記録不足や有効な測定値の不足で判定不能。CSV は見出しのみ。 |
| 4 | 参照データ、閾値、サンプリング条件、評価コードの申告などに差異。CSV は見出しのみ。 |
| 2 | 入力エラー。引数とファイルを確認。 |

違いの確認には、同じ引数の `--csv` を `--json` または `--language ja_JP` に置き換えます。元の報告書は編集しません。

## 3．分母と欠測を確認する

双方向の RMSE は有限な距離だけで算出し、単位は `unit` です。各方向の `_samples`、`_finite`、`_missing` を確認します。`coverage_denominator` は欠測を含む評価範囲内の参照サンプル数です。閾値以下の数が `coverage_covered`、有限で閾値を超えた数が `coverage_finite_above_threshold` です。欠測は誤差ゼロとして扱いません。

被覆率から実面積は推定できません。申告の一致だけでは参照の独立性、点ごとの対応、実行環境の同一性、実測精度は保証されません。Linux CPU の合成例に基づく手順です。Windows、Excel、GPU での動作は未検証です。
