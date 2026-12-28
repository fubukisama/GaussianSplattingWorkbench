# RC100 · 在小有效区分别核对 MSE、PSNR 与 SSIM

有些掩膜只保留一条边或几个点。RGB 通道上仍能测量误差，但任何一个 11×11 窗口都不完整。[原测量合同](../IMAGE_QUALITY_MASK_CHECK.md)要求一次提供三项指标，因此 [RC97](rc97-masked-evidence-scoring-2026-12-28.zh-CN.md) 在这里保留 `masked=null`。本命令是可选的独立只读诊断，使用同一份固定计划，保留原回执和原程序行为。

[命令源码](../../scripts/check_masked_metric_availability.py) · [可复跑测试](../../scripts/test_check_masked_metric_availability.py) · [实际数值与摘要](rc100-masked-metric-availability-2026-12-28.json) · [RC99 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/fb49803ccaa398c8973b14f4b6255e36bac439d2)

## 在源码目录运行

沿用 [RC99 的三步说明](rc99-cumulative-2026-12-28.zh-CN.md)，先保存 RC95 的 `version`、RC97 的 `plan_sha256` 和自己的显式预测清单。用已保存的版本替换 `SAVED_VERSION`，分组、方法及顺序须与原计划相同。使用原有 Python、Pillow 和 NumPy。

```sh
python -B -m scripts.check_masked_metric_availability --root INPUT --mapping INPUT/mapping.json --expected-version SAVED_VERSION --split test --method A --method B --predictions PRED/predictions.json
```

命令读取指定文件，向标准输出发送一份 UTF-8 JSON。若要留存，请另存新文件，不要覆盖原始资料或原回执。新格式是 `gsw.masked_metric_availability/1`，`supplement_sha256` 单列新命令的源码摘要。原计划仍绑定原预检、桥接脚本及评价器。请同时保存版本、两份清单、图像、运行环境和两种回执。新格式不交给原三指标报告比较器。

- 退出 3、`hold` 表示只供诊断。看 `methods.A.views` 下各视图的 `whole` 和 `masked`。缺图、错分组、错摘要或错尺寸时，保留原缺测行与 `reason`。错误不会补成分数。退出 2、`rejected` 表示整份拒绝，例如零有效像素、过期计划或文件重用。其他异常或不完整的输出均未核验。
- 原先可测的行直接沿用原数值。只有 `no_complete_ssim_window` 或 `below_ssim_minimum` 才补算相应范围的 MSE 和 PSNR。文件按同一组摘要重新绑定并从独立临时快照读取。有足够图像尺寸时再逐块核对窗口，包括块边缘的 10 像素重叠。不会裁剪、缩放、填补或把不完整窗口计入 SSIM。
- 沿用原评价器的 RGB8 分块解码和 PSNR 函数。编码值除以 255，按 float64 计算，不转换色彩。掩膜只使用明确标记为 255 的像素，黑色可以有效。MSE 分母为 `valid_channels = 3 × valid_pixels`。PSNR 峰值为 1，零误差保留 `positive_infinity`。没有完整窗时，`ssim_windows=0`、`metrics.ssim=null`，由 `ssim_reason` 说明原因。零窗口与零分的含义不同。
- `methods.A.coverage.masked.mse` 等字段给出该方法的计划视图数和可测数。核对 `common.masked.mse`、`common.masked.psnr`、`common.masked.ssim` 可分别看到所有方法在相同视图上都有结果的数量。`planned_channels` 计入原计划所有视图，`valid_channels` 只计入可测视图，`ssim_windows` 只统计可测的完整窗。共同分母每个视图只计一次。没有重定义分组或汇总排名。

## 手算与复测

两种虚构方法、两张测试图。第三号视图为 16×12，A 只把黑色像素 (1, 0) 的红通道从 0 变为 255。第二号视图始终有 180 个有效像素和 10 个完整窗。下表数值只针对第三号视图，最后两列是整组的共同可测视图数。

| 有效区 | 原掩膜结果 | 有效通道 | MSE | PSNR (dB) | SSIM | MSE、PSNR | SSIM 可测 |
|---|---|---:|---:|---:|---|---:|---:|
| 单点 | 空 | 3 | 1/3 | 4.771213 | 未知 | 2/2 | 1/2 |
| 一列 12 点 | 空 | 36 | 1/36 | 15.563025 | 未知 | 2/2 | 1/2 |
| 全图 192 点 | 有值 | 576 | 1/576 | 27.604225 | 0.999786716，12 窗 | 2/2 | 2/2 |

在单点例子中，两图共 543 个有效通道。若方法 B 缺第二号视图，共同可测的 MSE、PSNR 只剩第三号的 3 个通道，SSIM 为 0/2 可测。各方法若只提供不同的一张图，则共同可测为 0/2。任何情况下计划仍为两张。

```sh
python -B -m unittest -v scripts.test_check_masked_metric_availability
python -B -m unittest -v native.worker.test_image_quality_measurement
```

Linux x86-64 CPU，Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0。新增 8/8、既有 28/28，失败、错误和跳过均为 0。另测 1×1 图像、跨块 10×74 有效条和中间色值、无效黑色、零误差、缺行缺文件、同尺寸其他身份、空清单及零有效像素。同路径对照 RC99，RC95 回执 1,970 字节、RC97 计划 1,939 字节与测量 5,464 字节、普通无掩膜报告 2,114 字节均逐字节相同。四对原本可测的结果保持一致。

**边界**　只核对合成图和明确给出的声明。训练独立性、预测来源和实际相机对齐仍未验证。无 LPIPS、训练准入、实际精度或公平比较结论。未运行真实渲染、训练、GPU、Windows、GUI 或安装。普通训练仍不使用相邻掩膜。
