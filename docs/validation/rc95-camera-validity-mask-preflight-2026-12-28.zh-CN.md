# RC95 · 外部去畸变 COLMAP 有效像素掩膜预检

**只读核对，训练和公平计分均暂缓。** 此命令用于外部去畸变后配套的针孔照片、相机和逐视图有效区。普通固定相机导入不会携带相邻掩膜。预检不会拦截其他命令、修改旧工程、写入托管目录或替代训练准入。若掩膜确实必要，请保留整套原件和首次回执，不要把普通导入结果当作已应用掩膜的数据。

[只读命令](../../scripts/check_colmap_validity_masks.py) · [合成夹具与测试](../../scripts/test_check_colmap_validity_masks.py) · [合成回执、旧计划及计数](rc95-camera-validity-mask-preflight-2026-12-28.json) · [RC91 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/8bf840a36af430b3d19acd60b797dbdc6f274437)

## 从源码根目录试跑

使用已有 Python、Pillow 和 NumPy。第一行只用于创建全新的合成示例，输出目录必须不存在。第二行是实际只读入口。无需传入训练配置。

```sh
python -B -c "from pathlib import Path; from scripts.test_check_colmap_validity_masks import fixture; p=Path('tiny-colmap'); p.mkdir(); fixture(p, 'txt')"
python -B -m scripts.check_colmap_validity_masks --root tiny-colmap --mapping tiny-colmap/mapping.json
```

标准输出是一份 UTF-8 JSON。先查看退出码和 `status`，再将完整回执独立留存。不要把终端输出重定向到原始资料或旧回执。

| 结果 | 含义与后续动作 |
|---|---|
| `3` · `hold` | 映射核对通过。即使全为 255，`masks_applied`、`training_admitted`、`fair_scoring_admitted` 仍均为 `false`。保留 `version`，用原值复核。 |
| `2` · `rejected` | 本组不可用。按 `code` 核查路径、声明和原始资料，不发布部分视图。 |
| 其他异常或无完整回执 | 未核验。不要沿用旧成功结果。 |

搬移后仍需独立保留输入根目录和映射。将 `SAVED_VERSION` 替换成首次回执的 64 位 `version`。最后一条可选，仅在已有可核对的普通托管副本时使用，无需为预检生成该副本。

```sh
python -B -m scripts.check_colmap_validity_masks --root MOVED_ROOT --mapping MOVED_ROOT/mapping.json --expected-version SAVED_VERSION
python -B -m scripts.check_colmap_validity_masks --root MOVED_ROOT --mapping MOVED_ROOT/mapping.json --expected-version SAVED_VERSION --managed-root EXISTING_MANAGED_COPY
```

## 如何填写映射

使用可信导出记录明确给出以下字段。可先查看上面的 `tiny-colmap/mapping.json`。所有相对路径都从所选 `--root` 解析，使用 `/`，保留大小写。摘要为相应文件全部原始字节的 SHA-256 小写十六进制，可对每个已知文件单独使用 `Get-FileHash -Algorithm SHA256 -LiteralPath FILE` 并转小写。

| 字段 | 约定 |
|---|---|
| `schema`、`alignment` | 固定为 `gsw.colmap_validity_masks/1`、`same_decoded_grid`。只有确认使用同一次去畸变、相同裁剪、方向和像素网格时才声明。 |
| `model` | 明选 `sparse/0/cameras.txt` 或 `sparse/0/cameras.bin` 等实际相机路径，配同目录同格式 `images` 表和原生读取器支持的配套资料。 |
| `cameras_sha256`、`images_sha256` | 相机表和位姿表各自的文件摘要。 |
| `views[]` 的 `source_image_id`、`image_path`、`image_sha256` | COLMAP 的 IMAGE_ID 十进制字符串、包含 `images/` 的完整相对照片路径及摘要。不能只按文件名配对。 |
| `views[]` 的 `split`、`mask_path`、`mask_sha256` | 每视图明确 `train`、`val` 或 `test`，独立掩膜文件的相对路径和摘要。必须覆盖全部视图。不同文件允许共用相同图案，不能重复指向同一文件。 |

入口限定无方向歧义的单帧 RGB8 PNG/JPEG 和同尺寸、无透明度的灰度 8 位 PNG。0 无效，255 有效。每张至少一个有效像素。单文件上限 128 MiB、单图上限 64×1024² 像素、映射上限 16 MiB。不会旋转、重采样、另行搜寻掩膜或按黑色猜测。错尺寸、非二值、重复、跨组重复照片字节、映射缺项、标定不符等会拒绝。同尺寸与摘要不能独立证明外部几何对齐、无泄漏或相机标定正确。

预检版本绑定映射原始字节、相机数据身份、分组、逐视图摘要及计数。重新排版映射也会改变版本。`data_identity` 仍沿用普通相机合同，不能代替 `version`。`--managed-root` 要求提供首次版本、与输入分开的既有目录，并复核默认导入的规范清单、照片、分组摘要、元数据记录和标定归档。它不跟随历史来源绝对路径，也不补签旧批次。若 `managed_*` 或 `version_mismatch` 被拒绝，应找回对应原件和原回执，保留旧版本。

## 为什么暂缓

- [COLMAP 读取](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/native/backend/camera_dataset.py#L999) 与 [托管导入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/native/worker/camera_import.py#L285) 只按原有合同携带资料。[锁定准入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/native/backend/camera_admission.py#L55) 仍只验证相机数据身份。
- [共享训练入口](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/native/worker/canonical_training.py#L365) 对 3DGS 和 2DGS 均没有传入这份外部有效区。[可选监督](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/native/worker/quality_supervision.py#L682) 不会自动排除原有全图损失中的无效像素。[图像对照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/native/worker/image_quality_measurement.py#L416) 可独立接收逐对掩膜，仍不能自动证明留出集独立。
- [批次来源](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/native/backend/training_batch_plan.py#L13) 中的 18 个文件保持原字节。若要接入训练，须另行版本化托管复制、重开与检查点身份，逐条验证两个后端的缩放、损失、有效区域和评价分母，再显式新建批次。

## Linux CPU 复核

```sh
python -B -m unittest -v scripts.test_check_colmap_validity_masks
```

最终 10/10 通过。开发首轮 7 通过、1 测试错误，原因是测试将 `evidence.views` 误当顶层 `views`。修正测试取值后补充了托管摘要、透明度等边界，未修改评价器。

文本和二进制各用三张 16×12 合成照片，每组各一张。两份原 RC91 计划各含 3DGS 和 2DGS 两个未执行任务。当前源码重新打开原计划与迁移副本，18 个来源指纹一致，状态均为 ready、尝试数 0。对照仅保留相同的 `images/` 和 `sparse/`，使用相同分组导入，得到逐字节相同的 `camera_dataset.json`。另测 3 张 RGB8 JPEG 配灰度 PNG 的文本模型和托管复核。

独立图像评价时，每次只把一个黑像素改成白色。不指定掩膜时两次 MSE 均为 1/192。显式传入左边一列无效的掩膜后，改变无效像素得到 0，改变其右侧有效黑像素得到 1/180。完整 SSIM 窗口从 12 个变为 10 个。没有运行真实训练、渲染、Windows、GUI 或 GPU，也未安装或发布。

## English

Run the source commands above with an explicit mapping for every image. Use the same decoded grid and split, one grayscale PNG per view, 0 invalid and 255 valid. Exit 3 confirms the mapping only. Keep the original bundle and receipt, and pass its `version` on recheck. Exit 2 rejects the group. This read-only tool neither imports masks nor enables masked training or fair scoring. Standard import still ignores adjacent masks.

## 日本語

上記のコマンドでは全画像について、同じ画素格子に対応するマスクとデータ区分を明示します。各画像に 8 ビットのグレースケール PNG を用意し、0 を無効、255 を有効とします。終了コード 3 は照合済みで、学習と採点は保留です。元の一式と初回の結果を保管し、再照合では同じ `version` を指定してください。2 は組全体の拒否です。通常のインポートは隣接するマスクを取り込みません。既存のプロジェクトや学習条件は変更しません。
