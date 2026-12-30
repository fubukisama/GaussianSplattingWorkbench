# RC42 固定相机导入的位深提示与像素对照

2026-12-27 · 基于 [RC42 `6c2e2c21cda28f3a5edefc0df8677025304ae13a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6c2e2c21cda28f3a5edefc0df8677025304ae13a) 的独立源码候选。Linux CPU，Python 3.12.16、Pillow 13.0.0、NumPy 2.3.5。

**看到 `camera_high_bit_depth_check_training_pixels` 时，请保留原图并核对训练实际读取的像素。** 固定相机导入和 CPU 相机准备成功后，训练读图仍可能损失低位或拒绝某种图像模式。需要自行选择八位转换时，请另存副本，核对亮暗细节、透明背景、图像方向和标定，再按新输入建立数据集。旧任务不会自动重写或补发提示。

## 复现

[合成脚本](rc42-image-channel-2026-12-27.py)通过 `gsw_worker.py --task import` 导入带显式标定的 12 × 8 照片。逐项检查源文件与托管副本、导入事件与摘要，调用 [CPU 相机准备、重读及像素合成](../../native/worker/canonical_training.py)检查输入身份、内外参、训练尺寸和每个像素。检查截至两个固定相机后端共用的 `composite_training_image`，没有创建 GPU 相机或启动优化。

两个 16 位 RGB 像素分别为 `(0x1211, 0x3480, 0x56fe)` 与 `(0x12fe, 0x3400, 0x5680)`。源样本的三个通道均不同。PNG 和 TIFF 都以 `RGB` 模式解码，两者同时变成八位 `(18, 52, 86)`。仅核对解码后的模式无法发现这种损失。对应的 16 位灰度图保留 `I;16` 模式，直到像素合成时才因现有八位限制被拒绝。

| 17 组输入 | 实测像素结果 | RC42 位深提示 | 本候选位深提示 |
| --- | --- | ---: | ---: |
| RGB、灰度、RGBA、LA、透明键、调色板和带 sRGB ICC 的八位对照 | 11 组黑白背景均符合手算 | 0/11 | 0/11 |
| 每样本 16 位的 RGB PNG / TIFF、RGBA PNG、灰度加透明度 PNG | 4 组均只保留通道高八位 | 0/4 | 4/4 |
| 每样本 16 位的灰度 PNG / TIFF | 2 组均在像素合成时被拒绝 | 0/2 | 2/2 |

- 纯 RGB `(250,120,40)` 的通道顺序保持不变，灰度 73 扩展为三个 73。RGBA 的 alpha 为 128 时，黑底得到 `(125,60,20)`，白底得到 `(252,187,147)`。全透明 RGBA、透明键和透明调色板项在黑白底上分别得到全黑和全白。结果是按编码值合成后截为八位。
- 带 sRGB ICC 的源 PNG 和托管副本保留同一份配置文件字节。另用 PNG 的 `gAMA` 值 1.0 和 0.45455 测得相同的 RGB 数字。当前像素路径未做显式 ICC 变换、线性化或曝光校正。不能据此推断不同色域的视觉效果一致。未新增 HDR 或色彩管理能力。
- 17 组导入、相机准备和重读均成功。两版像素结果与原有拒绝行为一致。排除生成时自带时间戳的 ICC 样本，其余 16 份规范相机清单按脚本顺序拼接，两版 SHA-256 均为 `51d581df1d6d33ba1aef491d184d971956807348aa32ead3e012db82a56eba8e`。ICC 样本在各自运行内核对原件与副本。

## 提示范围与回归

[固定相机导入适配器](../../native/worker/camera_import.py)对已校验副本检查 PNG 的 IHDR 位深或 TIFF 的 BitsPerSample。超过八位时，每个新导入的数据集只提醒一次。提示进入工作进程日志、导入事件、`camera_dataset_info.json` 和 `source/metadata_manifest.json` 的导入摘要。规范数据集的警告、划分独立性、相机参数和训练来源规则均保持原样。普通媒体导入不新增此提示。检查仅针对上述文件头，其他编码和解码器版本没有同等保证。为防漏报，已提示方向的照片集和 XML 导入也可能继续读取后续图像头，未测大批量耗时。

1. [新增用例](../../native/worker/test_camera_import.py)在 RC42 上 0/1 通过，两种顺序均缺位深提示。候选 1/1 通过。合计选测 34/34，含导入 14、投影 5、CPU 准备 9、Metashape 与 COLMAP 4、去畸变 2，无失败或跳过。未选用填充 1 MiB 清单的用例，未运行全库。
2. [原方向脚本](rc40-photo-orientation-2026-12-27.py)的 20 个固定相机案例、30 个投影点及 3 张普通照片副本结果与 RC42 记录一致。另测合成 XML、COLMAP 文本各一组，两组均正确报告位深。跨划分重复图片与位深警告可同时出现，独立测试集判定保持为假。
3. [训练来源](../../native/backend/training_batch_plan.py)的 18 份文件指纹保持不变，集合摘要为 `a1c69419e5079caef49676a7848ef6c19f4f5cbeac04fa41cc385c3aa06513da`。本地化测试 17/17，三语静态检查覆盖 2,957 条界面消息和 3,095 项目录记录。

## 复跑

在已有依赖且 Pillow 支持 ImageCms 的环境中，从仓库根目录执行。首条命令放到 RC42 同一相对位置时，预期列出 6 项缺失提示并退出 1。当前候选预期退出 0。

```sh
python3 -B docs/validation/rc42-image-channel-2026-12-27.py
python3 -B -m unittest -v native.worker.test_camera_import.CameraImportTests.test_high_bit_depth_advisory_preserves_originals_and_separate_orientation_warning
python3 -B docs/validation/rc40-photo-orientation-2026-12-27.py
```

未验证真实照片、Windows、GUI、硬件 GPU、真实训练、实际渲染、物理精度或安装。未运行外部重建或发布版本。
