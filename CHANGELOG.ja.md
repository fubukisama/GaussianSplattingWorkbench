<div lang="ja">

# 変更履歴

[English](CHANGELOG.md) · [简体中文](CHANGELOG.zh-CN.md) · [日本語](CHANGELOG.ja.md)

Gaussian Splatting Workbench の利用者向け変更を新しい順に記録します。今回の補記は
2026-10-23～30 の要約であり、それ以前の全変更を復元したものではありません。
日付は日本時間です。[完全なソース履歴](https://github.com/fubukisama/GaussianSplattingWorkbench/commits/main/)。

**状態の意味：** **実装済み**はリンク先のソース変更が存在することを示します。
全検証の完了、公開 Release、特定の PC へのインストールを意味しません。それぞれ
対象バージョン固有の証拠が必要です。公開 Windows プレビューは[入手ガイド](README_RELEASE.md)、
管理方式のインストールは[更新・ロールバック](docs/NATIVE_UPDATES.md)を参照してください。
CI 成果物やローカルプレビューの配布は、自動的に公開 Release にはなりません。

今後の利用者向け機能の追加・変更・修正は、同じ変更内で三言語の履歴を更新し、
対象機能、制限、検証または配布状況を記載します。実装・検証・公開・インストールは
それぞれ別の状態として扱います。

## 2026-12-14

- [写真の位置合わせ表示の操作に関する実装](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0eba8241d64d86f22c5cd5738c6901e8ed7c55b5)

- **写真の位置合わせ表示の操作。** 3DGS・2DGS ともに撮影位置の切り替わりの間も写真とモデルが一緒に動きます。シーンの中心が遠い場合に、自由視点で選んだ写真が表示されない問題も修正しました。「オブジェクトを中心に回転」では左ドラッグで周回し、右ボタンで左右にドラッグしたときだけロールします。「地形ナビゲーション」では水平を保ち、右ドラッグで旋回します。中ボタンまたは Ctrl+左ドラッグでパンします。写真全体の表示、厳密な表面投影、カメラの較正値、モデルファイル、学習は変更しません。[実装](native/src/NativeViewport.cpp)

## 2026-12-13

- 「写真を表示」の既定を**写真の位置合わせ表示**に変更しました。撮影時のカメラにモデルと写真全体を合わせます。回転すると近い視点の写真に切り替わります。写真を固定すると、モデルと一緒に移動、回転、拡大縮小できます。写真を表示する前に青枠で範囲を示します。カメラ位置に移動したときは、幅の狭いビューでも写真全体が収まります。従来の中央表示は「シーンに写真全体を表示」、深度の確認には「厳密な表面投影」を選択できます。3DGS・2DGS 共通で、カメラ姿勢や元データは変更しません。[従来の表示](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a1a9faae962d1bd321870fac0d1c6c87e421358f)

- **再構築の品質確認**：写真一覧の 6 列は言語と文字サイズに合わせて見出しの幅を調整します。列幅の手動調整と横スクロールも可能です。入力・登録済み・未登録・学習用画像の件数を常時表示し、「データセットと診断」をクリックするかスペースキーを押すと、パス、一覧の出典、受け入れ理由が表示されます。狭いウィンドウでも大きな文字で写真の行を確認でき、カメラ位置への移動後は集計表示に戻ります。読み取り専用で、3DGS・2DGS などの学習入力や判定基準は変わりません。 [従来のレイアウト](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a1a9faae962d1bd321870fac0d1c6c87e421358f)

## 2026-12-12

- **シーンに写真全体を表示**では、検証済みの写真を元の縦横比で表示します。視点に合わせて自動で切り替えたり、写真を固定したりできます。ガウスの形に沿った変形や周辺色による穴埋めは行いません。自由視点ではカメラ表示やトラックボールが前面の写真に重なりません。不透明度の既定値を 50% から **100%** に変更しました。不透明度を下げるか背面に表示してモデルと比較できます。深度に合わせる場合は「厳密な表面投影」を選択してください。3DGS・2DGS 共通で、元画像、カメラ姿勢、モデルは変更しません。[従来の表示](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01456391ba2bcafc25c228e39490e556efb4dfd5)

- **ウィンドウ幅に応じたレイアウト**：ツールバーは一部のラベルをアイコン表示に切り替えてから、収まらない項目を「その他の操作」にまとめます。ブラシ半径のラベルと入力欄は一緒に移動します。左右のパネルはシーンの表示幅を確保し、長いパスを折り返します。下部パネルは空のときはコンパクトにし、タスク・学習・ログの内容に合わせて高さを調整します。手動で変更した寸法は保持し、レイアウトのリセットで自動調整に戻せます。高さの限られたビューポートではツールを再配置し、選択時の説明を短縮します。ショートカットの詳細はビューポートの詳細画面で確認できます。モデルデータ、カメラ姿勢、学習設定は変わりません。[変更前のワークスペース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01456391ba2bcafc25c228e39490e556efb4dfd5)
- **レンダリングツールバー**：「カメラを表示」の隣にある「写真を表示」は、行全体に余裕があればラベルも表示します。幅を狭めると、まず写真のラベルを隠し、収まらないボタンはまとめて展開できるようにしました。写真の切り替えとメニューの矢印は別々の領域に配置し、SH 表示の矢印は上下中央に揃えました。ショートカット **Ctrl+Shift+I** と表示モードは変わりません。[変更前のツールバー](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4f15c3390ea6aa6cb31e0c977bd4bb80b7524aad)
- 3DGS・2DGS シーンでズーム、オービット、パンを行うと、参照写真の一部が欠けたり、全体が消えたりする問題を修正しました。背面表示では手前のモデルを引き続き確認できます。厳密な表面投影、カメラのキャリブレーション、元ファイルは変更しません。Windows の切り出し検証で、一時 PLY ファイルを削除前に解放するようにしました。[従来の参照写真の実装](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e93e3a97ad670f559ef3741586c323f2ded14e32)
- **視点移動中の写真の重ね合わせ。** 「写真を表示」が有効なときはドラッグ中も視点に合わせて写真が切り替わり、照合後に「カメラの写真」の選択も更新されます。「現在の写真を固定」では写真を固定したまま視点を移動できます。参照写真の全体表示では、測定された表面と背景の平面を分け、前景が奥行きの境界を越えて引き伸ばされるのを防ぎます。新たに見える縁は色の近い低コントラストの背景だけで視覚的に補い、計測には使用しません。奥行きの確認には厳密な表面投影を使用してください。元画像、カメラの姿勢、モデルは変更しません。[従来の表示処理](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4f15c3390ea6aa6cb31e0c977bd4bb80b7524aad)。
- **シーン内で選択したカメラの写真全体を比較できます。** 「カメラを表示」の隣の「写真を表示」、または **Ctrl+Shift+I** で切り替えます。既定の参照写真はシーンに合わせてズーム・オービットし、モデルの背後に置くと手前の形状が見えます。深度を確認できた部分だけを表示するには、右の矢印から「厳密な表面投影」を選びます。深度が不確かな部分は目視比較用で、計測には使えません。どちらも視点の自動移動、3DGS／2DGS モデルの変更や再学習は行いません。[実装](native/src/NativeViewport.cpp) [従来の表面投影の実装](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d2fb76acaeee2a317fb636a6aab00375ae3729a)。
- **元の点群の切り抜き・分割。**「シーン → 元の点群を切り抜き・分割…」で単一領域または重複しない格子タイルを抽出します。間引き表示に関係なく PLY、LAS/LAZ の元レコードを順に読み込み、削除済みの点を除外し、元の座標と属性を保持します。新規レイヤーまたは新規フォルダーに出力し、中止や失敗による元ファイルの変更はありません。メッシュとガウシアンの編集方法は変わりません。[操作手順、制限、CLI](docs/SOURCE_CLOUD_CROP.md)。 [実装コミット](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9ce18e61a1cbf7369bb9976406860940c3d26414)。 E57 のタイルには元のスキャンステーション名と姿勢を保持し、ツリーにはタイルのファイル名を併記します。

## 2026-12-10

- **半透明のスプラットが重なった 3DGS／2DGS の表面にも、キャリブレーション済み写真を表示。** 同じ表面の寄与を合成し、深度・面の向き・遮蔽の確認は維持します。位置合わせできる領域がない場合は、視点を動かさずに別枠で写真を「プレビューのみ」として表示します。モデル、「カメラ位置へ移動」、写真の不透明度、元画像は変更しません。表示の修正であり、学習や実測精度には影響しません。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d2fb76acaeee2a317fb636a6aab00375ae3729a)

## 2026-12-09

- **点の削除・クロップ結果をプロジェクトに保存。** 編集可能な点群、3DGS と 2DGS について、上書き・別名保存後に開き直してもクロップ結果が維持され、元モデルは変更されません。削除記録を含む単一ファイルは新版が必要ですが、旧プロジェクトも引き続き開けます。残した点だけを渡す場合は、別途クロップ済み PLY を出力してください。バックグラウンドジョブの書き込み中は復元用の作業領域だけを更新し、保存済みの単一ファイルは置き換えません。[プロジェクトと互換性](docs/PORTABLE_PROJECTS.md)

- **オービット中もキャリブレーション済み写真の位置を保持。** 3DGS と 2DGS ではシーンに平面写真を置く代わりに、表示用の深度を使って対応する領域に再投影します。遮蔽や深度不足の部分はモデルのまま表示します。前後レイヤー、不透明度、保存された元画像、「カメラ位置へ移動」での全体比較は従来どおり独立しています。表示のみの変更で、再学習・モデル編集・精度計測は行いません。[ビューポートのソース](native/src/NativeViewport.cpp)

- **中国語・日本語のパスで学習チェックポイントを保存。** 旧版の Windows 用 PyTorch が存在するフォルダーを見つけられない問題を修正し、3DGS と 2DGS の定期チェックポイントを元の場所に保存できるようにしました。書き込みに失敗しても直前の完全なファイルは置き換えません。完全状態の一時停止・再開と互換性確認は従来どおりであり、残った PLY や旧形式の定期ファイルは完全状態からの再開には使えません。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/56f2bf4afecf155a213c094d12bfdea5d4024070)。

- **写真の重ね合わせで視点を維持。** 3DGS と 2DGS の両方で、照合済みのキャリブレーション写真をシーンの参照平面に表示します。回転、移動、ズーム、写真の切替えで撮影カメラへ自動移動しません。「カメラ位置へ移動」は別の操作として残ります。参照平面は表示用で、計測面を表さず、モデルの再学習や編集も不要です。 [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14108f8c19f44779939ea6107207a863491bf17e)

## 2026-12-08

- **写真の場所を開く。** 「カメラ写真」で写真を選び、「元画像を表示」の横にあるフォルダーアイコンを押すと、エクスプローラーでカメラに対応するファイルが選択されます。学習タスクでは確認済みの元画像を選択し、画像が見つからない場合や差し替えられた場合に同名の別ファイルは開きません。プレビュー・モデル・写真の内容は変わりません。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a9e135d2f22b314592d265826b99fa56f7d1a252)。

- **カメラ写真をドック内に収める。** 「元画像を表示」またはカメラカードのダブルクリックで、元の縦横比を保って写真全体を表示します。ドックのサイズを変えても全体が収まります。高解像度の画像データは引き続き使用し、元のファイルとキャリブレーション済み写真の重ね合わせは変更しません。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98e6db0eab48dcf133ad706f047a92f624e552b7)。

## 2026-12-03

- **プロジェクトを開き直した後の点群出力。** 別名保存直後に同じレイヤーを開き直しても、ビューポートは最新の作業ファイルを読み込みます。表示と「モデルをエクスポート」が以前のセッションを参照し続ける問題を修正しました。[以前の動作を確認したソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/176b724e0a2ad7616a57a4b56f6ba86103426e95)。

- **破損した LAZ の安全な処理。** 圧縮チャンクテーブルを復号前に検証し、外部の計測データを専用のバックグラウンドプロセスで処理します。中止やコーデック異常でワークベンチ、レイヤーや出力先が変更されることはありません。[対応形式](docs/LAS_POINT_CLOUDS.md) · [不具合を確認したソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fea61f03cd96c90986ee9ef3b1b11bb7dad467ce)。 コーデックはアプリに同梱し、検証用の Python ツールを利用者の PC に追加する必要はありません。

## 2026-12-02

- **LAS/LAZ 点群の読み書き。** 標準非波形の LiDAR データをメニューまたはドロップで開き、RGB・反射強度を表示し、元の全点から LAS または可逆圧縮の LAZ を出力できます。可搬プロジェクトは整数座標、スケール、オフセットと計測属性を保持し、未対応のレコードや中断時には既存のデータを上書きしません。[対応形式と制限](docs/LAS_POINT_CLOUDS.md) · [更新前の動作](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2c91e2556ce2029a653db46c12b1f4333078a6d8)。
- **ガウシアン GLB の一括出力：**「選択したモデル」または「表示中のすべてのモデル」から、各オブジェクトを個別の GLB として新規フォルダーに保存できます。共通シーン内の配置、変換、トリミングに加え、3DGS の楕円体と 2DGS の円盤の外観を保持します。明示的に選択した非表示モデルは選択範囲のみに含まれます。既定は PLY のままです。縮尺や外観を保証できない場合は一括出力を中止し、既存ファイルを上書きしません。[形式と互換性](docs/GAUSSIAN_GLB.md) · [ファイル・画像の検証](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8d5b1754f81639ccbfc6e4e7e9eb9846557ad25a)。


- **XYZ/CSV 点群のインポート。** ワークベンチの標準出力は直接読み戻せます。外部ファイルでは座標・色・反射強度の列をプレビューして指定できます。元の値と欠測フラグはプロジェクトに保持し、中止・不正な行で一部だけを登録しません。従来の 6 列の出力形式は変更していません。[操作と制限](docs/TEXT_POINT_IMPORT.md) · [更新前のインポート処理](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2b00eef5d31b1d667d3af32815afd5a1a61d120c)。 対象拡張子が 6 種類でも、言語やテーマを切り替えた際にモデル選択ダイアログの手動調整した幅を維持します。

- **E57 マルチステーションスキャン：**ステーションごとに点群をインポートし、個別に表示を切り替えられます。プロジェクトを保存して開き直しても元の位置・姿勢、倍精度座標、RGB、反射強度を保持します。強度表示ではゼロ値と欠測を区別し、元ファイルを変更しません。中止・失敗時は一部だけを取り込みません。ページング表示は読み取り専用のままで、既存のディスクキャッシュは初回に再構築されます。[対象範囲と操作](docs/E57_STATIONS.md)。
  [更新前のインポート処理の比較ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa7df18c79e27a752ef8f77f03fa4c9c49ce60c0)。

- **モデルのエクスポート：** ガウシアン GLB は中心点だけでなく、形状、回転、不透明度、球面調和係数を保持します。3DGS は標準の楕円体、2DGS は有向円盤で、どちらも本ソフトで再表示できます。外部での 2DGS 表示には[円盤拡張](docs/GAUSSIAN_GLB.md)が必要です。不明なスケールや未対応の外観を暗黙に近似しません。通常のメッシュ／点群 GLB および選択・表示中モデルの PLY 一括出力は変更していません。
  [ガウシアン GLB の実装 (939060d)](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/939060d6e7ea221044bfa23b0d245688272c4086).

## 2026-12-01

- **一括エクスポート画面の拡大表示。** ウィンドウ幅が狭い場合や表示倍率を上げた場合も、範囲と出力先の行は上揃えで折り返します。親フォルダー選択ボタンが入力欄を圧迫せず、サイズ変更後も選択範囲とパスを保持します。

- **選択中または表示中のモデルを一括エクスポート。** 「ファイル → モデルをエクスポート」（Ctrl+E）から、各モデルを共通のシーン座標で個別の PLY として新規フォルダーに保存できます。名前、切り抜き、ガウス属性、参照テクスチャを保持し、キャンセル・素材不足・変換不能時は一部だけを出力しません。単一モデルの形式とプロジェクト保存は従来どおりです。[従来の単一モデル動作の対照](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/09e1a430120556e771736c653b024cca29f552a7)。

- **Windows パッケージの検証。** 配布前の検証でダウンロード開始時に一時的なサーバーエラー（HTTP 502、503、504）が発生した場合、同じ ZIP の取得を最大3回再試行します。配布には引き続きファイルの識別情報、サイズ、SHA-256 の一致が必要です。デスクトップの自動更新機能やプロジェクト形式に変更はありません。
  [従来の失敗をこのコミットで再現](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa5fb08abe518f8dce3d7bdc4eb2c7278615a2f9)しました。個別検証の合格のみでデスクトップの更新を承認することはありません。

## 2026-11-30

- **密集した撮影位置を見分けやすくしました。** 青いカメラ枠は撮影間隔に応じて余白を取り、選択中の写真を暖色の輪郭で示します。「ビュー → カメラ表示 → カメラサイズ」または Shift + ホイールで、ビューをズームせずに枠の大きさを調整できます。サムネイルとクリック範囲も枠に連動し、原画像・キャリブレーション・学習データは変更しません。

- **カメラ枠がシーンと一緒に拡大・縮小されます。** 透視投影では手前の枠ほど大きく、
  奥の枠ほど小さく表示されます。平行投影では奥行きだけで枠の大きさは変わりません。
  ズーム時は青い枠、選択枠、写真のサムネイル、クリック範囲が連動します。
  カメラ姿勢や学習データは変更しません。

- **旧バージョンの PyTorch での 3DGS・2DGS 学習の起動を修正。** 写真キャッシュと
  オプティマイザのメモリ使用量を、PyTorch 1.12.1／Python 3.7 と新しい環境の両方で
  集計できます。カメラのアライメント後、`untyped_storage` がないため最初の反復前に
  停止する問題を解消しました。同じ記憶領域を共有するテンソルは一度だけ計上し、
  学習パラメータ、メモリ予算、ユーザー環境は変更しません。
  [実装コミット](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ccbcc4b6cdb36623584dd35818599b3d3a461b28)。

- **プロジェクトをひとつのファイルに保存できます。** 保存／名前を付けて保存で、管理データ、
  リンクされたデータセット、各モデルとカメラ関連ファイル・テクスチャを含む `.gsw` を
  作成します。このファイルだけで移動・再オープンできます。従来の JSON とフォルダーは
  変換後も保持し、書き込み失敗で前回の保存内容を失うことはありません。[形式と制限](docs/PORTABLE_PROJECTS.md)。
  [実装コミット](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98382c919b444b2087ec0ca06c5c595b0d18e4d2)。
  拡張子がすでに `.gsw` の旧 JSON は元の場所に保存し、学習を復元できます。パッケージへの変換には「名前を付けて保存」を使います。

## 2026-11-29

- **メインメニューのキーボード操作。** アクティブなメインウィンドウで F10 を押すと
  最初に利用できるメニューが開きます。方向キーで移動し、Esc で元の操作に戻れます。
  メニューを開くだけではコマンドは実行されず、モデルや学習ジョブも変更されません。
  モーダルダイアログと修飾キー付きショートカットの動作は従来どおりです。
  [実装](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/18002cedd3dd77d5ea52fbff75e99e328c57f9a4)。

## 2026-11-26

- **修正：完了済みチェックポイントの写真の関連付け。** 内部チェックポイントとして保存された
  3DGS・2DGS の結果を開き直すと、書き出しに失敗した場合でも、そのタスクの照合済み元画像と
  キャリブレーション済み写真の重ね合わせを表示できます。再学習は不要です。
  タスクの対応が不明または競合している場合は、別の写真で代用しません。

- **追加：カメララベルとキャリブレーション済み写真の比較。** カメラに写真名と引出線を
  表示し、密集時は選択項目を優先します。キャリブレーションされたカメラ視点から
  照合済みの写真をモデルの手前・背後に重ね、不透明度や写真の固定を設定できます。
  オフにすると元の視点に戻ります。所有元を確認できる学習プレビューを含む
  3DGS・2DGS で共通の表示機能です。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fc8074a8d0909daecb27ba4c9e5db310ab06fd42)
- **写真の互換性：**ピンホールキャリブレーションと対応することを検証した写真だけを比較
  します。登録済み・歪み補正済み写真は「元画像を表示」とは別であり、不一致や照合できない
  場合に別写真で代用しません。

## 2026-11-25

- **修正：一覧・表の交互の背景色。** メディアの読み込み一覧とタスク記録の通常行は、
  ライト・ダークの両テーマで同じ背景色になります。選択、ホバー、キーボードフォーカス、
  タスクの状態表示は変更しません。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fecf2b5e697c42dccadc59d5fee0194efbd87349)

- **修正：Python 3.8 で元画像を表示できない問題。** 3DGS／2DGS 共通の写真照合が
  既存の学習環境で動作します。Python の更新や再学習は不要で、パスと元画像の検証規則は変更しません。

- **修正：スクロールバーとフォームの間隔。** ネイティブフォーム、一覧、表、
  パネルの内容と縦・横スクロールバーの間に、表示倍率 100% で論理 8 px の余白を
  設けます。つまみの太さや操作、ボタンの動作は変更しません。Windows での検証と
  ローカル配布は別途記録します。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5e56686832be65ae1f655985640c678e77473179)

## 2026-11-24

- **修正：タスクのプレビューで元画像を表示。** 3DGS／2DGS の学習中、および一時停止・中止後に保持されたプレビューから、タスク自身のデータセットの元画像を表示できます。対応を確認できない場合は同名の処理済み学習画像で代用しません。再学習や画像の変更は不要です。

- **修正：プロジェクトツリーの選択。** 最後のモデルをアンロードした後に行をクリックしても、ツリー全体が選択されなくなりました。空白をクリックすると選択が解除され、Ctrl+A はモデル行だけを選択します。元のモデルファイルは変更しません。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/516af6cee79879f61b91b3f422453636bbdd2df2)

## 2026-11-23

- **カメラカードと実写写真。** 位置と向きを小さな青いカードで表示します。
  写真サムネイル、視錐台全体、記録順の接続線を個別に切り替えられます。
  カードから対応写真を表示し、写真からカメラの位置に移動できます。関連付けを
  確認できたデータセットの画像だけを読み込み、欠落・変更・未関連付けの場合は
  青いカードを残します。カメラの校正、モデル変換、学習は変えません。ビルド、
  動作確認、公開、インストールは個別に記録します。

- **Windows 管理型プレビュー：**独立したスタートパックが固定ランチャーとバージョン別のインストールを提供します。自動ダウンロードを有効にすると、検証済みの更新が通常終了時に適用されます。従来のセットアップ版は更新を確認し、公式リリースから手動で更新します。署名付き安定版の経路は変わりません。[更新ガイド](docs/NATIVE_UPDATES.md#github-preview)

- **修正：** COLMAP 単独の再構成および 3DGS・2DGS の準備中に、遅れて届いた古いスナップショットが新しい疎な点群プレビューを上書きしないようにしました。新しいスナップショットで点数が減る場合も更新し、検証済みの最終点群を優先します。再構成と学習の出力は変わりません。
  [修正ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4d5d8196160bdd7c54b0efdd0f7678e25c8e306e)

## 2026-11-20

- **グリッド設定とビューポートの詳細：**チェックマーク、ドロップダウンと数値の増減矢印を
  既存の操作部にベクターで表示します。詳細は選択した言語の本文用フォント、生のタスクログは
  等幅フォントを使います。キー操作、モデル座標、グリッドの数値は変わりません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b444467292723a0fe45e7692502ede69cd4c1cc7)。リモート検証とデスクトップへの配布は別途記録します。

- **Windows プレビュー版の更新：** セットアップ版と本番の信頼設定を持たない管理版は、公式 GitHub Releases の変更不能なリリースを確認できます。自動ダウンロードを有効にすると、検証済みの新版を通常終了時に適用します。終了のキャンセル、破損、Windows ポリシーによる拒否時は旧版を維持します。商用コード署名証明書は不要で、署名付き安定版の経路は変更しません。[更新ガイド](docs/NATIVE_UPDATES.md#github-preview)

- **疎点群の再構築プレビュー：** データセットを関連付けた時点でシーンツールバーを表示し、最初の点群が届いてもビューポートとプロパティ欄が下にずれないようにしました。使用できない編集操作は無効のままです。以後の疎点群では最初の有効な点群をグリッドの基準とし、点群の実際の範囲は更新します。視点操作やワールド座標のゼロ平面への切り替えは引き続き可能です。このソース変更は公開・インストールを意味しません。
  [修正のソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6de4af73b99a8132f31eb333bd8db5e54bd0478c) · [回帰検証のソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fbecef12c4cf958a2660c1bf6cc9bd9ff8a918b6)

- **追加（実装済み・リモート検証は未完了）：**3DGS／2DGS 学習と対応するメッシュ・
  深度・テクスチャ工程に、読み取り専用の再構築品質確認を追加。元画像、閲覧中の
  コンポーネントの登録画像、検証済み学習一覧を区別し、未登録画像の抽出、元画像の
  表示、確認可能なコンポーネントの閲覧に対応します。検証済み姿勢への移動と復帰は
  独立した疎点群プレビューのみで行い、主モデルは変更しません。欠落・曖昧・古い
  参照元を明示し、生成を開始せず、工程・入力・受け入れ条件・プリセット・再開仕様・
  既知相機のメッシュ制限を変更しません。三言語の即時切替と上限付き非同期読込みに
  対応。画像ごとの誤差と未対応の歪みカメラの視点移動は利用できません。
  [範囲と検証](docs/RECONSTRUCTION_QUALITY.md#read-only-image-review-2026-11-20)を参照。
  この変更では公開リリースやローカルの置換は行いません。
  追加の保護では空ディレクトリでも取消を伝播し、曖昧な識別を未登録と断定せず、
  プレビューのルートリンクを再確認します。画像は取消可能な単一キューで復号し、
  対応するソースでのリモート再検証を必要とします。
  カメラのショートカットは選択行を最初のカメラで代用せず、非同期の移動前にクリック時の
  視点を保持します。元画像の画素、150% の狭い画面、古いコンテキストも検証対象です。
  独立プレビューには表示中の疎点の部分集合、カメラ数、読み取り専用の状態を明示します。
  実ウィンドウの抽出失敗を修正し、フィルターとコンポーネントの識別子を明示的な文字列として保持します。
  閉じた画面や非表示の画面では遅延初期読込みと監視を開始せず、検証素材は明示したビルド用一時領域に配置します。
  カメラの回帰検証は COLMAP のワールドからカメラへの規約を用い、中心・前方・上方向の数値を記録します。0.0001 の許容値は変更しません。
  固定カメラの SfM 判定は適用外とし、評価分割や独自の画像ディレクトリを持つ旧モデルでは、検証済み一覧なしに学習画像を推定しません。
  [抽出処理の修正ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/68bc3b7a263e6f260f454eb0c1d2a5dc8e7bf0dc)。
  [行ごとの視点移動の保護](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ae81c54508b7d17f1ae86831c72428805b95df65)。
  [実装ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/87116348a54d719f2556cbddbd1913aa759313b6)。
  [読み取り専用の保護と選択したメッシュの参照元の修正](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ca6dd21c200c8395bc81b1065845b3ad39f00ebf)。

## 2026-11-18

- **配布：**[11月18日版のネイティブプレビュー](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview.20261118)
  の Windows セットアップには、学習中の状態表示と任意の LichtFeld 投影を同梱します。
  [11月17日版](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview)も引き続き入手できます。公開の自動更新には対応しません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/390847cdc1238db7a1025eb417672e9c4dac95bf)

- **修正：**Windows ネイティブパッケージに、3DGS／2DGS のライブ学習プレビューに
  必要なバックエンドモジュールを同梱します。ビルド前に実際の配布用ファイルから
  読み込みを検証し、従来のインストーラー検証も維持します。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9c6b00ce898c97761359c48e52a1cb436cfddfb3)

- **修正：**Windows で実行中のバッチへの再接続や一時停止・取消の要求時に、
  リースファイルの共有違反に限り短時間だけ読み取りを再試行します。プロセスと
  セッションの識別情報は再検証し、読めないリースや終了済みのリースには要求を
  送りません。従来のタイムアウトは変更しません。全 CI と配布の結果は別途記録します。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3e230eff66db5d535d1a95da5128e82767f2afde)

- **配布：**[0.3.9 Windows x64 ネイティブプレビュー](https://github.com/fubukisama/GaussianSplattingWorkbench/releases/tag/v0.3.9-native-preview)
  のセットアップと SHA-256 を公開しました。検証済みの11月17日ビルドで、下記の新しい
  学習プレビューの変更は含みません。セットアップは未署名です。公開の自動更新
  チャンネルは提供していません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/726f32a42ea807e2df32255ce235706e23f4e139)

- **学習プレビュー：**3DGS／2DGS の観察フレームを学習タスク、入力データ、学習座標系に
  関連付けます。ファイルのハッシュを検証し、観察再開時に最新フレームを表示します。
  2DGS の二尺度は維持します。独立した GPU 検証で視点操作、モデル更新、実際の
  高密度化・削除、完全状態の復元を確認しました。LS 描画全体、CUDA／OpenGL の
  メモリー共有、配布版の検証を示すものではありません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/645872411c0ec7369f9c6c0990665c7fc7730208)

- **実験機能：**[LichtFeld 学習プレビュー投影](docs/LICHTFELD_VISUALIZATION.md)に
  対応する 3DGS の投影と描画範囲制限を追加しました。既定は無効で、終了後は保持
  しません。学習、元のモデル、書き出し、2DGS、完全な Mip-Splatting の従来経路は
  変更しません。ソース移植の初期段階であり、LS 描画全体や実 GPU で検証した配布版ではありません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c0560be52a28187867c9cbbb1602c150ff6e70da)

## 2026-11-17

- **変更：**[ネイティブ版の更新](docs/NATIVE_UPDATES.md)を起動の約 10 秒後に
  バックグラウンドで確認し、以降は 4 時間ごとに確認します。自動ダウンロードを
  有効にした場合、起動中はダウンロードと検証のみ行い、通常終了時にインストールします。
  強制再起動はせず、学習タスクの終了時保護、固定ランチャー、署名検証は変更しません。
  この変更は公開更新元を有効にしません。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/726f32a42ea807e2df32255ce235706e23f4e139)

## 2026-11-16

- **実装済み：**[管理版の新規インストール](docs/native_auto_update/FIRST_INSTALL.md)は、
  ダイジェストで固定したブートストラップを確認し、既存の署名付き更新で新規ディレクトリーに導入します。
  既存の導入先を拒否し、旧版の移行は行いません。本ソース変更では公開インストーラーの配布や
  本番の更新元の有効化は行いません。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/499e9ae963eb586612ca70af247d81e1e560681e)

- **初回ダウンロード：**署名付きメタデータの HTTPS クライアントを再利用し、初回導入時に Schannel の
  暗黙的な送信資格情報を不要にしました。署名済みアーカイブの検証と、既存版の更新経路は維持します。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5d52c290eb3536ace94ebeb1ef5b944b9707a048)

## 2026-11-13

- **修正：**「ビュー → フレームレートを表示」が有効な場合、点群・メッシュ・3DGS・2DGS の
  ビューポートは操作を止めても描画を続け、実測 FPS を表示します。オフにすると必要なときだけ
  描画します。非表示・最小化中やプレビューの一時停止中は連続更新せず、学習プレビューの更新上限は
  維持します。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3f146c26bcbf7864bc02e0605789ee3d849d5239)。実装済み。リモート検証とパッケージ検証は別途記録します。

状態：**実装済み**。リモート検証は別途記録し、この変更では公開 Release
やローカルインストールは行いません。

- **改善：**ネイティブのビューポートは SIBR Core の 60 間隔の計測処理を
  直接使用し、動作中に `125.00 FPS (8.00 ms)` のように実測 FPS と平均表示
  フレーム間隔を示します。狭い表示では FPS を優先し、間隔は詳細に残ります。
  点群・メッシュ・3DGS・2DGS プレビューで共通です。GPU 実行時間、画面の
  リフレッシュレート、学習速度とは異なります。
- **追加：**「ビュー → フレームレートを表示」は既定で有効で、選択を保存し、
  表示だけを変更します。アイドル、フレーム待機、一時停止の状態を維持し、
  常時描画は開始しません。
- **互換性：**レンダラー、学習、プロジェクト形式、アップデーターは変更しません。
  固定版の Apache-2.0 SIBR ソースと通知を対応ソースおよびバイナリに同梱します。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/050672c6884ccf74502bb9266546be2b501fa9cf)。

- **修正：**UI スケール 150% で、ステータス行と重ならないナビゲーション
  操作部の余白を取りません。幅が狭い場合は FPS 全体を表示し、収まらない場合は
  詳細ボタンだけを残します。平均フレーム間隔は詳細で確認できます。Windows の
  ビルド検査にも SIBR ヘッダーの依存関係を追加しました。[ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/92ac8101cf178ba913c9bfe92f40f0fe447b1121)。

## 2026-10-30

状態：**実装済み**。本節はソース記録であり、公開・インストールの証明ではありません。

- **変更：**日付付きの英語・簡体字中国語・日本語の更新履歴とホームページの入口を復元。
  継続的な履歴更新を共通プロジェクト規則とし、Codex プロジェクトの分岐チャットにも共有します。
  文書チェックは三言語の履歴・日付・ソース参照とホームページの入口を検査します。
- **修正：**タスクバーの再起動メタデータは実行中アプリのリソースから表示ブランドを取得し、
  起動先には固定ランチャーを維持します。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e1ec20a69f7a44523bc747fbbb71000984864684)。
- **改善：**外観の自動設定、アイドル時の一時停止、利用できない再開の理由を、メニューの
  アクセシビリティ経由でも説明します。
  [外観の説明](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa09ab26ba637387f3b1049dc11492916cce2b11) · [一時停止・再開の説明](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d87343fa215389815c6cf037aef85153a5bf6b91)。

## 2026-10-29

状態：**実装済み**。検証・配布は、別途記録された対象ソースバージョンに基づきます。

- **変更：**製品の表示名を **Gaussian Splatting Workbench** に変更しました。既存の
  実行ファイル名、設定キー、アプリケーション ID の互換性は維持します。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b0aacf85bb5e87b82b6bfcde0ce0a6ba5728b93b)。
- **改善：**初期化・バッチ画面の小さなウィンドウへの適合、入力欄のアクセシビリティ、
  ジョブ状態の表示を改善しました。
  [画面配置](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c170af833aa8b35bed560da0a403d1160b4657c0) · [入力欄とジョブの表示](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c3e667a249e0de1b4384aa3d97d29172e08a474b)。
- **追加：**独立した復旧入口、明示的に再検証する復旧候補、ダウンロード前の空き容量確認。
  これらの更新コンポーネントは公開署名付き更新チャネルの開始や、初回インストール・
  更新全体の検証完了を意味しません。
  [復旧](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3ed5a4857ded622e9c188847494bc4d2c59ed650) · [容量の事前確認](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9db10d37bb0e9d2ce60d38d91c573dab530a6d2e)。
- **文書：**実際の 3DGS・2DGS 学習段階とネイティブ操作の動画を追加。合成入力と保存段階の
  再生であることを明示し、再構成品質・精度・性能ベンチマークとは扱いません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7222c1203ebdc791d89d02768baf81cf27275915)。

## 2026-10-28

状態：**実装済み**。分離コンポーネントの検査は、製品全体・公開チャネルの受入検証ではありません。

- **改善：**初期化画面は限られたウィンドウ内で内容をスクロールし、操作ボタンを利用可能に
  保ちます。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa1c39fe2fcf5cacd3bb39e266a2b0bc10dc9b7b)。
- **追加：**既定で静かに動作する**ヘルプ → ソフトウェア更新**画面と、即時に切り替わる
  三言語表示。オンライン利用には互換性のある信頼済みブートストラップと設定済み署名付き
  更新元が必要で、公開サービスの開始を示しません。
  [更新画面](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/55064f8c5c5b26d99f6feab1d063423e20af1e7e) · [本体への統合](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ce3e4e044647dfd59a9508674f77c2ed5db74320)。
- **安全性：**完全なアーカイブ・ソース検証、長い Unicode 更新パス、オフライン起動検査、
  明示的なロールバック検証を強化。製品用署名や公開更新元の承認とは別です。
  [パスとロールバック](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fa1c39fe2fcf5cacd3bb39e266a2b0bc10dc9b7b) · [オフライン起動とソースの証明](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ce3e4e044647dfd59a9508674f77c2ed5db74320)。

## 2026-10-27

状態：**実装済み**。ソースのコミットだけでは、既存のデスクトップ更新を証明しません。

- **追加：**プロジェクトに保存する自動・固定グリッド間隔、グリッド・軸の表示、表示単位、
  読み取り専用のビューポート詳細。古い FPS 表示をアイドル・待機状態に置き換えます。
  表示設定はモデル尺度を変更せず、再構成精度も表しません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d9e1d361fa5daee23617852bcacf11cd64156d50)。
- **修正：**最後の可視モデルを非表示にしてもキャンバス配置と基準面を保持し、
  ビューポートの寸法や基準が変わらないようにしました。
  [キャンバス配置](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6ea81a50c0f8641c03056d9f5fa0922096ec8d70) · [基準範囲](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/17cef1e1222b07c7e4109de59deab5a3e4294d7d)。
- **追加：**固定ネイティブランチャーと、検証したバージョンディレクトリの原子的な公開。
  続いてショートカット設定の保持とアクティブ版ポインターの置換を修正しました。
  実行中・ロールバック用バージョンは新しい準備済みディレクトリとは分離します。
  [ランチャーと公開](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8653293e4ce7209ce9396cc597a89e199ead4da4) · [ショートカットの保持](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/32f8e8d904ea462d5ace2717211170fb54466045) · [原子的な置換](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/87a797bd2fe5072df1a72e5587414841f62ee494)。
- **修正：**worker が状態ファイルを原子的に公開する際の一時的な Windows 共有競合に対し、
  即失敗ではなく回数を制限した再試行を行います。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b87448ece4bb5664b713881a00ebd553bebb085e)。

## 2026-10-26

状態：**実装済み**。バックグラウンド描画検査は、録画された前面表示不具合の再確認を代替しません。

- **修正：**静的ガウスモデルの選択判定を読み取り専用にし、混合モデルの選択とオーバーレイで
  OpenGL 状態・読み出しを分離して復元します。選択によって元データや他モデルの描画状態を
  意図的に変更しません。
  [ガウスの選択判定](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c8901e2ff70845d23f97a724da34afe8d6552bb6) · [混合モデルの状態分離](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14be3f9aba02d166a5f25db817f67887c5c6cb0f)。
- **修正：**翻訳生成を単一の共有リソース所有者に統一し、言語切り替え中に並列の利用先が
  未完成のカタログを読み込む競合を防ぎます。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d8df7867e475e4f271eb9c1a505895c6c47b8d90)。

## 2026-10-25

状態：**実装済み**。一律の高速化率やメモリ上限の保証は行いません。

- **改善：**非表示モデルの座標識別を保持しつつ、ビューポートの再描画とリソース割り当てを
  必要時に行い、非表示データの不要な GPU 受入を遅延します。
  [必要時の処理](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/253b35fec2ebea58822066ce2b280129745f8207) · [非表示データのリソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/68186326266ef9cd6abc7a3a0294e4599cc630e9)。
- **修正：**ディスクページングされたデータの出力で元ソースを保持。パッケージ起動検査は
  過去の実行の残存物を分離し、古いファイルを受け入れません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bd521628558d62612c8d077df0bd6a655fd70f03)。

## 2026-10-24

状態：**実装済み**。表示操作は、別々の再構成を自動位置合わせ・統合するものではありません。

- **追加：**プロジェクトツリーにモデルごとの目のボタンを追加し、可視状態をプロジェクトに保存。
  名前の選択と可視状態の変更を分離します。
  [可視状態の操作](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b7c91307813c46b9258d48e2fdb3c9c365cee3a0) · [選択の保持](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3552eb20374f321cf19a60dbb352681d05761597)。
- **変更：**Blender 由来の軸ナビゲーションで、軸クリックは対応する平行投影へ移り、軸ビューからの
  自由回転は透視投影へ戻ります。パン・ズームは投影を維持し、中央の投影切替を削除しました。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4627ae3db353f027dbb01e695d0563f3e8ac6ea5)。

## 2026-10-23

状態：**実装済み**。実験的手法の実行は、最終画質や独立した形状精度の受入検証ではありません。

- **追加：**属性忠実性を保つ、完全な元データの 3DGS・2DGS PLY 変換ベイク。方向依存の
  球面調和関数と非一様変換の非対応な組合せは暗黙に近似せず拒否し、2 軸の 2DGS に
  架空の厚みを追加しません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0a7116bba76ee83ad53b0567df91e60e5f079dba)。
- **追加：**既定で無効の実験的品質計画と Mip を考慮した配布。3DGS・2DGS は共通の
  ワークフロー識別とマスク・深度の教師信号を共有しますが、体積ガウス手法を同等のサーフェルアルゴリズム
  とは扱いません。MCMC は独自の受入検証が必要で、デスクトップでは選択できません。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bc09c7dbe3b103c7b54617b123bd5a89ee1d4120)。
- **修正：**同等の Windows 結果パスと永続メタデータの共有を処理し、記録された結果公開・
  一時停止の失敗を防ぎます。
  [ソース](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0bbea50994a0dea6431672977887d6fc5b9bc470)。

</div>
