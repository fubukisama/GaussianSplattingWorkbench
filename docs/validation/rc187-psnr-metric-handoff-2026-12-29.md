# RC187 · 从 RC100 逐视图回执复核 PSNR

**只有旧平均 dB 时无法换算。** 有原图和渲染图可用[配对图像实测](../TRAINING_QUALITY.md)重评。已有完整 Workbench 配对报告可用 [compare_training_quality](../../scripts/compare_training_quality.py) 核对汇总和身份。下面的命令只解决另一种情况，即手中已有 [RC100](../../scripts/check_masked_metric_availability.py) 的逐视图 MSE 与有效通道数，但没有整组 PSNR。

## 操作

在仓库根目录运行。用先前独立保存的 [RC97 计划](../../scripts/check_masked_image_evidence.py) 的 64 位 `plan_sha256` 替换 `PLAN_SHA256`，用自己的方法标识替换 `B`。输入应是 RC100 输出的完整 `gsw.masked_metric_availability/1` JSON，最多 16 MiB。

```sh
python -B -m scripts.summarize_masked_psnr --report availability.json --expected-plan PLAN_SHA256 --method B --scope masked
```

- `masked` 只计有效像素，`whole` 计整图。每次仅核对一个方法、一个范围和计划中的完整 val 或 test 组。缺测不丢行。SSIM 缺失可保留，前提是该组 MSE、PSNR 和计数完整。
- 只读回执与本地程序，不打开回执中的图片、路径或训练任务。核对计划摘要、当前图像评价与 RC100 脚本字节摘要、输入协议、视图顺序、计数和逐行 PSNR。版本或换行导致脚本摘要不同，请保留原档并核对原环境，勿改写摘要。
- **退出 3** 表示已输出诊断，状态仍为 `hold`。**退出 2** 表示拒绝，无汇总。该工具不认证回执真实性、相机位姿、掩码来源或测试集独立性，不比较方法、不排名、不批准训练。先独立检查输入证据。

## 合成对照

输入限定为 RGB8 除以 255，峰值 1，无颜色变换或 ICC 转换。分母用每个视图的 `valid_channels`，即 3 × 有效像素数。先算 `sum(MSEᵢ × nᵢ) / sum(nᵢ)`，再用[现有 PSNR 函数](../../native/worker/image_quality_measurement.py#L60)转 dB。按已导出的浮点 MSE 复算会有舍入误差。

| 范围 | 两个视图的平方误差和 / 标量数 | 实际汇总 |
|---|---|---|
| B 掩码 | 3/540、1/3 | MSE 4/543，PSNR **21.327398 dB** |
| A 整图 | 3/576、0/576 | MSE 3/1152，PSNR **25.843312 dB** |
| A 掩码 | 0/540、0/3 | MSE 0，`positive_infinity`，原因 `zero_mse` |

若对 B 两个视图的 dB 等权平均，会得到 **13.661969 dB**。该例只展示聚合差异，不能代替旧训练器的实际日志或证明精度变化。历史实验处理见 [RC186](./rc186-training-fingerprint-handoff-2026-12-29.md)。

[测试](../../scripts/test_summarize_masked_psnr.py)可用 `python -B -m unittest -v scripts.test_summarize_masked_psnr` 复跑。基于 [RC186](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/96991c06fb33580c836ba5348c77e96f20b4314f)，Linux CPU、Python 3.12.16、Pillow 13.0.0、NumPy 2.3.5，实际走合成 RC95 → RC97 → RC100 → [离线汇总](../../scripts/summarize_masked_psnr.py)。3/3 通过，其中 3 次有结果且保持待复核，17 次拒绝，覆盖旧平均值、错误计划、空组、缺行、重复视图、缺字段、掩码变更、错误峰值或样本数等。逐次核对输入文件快照不变。未运行真实训练、GPU、Windows 或历史实验。
