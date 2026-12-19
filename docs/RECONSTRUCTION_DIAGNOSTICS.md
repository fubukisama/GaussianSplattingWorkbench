# Reconstruction diagnostics / 重建质量诊断 / 再構築の品質診断

## English

Open **Reconstruction Review** from 3DGS or 2DGS training, or from mesh/depth
generation. Inspect the current group, switch to photo metrics, filter flagged
photos and locate a verified camera. The selected group is not a training
selection. The mesh path uses the model's declared dataset, not whichever
dataset happens to be open. No input is disabled, realigned or edited. Advice
is not a gate and cannot override an existing compatibility or admission check.

- For COLMAP text and binary models we join the point track and the image's
  observation in both directions, preserve integer IDs and require positive
  depth, valid pixels and at least two supporting images. Count is the number
  of surviving 3D matches, not the number of raw pair matches. Reported RMS
  is the square root of the mean squared Euclidean pixel residual; P95 is
  its 95th percentile before squaring. Stored point errors are not image
  errors. Diagnostic projections support SIMPLE_PINHOLE, PINHOLE, SIMPLE_RADIAL,
  RADIAL and OPENCV. This does not enable new training camera types.
- Detail is measured on the referenced input image (longest side at most
  1536 pixels). For textured grayscale tiles, compute the 90th percentile
  of Laplacian variance divided by intensity variance. The displayed index
  is 100r/(r+0.08); low texture is unknown, not necessarily defocus.
  This local index does not share any other product's scale.
- Review flags: RMS above 2 px or P95 above 4 px; fewer matches than
  max(16, floor(0.30 × median)); detail below max(35, 0.85 × median).
  Medians require three readings. Thresholds are heuristics, not guarantees.
- Tie point colors show actual image support. The full counts precede a
  display limit of 12,000 samples. An estimated visibility layer can also
  be made from a verified selected Gaussian iteration: at most 120,000
  sampled centers, opacity at least 5%, depth within 1% of the nearest center
  in a projected bin (up to 512 pixels on the longer side). This bounded
  point-depth approximation is **not** exact surface visibility or mesh accuracy.
  Both layers show counts below three as weak; the eight most populated
  weak cells in an adaptive grid (2–8 divisions per axis) are navigation suggestions.
  Regions with no reconstructed samples cannot be assessed.
- The JSON export records all rows irrespective of the active filter,
  thresholds, risk reasons, recommendations, visibility counts and the
  source fingerprint. Relative names and sample coordinates can be sensitive.
  Recheck after any source change. Registration, sharpness and low pixel
  residuals do not certify geometric accuracy.

## 简体中文

在 3DGS、2DGS 训练或网格与深度生成窗口打开重建质检。查看质量指标，筛选需检查的照片，
定位相机或低覆盖区域。网格入口追溯所选模型的数据来源。切换分组不改变训练选择；
提示不会删图、改位姿或替代原有准入检查。

- 逐图匹配数指通过双向校验、正深度和像素范围检查且至少有两幅图观测的三维点数。
  RMS、P95 分别表示像素残差的均方根和第 95 百分位。无匹配轨迹时不推算误差。
- 清晰度是缩放至长边不超过 1536 像素后，对有纹理图块的相对高频细节进行估计，
  不是概率或其他软件的分数。低纹理不能直接判为失焦。RMS 超过 2 px 或 P95 超过
  4 px 时提示复核。匹配数低于 16 与中位数的 30% 向下取整中的较大值，或清晰度低于
  35 与中位数的 85% 中的较大值，也会提示。至少有三项观测才采用中位数。
- 连接点覆盖按完整有效轨迹统计，最多显示 12,000 个样本。已有可核实高斯模型时，
  可按所选迭代估算可见度：最多取 120,000 个中心，忽略透明度超过 95% 的高斯，
  在长边最多 512 格的投影中以最近深度的 1% 为容差。此估计不等于真实表面可见性。
  少于三个视图为弱覆盖，按空间网格列出最多八个集中区域。完全没有样本的区域无法判断。
- JSON 导出不受筛选影响，包含来源指纹、全部逐图结果、阈值、风险、建议与覆盖信息。
  相对文件名和样本坐标可能涉及隐私。来源有变化请重新检查。不能据此推断几何精度。

## 日本語

3DGS・2DGS の学習またはメッシュ・深度生成から再構築の品質確認を開き、
写真の指標と要確認の項目を調べ、カメラや撮影範囲の不足箇所に移動できます。
選択モデルの入力元を確認します。グループの切り替えや診断では学習設定・写真・
カメラ姿勢を変更せず、従来の実行条件も緩和しません。

- 双方向の対応、正の深度、画像内の位置、2 画像以上からの観測を確認した三次元点を数えます。
  RMS は画素残差の二乗平均平方根、P95 は 95 パーセンタイルです。観測なしは不明です。
- 鮮鋭度は長辺最大 1536 画素の画像でテクスチャのある部分を使った独自指標で、
  確率ではありません。低テクスチャはピンぼけとは限りません。RMS が 2 px、
  P95 が 4 px を超える場合、対応点数が 16 と中央値の 30%（切り捨て）の大きい方未満、
  または鮮鋭度が 35 と中央値の 85% の大きい方未満の場合に確認を促します。
  中央値には 3 件以上の値が必要です。
- タイポイントの観測数を集計後、最大 12,000 点を表示します。検証可能なモデルでは
  最大 120,000 個のガウス中心を抽出し、不透明度 5% 以上、最前面から深度差 1% 以内、
  投影の長辺最大 512 セルで可視性を推定します。3 視点未満の箇所を最大 8 領域に
  絞って案内します。サンプルのない領域や実際の表面の精度は判定できません。
- JSON にはフィルターにかかわらず全写真の結果、入力の識別情報、判定条件、注意点、
  提案、撮影範囲を記録します。相対名や座標の扱いに注意し、変更後に再確認してください。
  これらの値は幾何精度を保証しません。
