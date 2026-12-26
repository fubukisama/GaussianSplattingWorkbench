# RC26 可选科研命令行工具

基于 RC26 [`a31f9bbcc05b48abb639d8768d6861ca0ab2be2f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f)，源码树为 `f174a35d047768472ec3904de62644315e132967`。在仓库根目录用已有的 Python 3 环境运行。四项检查相互独立，可只运行需要的那一项。沿用桌面 RC26，未增加桌面入口、变更计分公式、发布安装器或安装更新。

| 需要回答的问题 | 使用说明及读取范围 | 原始提交 |
| --- | --- | --- |
| 坐标存储能分辨给定间隔吗？ | [二进制 PLY 的数值间距](PLY_COORDINATE_PRECISION.zh-CN.md)及 [LAS / LAZ 的头部比例与偏移](LAS_COORDINATE_PRECISION.zh-CN.md)。不解码 LAZ 点。缺单位时保留未知。 | [`eac43d9e38f7e83188fcc379ba9013e91f0a7f3b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/eac43d9e38f7e83188fcc379ba9013e91f0a7f3b)，已包含 [PLY](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/974605e446552c79350a541736fd4aec5ff30a90) |
| 图像配对是否有明确的相机记录？ | [准备 v1 清单](TRAINING_QUALITY.md#prepare-an-advanced-manifest-offline)。手工提供双方相机、裁剪与文件对应，检查已有摘要并补齐缺失的摘要。 | [`fafdb65c1d20a451bc6f4a2f0332468f84e8047c`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fafdb65c1d20a451bc6f4a2f0332468f84e8047c) |
| 定尺度 JSON 和观测表能否对应？ | [核对保存的报告与 CSV](MEASUREMENT_RECORD_PREFLIGHT.zh-CN.md)。区分输入声明与拟合倍率，保留空残差。 | [`1cc53c910fb09cfbc2ea81243f1de6ccae57c211`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1cc53c910fb09cfbc2ea81243f1de6ccae57c211) |
| 指定的构件标识在对照文件中还存在吗？ | [核对 GLB / glTF 自定义字段](bim-identity/README.zh-CN.md)。须提供人工映射与源文件摘要。 | [`5888c54bcf65014c88e04e4ece99354c5780be39`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5888c54bcf65014c88e04e4ece99354c5780be39) |

坐标与图像工具从 RC24 分出，另外两项从 RC25 分出。RC26 已包含这两个共同祖先。仅三语更新日志的增量重叠，合并时保留各自条目。原工具文件沿用对应提交。未引入 PTX 坐标预检、多方法比较、照片重建修补、Windows 验收计划或进度索引。

## 按需运行

以下文件名为占位符，按实际输入替换。前两条只读取点云。第三条按原有规则写新报告。第四条仅在显式加上 `--prepare-manifest` 时写新清单，可将该清单交给第三条测量。两种图像命令都拒绝覆盖目标。未提供双方相机时，保留普通配对并省略 `pairing`，不要凭图像尺寸补造相机。

```sh
python3 -B scripts/ply_coordinate_precision.py wall.ply --gap-mm 5
python3 -B scripts/las_coordinate_precision.py wall.las --gap-mm 5
python3 -B scripts/measure_image_quality.py --manifest views.json --output report.json
python3 -B scripts/measure_image_quality.py --prepare-manifest --manifest draft.json --output paired.json
```

下面两条使用随库合成样例，可直接运行。定尺度样例应返回 0。构件样例有意省去第二个标识，返回 1 表示需要复核。省略最后一个对照文件时仅查源端，应返回 0。

```sh
python3 -B scripts/measurement_record_preflight.py docs/examples/camera-scale-p1/record-preflight/solution.json docs/examples/camera-scale-p1/record-preflight/observations.csv
python3 -B scripts/audit_bim_identity.py docs/bim-identity/mapping.json docs/bim-identity/source.gltf docs/bim-identity/comparison.gltf
```

**请保留原文件、显式单位、原始映射和版本。** 存储间距不能证明测量或配准精度。图片指标不能证明视图独立、几何真值或训练集划分。匹配的记录不能证明底层模型准确。对照端只检查指定字段，无法证明 IFC 语义或几何归属。本例的对照 glTF 为手工合成。图像报告可能含已解析的文件路径，分享前请审阅。

## 最小复验

以下命令使用现有 CPU 环境。本次为 Linux、Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3。LAS / LAZ、定尺度、构件核对只用标准库。PLY 读取还需要 NumPy 与 plyfile，图像测量需要 NumPy 与 Pillow。

```sh
python3 -B -m unittest -v scripts.test_ply_coordinate_precision scripts.test_las_coordinate_precision native.worker.test_image_quality_measurement scripts.test_measurement_record_preflight scripts.test_bim_identity
python3 -B scripts/test_rc26_research_tools.py -v
```

第二条使用临时目录和独立进程逐项调用实际脚本，校验样本原始字节。缺少 RC26 基准时会给出 `baseline_status=not_run`。要验证相同输入下的原版与合并版输出，可从已有本地 Git 历史中只提取下列五个文件。在 Linux shell 中运行，使用新的临时目录。

```sh
ref=$(mktemp -d) &&
git archive a31f9bbcc05b48abb639d8768d6861ca0ab2be2f \
  scripts/measure_image_quality.py native/worker/image_quality_measurement.py \
  native/backend/__init__.py native/backend/atomic_file.py native/backend/camera_dataset.py | tar -xf - -C "$ref" &&
python3 -B scripts/test_rc26_research_tools.py --rc26-root "$ref" -v
```

脚本先校验五个原版文件的 SHA-256，复制已核对的字节到临时目录。两个入口在相同图像路径下运行，分别比对文件和标准输出。每组 `baseline_status=byte_equal` 表示原始 JSON 逐字节相等。不同运行的目录名可能不同，不应跨目录直接比较整份报告的 SHA-256。

### Linux CPU 合成结果

原版图像套件通过 28 项。组合后通过既有测试 69 项（PLY 5、LAS / LAZ 10、图像 30、定尺度 9、构件 15）及组合测试 3 项。原版套件单列，避免重复计数。

- 两种图像输入分别为普通清单、带显式相机和裁剪的已准备清单。16×16 RGB8、通道值 0 对 2、掩去前两行。两组默认报告均与 RC26 逐字节相等，均为 224 个有效像素、672 个通道值、24 个完整 SSIM 窗口，PSNR 42.110204 dB、SSIM 0.619138。`split=unverified` 且 `held_out_verified=false`。无相机声明时请求准备清单返回 2，未留下新文件。
- Y 约 4 200 100 m 时，二进制 float32 PLY 的间距为 500 mm，示例 LAS 的 Y 网格为 1 mm。Z 单位缺失时不换算。仅含头部和 VLR 的 LAZ 样例，负载状态为 `unknown`。
- 定尺度样例的两行相符，输入 0.01 m/单位、拟合 0.02 m/源单位，1 个残差不可用。缺表时为 `unknown`。两条构件映射在源端唯一，对照端为 `unique` 和 `not_found`。
- 仅覆盖上述合成与 CLI 路径。未重跑原生桌面、训练、Windows、实体 GPU、真实建筑或真实 IFC 验收。RC26 既有风险仍需单独跟踪。
