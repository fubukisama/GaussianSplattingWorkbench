# RC142 · 训练视图掩膜的独立只读核对

基于 [RC135 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/77aae604ef0775f693f412e0b8f481edef70dbf5)。本项仅新增命令、测试和说明，训练准入、批次、检查点、相机和通用监督规则保持原样。

**何时使用**　已人工核对过原图和掩膜，希望在交接或再次使用时，确认当前 `gsw.quality_supervision/1` 的训练视图仍对应那一份记录。两张同尺寸掩膜互换并一起更新摘要，或改变标签含义，都可以组成一份内部一致的新声明。[RC95](rc95-camera-validity-mask-preflight-2026-12-28.zh-CN.md) 处理原始 COLMAP 二值有效性映射，本命令覆盖固定相机数据集上的三类监督掩膜。

## 三步复核

1. 在原始导出或人工复核时，独立保存一份下面格式的 UTF-8 JSON。另行留存**文件原始字节**的 SHA-256，并记录复核依据。没有独立记录时，先回到原图、掩膜标注及处理记录逐图核对。从当前待查清单抄出一份记录无法补证来源。
2. 在可信源码根目录，使用已能导入 NumPy、Pillow 的解释器，指定固定数据集、当前监督清单、独立记录及此前留存的摘要。三个路径都要写绝对路径。数据集参数接受已管理目录或相机 JSON。示例中的路径、摘要均需换成自己的值。
3. 看 UTF-8 JSON 和退出码。**3 / hold** 表示绑定一致，仍需人工核实裁剪、缩放、逐像素对齐、无效区域依据和记录来源。**2 / rejected** 表示不一致、资料不足或超出本工具范围，先按错误码和 `differences` 等字段定位。保留旧资料，在新副本核实后再查。工具不自动生成记录、不修改图片、不应用掩膜、不授权训练或计分。

```sh
python3 -I -B scripts/check_supervision_mask_bindings.py \
  --dataset "/data/review/cameras" \
  --supervision "/data/current/supervision.json" \
  --receipt "/data/review/review.json" \
  --expected-receipt-sha256 "$REVIEW_SHA256"
```

### 独立记录格式

```json
{
  "schema": "gsw.reviewed_mask_bindings/1",
  "dataset_identity": "<固定相机数据集的 data_identity>",
  "pixel_coordinates": "pixel_border",
  "views": [
    {
      "view_id": "A",
      "image_sha256": "<原图文件摘要>",
      "width": 8,
      "height": 6,
      "K": [[8, 0, 3.25], [0, 9, 2.75], [0, 0, 1]],
      "mask_sha256": "<掩膜文件摘要>",
      "labels": {"invalid": 0, "foreground": 255, "background": 127}
    }
  ]
}
```

所有摘要为 64 位小写十六进制。宽高为原图像素数，K 采用相机清单归一到像素边界的数值，三个标签是互异的 0–255 整数，以原始标注定义为准。每个 train 视图恰好一行，排除 val 和 test。通过 `view_id` 对齐，允许清单换序。独立记录自身的排版、换行或换序均会改变文件摘要。监督声明的重新排序也可能改变其原有身份，工具不重签历史任务。

## 证据范围和限制

- [命令](../../scripts/check_supervision_mask_bindings.py) 调用原有 [固定相机校验](../../native/backend/camera_admission.py) 复算数据集身份和图像摘要，将原图网格交给 [监督加载器](../../native/worker/quality_supervision.py) 的 `kind="mask"` 路径，沿用其成员、标签、解码和像素约定检查。独立记录还要求几何数值精确一致。当前清单声明 `opencv_integer` 时沿用加载器的主点半像素换算。
- 本轮只核对原尺寸、无额外权重或配准的掩膜。含 `registration` 或掩膜 `weights` 时报告 `unreviewed_registration_or_weights`。原有工作流仍可按原规则处理。深度、降采样训练、几何覆盖、实际损失与质量均未核验。任何 RGB 值都不会用作有效性判据。
- 对上原始摘要只能说明与给定记录一致。若记录与其摘要一起被换成另一份声明，结果也可能一致。请分开保管并人工确认来源。匹配前复读输入会增加 I/O，核对期间请保持文件静止。两次读取无法保证并发写入下的原子快照。
- `binding_mismatch` 列出差异视图和字段，`receipt_members_mismatch` 列出缺失和多余成员。原有加载器拒绝时保留错误码。JSON 输出会包含必要的视图 ID 和摘要，请按数据权限保存。

## 实测

[可复跑测试](../../scripts/test_check_supervision_mask_bindings.py) · [逐项退出、版本、摘要和两视图示例](./rc142-mask-binding-preflight-2026-12-29.json)（`example_review` 仅演示字段，原始 JSON 文件字节以测试夹具为准）。

Linux CPU，Python 3.12.16，NumPy 2.3.5，Pillow 13.0.0。新建两张训练图和一张留出图。原分辨率相机准备与真实监督加载器接受三份不同身份的新声明，均统计前景 2、背景 92、无效 2。表中为 A 视图的前景权重。

| 当前声明 | 黑色像素 (0,0) | 彩色占位 (1,0) | 用原独立记录核对 |
|---|---:|---:|---|
| 原声明 | 1 | 0 | 3，暂缓 |
| 对调两份掩膜及其摘要 | 0 | 1 | 2，A、B 的 mask_sha256 |
| 对调 A 的无效和前景标签 | 0 | 1 | 2，A 的 labels |

```sh
python3 -I -B scripts/test_check_supervision_mask_bindings.py -v
```

- 新测试首轮 13/13。记录逐项结果时复跑同一组，34 次实际命令中 6 次暂缓、28 次预期拒绝。逐次对比输入和既有结果的文件清单及 SHA-256，均未变。覆盖换序、同名替换并重算摘要、原件恢复后重试、旧裁剪内参、尺寸、成员、图像与记录变更。命令无输出文件选项。
- 沿用的监督与批次用例 9/9 通过，含原加载器取消、已注册掩膜和锁定计划预览。复跑前将 `GSW_SUPERVISION_TEST_ROOT` 与 `GSW_CAMERA_P1_TEST_ROOT` 指向独立临时目录，再用 JSON 内 `test_run.unchanged_regressions` 的命令前缀和测试名。
- RC135 与本候选在同一合成输入上的 18 个来源指纹、两次运行的批次计划摘要和检查点身份函数结果一致。未加载旧优化器状态。未执行真实训练、GPU、Windows、桌面界面、实景标定、安装或发布。
