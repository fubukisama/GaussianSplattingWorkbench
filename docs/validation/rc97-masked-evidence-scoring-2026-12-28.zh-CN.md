# RC97 · 在固定视图上核对整图与有效区

先固定分组与方法，再提供预测图。每个方法都以同一组全部视图为分母。逐图结果只用于检查图像差异，**训练、独立测试资格与公平排名仍暂缓**。即使所有图都能测量，外部声明也无法证明预测来自指定相机、预先登记了分组或训练没有使用这些图。

[命令](../../scripts/check_masked_image_evidence.py) · [合成测试](../../scripts/test_check_masked_image_evidence.py) · [完整预测清单示例与实测 JSON](rc97-masked-evidence-scoring-2026-12-28.json) · [RC95 映射与原始限制](rc95-camera-validity-mask-preflight-2026-12-28.zh-CN.md) · [现有评价器](../../native/worker/image_quality_measurement.py)

## 两次只读运行

在源码根目录使用已有 Python、Pillow 和 NumPy。先取得并独立保存 RC95 原始回执。将 `SAVED_VERSION` 换成回执的 64 位小写 `version`。第一条输出固定计划，保留整份 JSON 和 `plan_sha256`。第二条只额外指定由用户填写的预测清单。

```sh
python -B -m scripts.check_masked_image_evidence --root INPUT --mapping INPUT/mapping.json --expected-version SAVED_VERSION --split test --method A --method B
python -B -m scripts.check_masked_image_evidence --root INPUT --mapping INPUT/mapping.json --expected-version SAVED_VERSION --split test --method A --method B --predictions PRED/predictions.json
```

- 每次都会用 RC95 重新核对原件。选择 `val` 或 `test` 的整个分组，不接受训练组。至少两个不同的匿名方法标识，使用 ASCII 字母开头、长度至多 48 的字母数字、下划线或连字符，忽略大小写后的标识也须唯一。方法顺序须保持不变，方法数乘视图数最多 4096。
- 清单采用 UTF-8 JSON，最多 16 MiB。参照示例 JSON 的 `synthetic_predictions` 对象。根字段为 `schema`（`gsw.masked_predictions/1`）、`plan_sha256` 和 `rows`。计划摘要绑定 RC95 版本、原映射、分组、方法、视图和三份脚本源码摘要。更换实现或改变源码字节需独立建立新计划并保留旧证据。
- 每行填写 `method`、字符串 `source_image_id`、`split`、参考图 `image_sha256` 与 `mask_sha256`，从固定计划逐项核对。另填 `prediction_path` 和该文件原字节的 `prediction_sha256`，均用完整小写 SHA-256。路径相对于清单所在目录，用正斜线。仅显式读取列出的文件，绝不按文件名寻找替代品。不同预测需各有独立文件，禁止复用原件路径、硬链接别名或链接输入。不同文件可以像素完全一致。
- 每一对采用同尺寸、方向为 1 或未标方向的单帧 RGB8 PNG/JPEG，使用 RC95 核实的同网格 L8 PNG，0 无效、255 有效。同一组内各视图可以有不同尺寸。无缩放、裁切、配准、自动转向或按黑色推断。相同尺寸和声明不证明真实空间对齐。不要在核对过程中编辑文件。
- 命令只向标准输出发送 UTF-8 JSON，不保存报告、不改输入。评价器沿用临时快照，核对实际解码字节的摘要。保留原件、软件版本、映射、两次输出、预测清单及预测原图。另存新文件时请避免覆盖已有文件。示例仅使用虚构的 A、B 和合成图。

## 怎样读回执

| 状态 | 解释 |
|---|---|
| 退出 3，`hold`，`phase=plan` | 只固定视图、方法和输入身份。没有测量。 |
| 退出 3，`hold`，`phase=diagnostics` | 查看 `methods` 中各自的 `coverage` 和 `common` 中所有方法共同的 `planned`、`evaluable`、`complete`。逐图看 `common.views[].missing` 和各方法的 `reason`。不可用值为 `null`。没有汇总、删行或重排。 |
| 退出 2，`rejected` | 原件或版本不符、零有效像素、重复文件、计划冲突或多报视图等。整次不出具分数。 |
| 其他退出或缺少完整回执 | 未核验。 |

`missing_prediction` 是缺行，`missing_file` 是缺文件。分组、参考、掩膜或预测摘要不符，尺寸错误或方向不明确时，对应行保留且两种结果都为空。两种范围分开统计。若各方法各有一张但对应不同视图，共同数为 0，计划数仍为 2。即便完整也始终保留 `held_out_verified=false`、`fair_scoring_admitted=false`、`training_admitted=false` 和 `camera_crop=unverified`。不计算 LPIPS。RC95 原导入与训练流程仍不应用外部掩膜。

每一行分别调用原有 `measure_image_quality`，`whole` 使用全图，`masked` 仅使用指定掩膜。编码 RGB8 除以 255，无色彩转换。MSE 按有效 RGB 通道数计算，PSNR 峰值为 1，零误差沿用 `positive_infinity` 标记。SSIM 只计完整有效的 11×11 高斯窗。每项列出像素、通道和窗口数。掩膜有有效点却无完整窗口时，原评价器拒绝整次掩膜测量，`no_complete_ssim_window` 下三项掩膜指标均未知，保留可测的整图结果。任一边不足 11 像素时两种测量都不可用。

## 可复跑的 Linux CPU 对照

```sh
python -B -m unittest -v scripts.test_check_masked_image_evidence
python -B -m unittest -v native.worker.test_image_quality_measurement
```

可在仓库根目录的 Python 中试跑一组临时合成文件。测试助手只在临时目录内生成示例。将其用于新建空目录，勿指向已有资料。

```python
from pathlib import Path
from tempfile import TemporaryDirectory
from scripts.test_check_masked_image_evidence import prepare, invoke

with TemporaryDirectory() as demo:
    args, predictions = prepare(Path(demo) / "example")
    result = invoke(*args)
    assert result.returncode == 3
    print(result.stdout.decode("utf-8"))
```

- 基线 [RC95 8f93daed](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/8f93daed001f5146b7a1c52480ab5b9cd75be825)。Linux CPU，Python 3.12.16、Pillow 13.0.0、NumPy 2.3.5。新命令 13/13，既有图像测量模块 28/28，无失败、错误或跳过。完整输出在同环境重复运行及整组搬移后逐字节一致。
- 两方法、两张测试图，共 4 对。首张 16×12，两个黑像素各被一个方法改白。整图均为 MSE 1/192、PSNR 22.833012 dB、12 窗。掩膜有效 180 像素、10 窗。A 改的是无效点，MSE 0。B 改的是有效点，MSE 1/180、PSNR 22.552725 dB。第二张为全有效的相同像素对照。另测 18×14 混合尺寸、缺行缺图、空清单、同路径及摘要冲突等。
- 用 RC95 原测量函数和当前普通无掩膜 CLI 在同一路径生成的 JSON 相同，本次 2118 字节。另用 `load_training_batch_plan` 重开原有 COLMAP 文本、二进制两份搬移合成计划，各自 18 项来源指纹及计划摘要一致，原 RC95 托管副本回执内容相同，各组 29 个文件前后摘要不变。每组两项任务未启动。此项单独复核，未计入上述方法数。
- 此独立源码命令未改变原评价器、批次、训练或检查点。未运行真实模型、训练、Windows、GUI、GPU 或安装流程。合成数值不能用于真实方法排名或实际精度声明。
