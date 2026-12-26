# RC26 可选科研命令行工具

基于 RC26 [`a31f9bbcc05b48abb639d8768d6861ca0ab2be2f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f)，源码树为 `f174a35d047768472ec3904de62644315e132967`。在仓库根目录用已有的 Python 3 环境运行。九组工具相互独立，可只运行需要的那一项。沿用桌面 RC26，未增加桌面入口、变更计分公式、发布安装器或安装更新。

首次使用精简源码包请先看[快速开始与依赖检查](RESEARCH_TOOLS_QUICKSTART.zh-CN.md)。源码包内可直接查看根目录的 `README.zh-CN.md`。

| 需要回答的问题 | 使用说明及读取范围 | 原始提交 |
| --- | --- | --- |
| 坐标存储能分辨给定间隔吗？ | [二进制 PLY 的数值间距](PLY_COORDINATE_PRECISION.zh-CN.md)及 [LAS / LAZ 的头部比例与偏移](LAS_COORDINATE_PRECISION.zh-CN.md)。不解码 LAZ 点。缺单位时保留未知。 | [`eac43d9e38f7e83188fcc379ba9013e91f0a7f3b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/eac43d9e38f7e83188fcc379ba9013e91f0a7f3b)，已包含 [PLY](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/974605e446552c79350a541736fd4aec5ff30a90) |
| 图像配对是否有明确的相机记录？ | [准备 v1 清单](TRAINING_QUALITY.md#prepare-an-advanced-manifest-offline)。手工提供双方相机、裁剪与文件对应，检查已有摘要并补齐缺失的摘要。 | [`fafdb65c1d20a451bc6f4a2f0332468f84e8047c`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fafdb65c1d20a451bc6f4a2f0332468f84e8047c) |
| 定尺度 JSON 和观测表能否对应？ | [核对保存的报告与 CSV](MEASUREMENT_RECORD_PREFLIGHT.zh-CN.md)。区分输入声明与拟合倍率，保留空残差。 | [`1cc53c910fb09cfbc2ea81243f1de6ccae57c211`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1cc53c910fb09cfbc2ea81243f1de6ccae57c211) |
| 指定的构件标识在对照文件中还存在吗？ | [核对 GLB / glTF 自定义字段](bim-identity/README.zh-CN.md)。须提供人工映射与源文件摘要。 | [`5888c54bcf65014c88e04e4ece99354c5780be39`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5888c54bcf65014c88e04e4ece99354c5780be39) |
| PTX 的站头与点记录是否完整？ | [Cyclone ASCII PTX 扫描站预检](PTX_STATION_PREFLIGHT.zh-CN.md)。可只读首站头，或逐站检查全部记录和缺测格。 | [`292c9fccc9cfa4dcadf39ab257c346cf2222e372`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/292c9fccc9cfa4dcadf39ab257c346cf2222e372) |
| 不同方法的几何结果是否具备相同评价条件？ | [并排审阅 2 至 64 份主报告](GEOMETRY_COMPARISON.zh-CN.md)。核对声明的参考、评价坐标系、ROI、阈值、采样与距离算法。 | [`fdc8deed5fe27ea3ed5fdad6fde96029adc0455e`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fdc8deed5fe27ea3ed5fdad6fde96029adc0455e) |
| E57 文件头和 XML 声明了哪些扫描站？ | [读取 E57 声明](E57_STATION_PREFLIGHT.zh-CN.md)。不解码点流，不统计有效点。 | [`5199870bfe4fa7f2b42843366570c5fe8a4d13d7`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5199870bfe4fa7f2b42843366570c5fe8a4d13d7) |
| 保存的资源记录支持哪些结论？ | [离线核对已有事件和采样](RESOURCE_RECORD_PREFLIGHT.zh-CN.md)。未启动训练，不推断峰值迭代或性能排名。 | [`c7c3e7b95efac27f1d6dd02542e921fb12ec9e78`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c7c3e7b95efac27f1d6dd02542e921fb12ec9e78) |
| 恢复前所选工作 PLY 与旧记录相符吗？ | [核对快照和指定文件](SNAPSHOT_IDENTITY_AUDIT.zh-CN.md)。需独立可信的备份记录，缺少基准保留未知。 | [`3e01242b158866b8bb86100ba6673e75d2e4af4a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3e01242b158866b8bb86100ba6673e75d2e4af4a) |

本版在[便携组合 `aa084081`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa084081f00e40530722a8144827e1c22cb612a4) 的基础上加入上述最后两项。此前的[四格式统一预检](SCAN_PREFLIGHT.zh-CN.md)和[中日文及空格路径检查](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e9226ce3f4defa31f017627ec287963654eca9b0) 继续可用。未加入桌面、坐标写回或照片检查改动。

```sh
python3 -B scripts/scan_preflight.py --summary zh_CN --ptx-full -- "建筑 A/北棟 [01].ply" "测量 2/点云.las" "-外壁 スキャン.ptx" "東京 01.e57"
```

请替换为实际路径。统一入口按输入顺序给出文本摘要。三种语言的示例和中途取消规则见[快速开始](RESEARCH_TOOLS_QUICKSTART.zh-CN.md)。单格式工具仍提供 JSON。

**照片检查的独立记录**　[测试修正及验证说明 98760b70](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/98760b703c7c58805d5b7328331f48f34a392405/docs/validation/reconstruction-review-2026-12-26.md) 记录了 RC25、RC26 在 Linux Qt / Mesa 上均为 8/12 的原因。两项来自弹出菜单点击未触发动作，另两项来自合成远点投影过小。调整测试驱动和合成样本后，中文和英文各通过 12/12，原阈值保留。这是独立的合成测试结果，产品逻辑未改，未验证 Windows。本索引仅链接记录。

## 按需运行

以下文件名为占位符，按实际输入替换。前两条只读取点云。第三条按原有规则写新报告。第四条仅在显式加上 `--prepare-manifest` 时写新清单，可将该清单交给第三条测量。两种图像命令都拒绝覆盖目标。未提供双方相机时，保留普通配对并省略 `pairing`，不要凭图像尺寸补造相机。

```sh
python3 -B scripts/ply_coordinate_precision.py wall.ply --gap-mm 5
python3 -B scripts/las_coordinate_precision.py wall.las --gap-mm 5
python3 -B scripts/measure_image_quality.py --manifest views.json --output report.json
python3 -B scripts/measure_image_quality.py --prepare-manifest --manifest draft.json --output paired.json
```

PTX 第一条仅查首站 10 行。即使返回 0，后续记录、站数与单位仍未知。第二条逐站核对并汇总，默认不推断米制。几何比较的输入是已保存的独立几何评价主报告，标签由使用者指定，输出须为新文件。

```sh
python3 -B scripts/ptx_station_preflight.py survey.ptx --summary zh_CN
python3 -B scripts/ptx_station_preflight.py survey.ptx --full --summary zh_CN
python3 -B scripts/compare_geometry_reports.py --report A A/report.json --report B B/report.json --output review.json
```

E57 只读取文件头和 XML 所在页，退出 0 仅表示读取了所列声明。未核验任意文件的全部页、压缩点流完整性或实际可导入性。位姿不会自动应用。单位、坐标系和测量精度保持未知。

```sh
python3 -B scripts/e57_station_preflight.py stations.e57 --summary zh_CN
python3 -B scripts/e57_station_preflight.py stations.e57
```

几何比较退出 0 时可并排读双向 RMSE 和完整率，退出 2 表示输入或输出错误。缺少身份依据或没有有效距离时退出 3，条件不同则退出 4，这两种状态均不列整组测量值。即使同条件，仍未核实逐点对应、原始文件或参考来源独立性。工具不排名，不验证模型的真实物理精度。

下面两条使用随库合成样例，可直接运行。定尺度样例应返回 0。构件样例有意省去第二个标识，返回 1 表示需要复核。省略最后一个对照文件时仅查源端，应返回 0。

```sh
python3 -B scripts/measurement_record_preflight.py docs/examples/camera-scale-p1/record-preflight/solution.json docs/examples/camera-scale-p1/record-preflight/observations.csv
python3 -B scripts/audit_bim_identity.py docs/bim-identity/mapping.json docs/bim-identity/source.gltf docs/bim-identity/comparison.gltf
```

**请保留原文件、显式单位、原始映射和版本。** 存储间距不能证明测量或配准精度。图片指标不能证明视图独立、几何真值或训练集划分。匹配的记录不能证明底层模型准确。对照端只检查指定字段，无法证明 IFC 语义或几何归属。本例的对照 glTF 为手工合成。几何和图像报告可能含已解析的文件路径，分享前请审阅。

## 最小复验

以下命令使用现有 CPU 环境。本次为 Linux、Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0、Pillow 13.0.0、plyfile 1.0.3。LAS / LAZ、PTX、E57 声明、定尺度、构件核对、资源与快照核查只用标准库。PLY 读取还需要 NumPy 与 plyfile，图像测量需要 NumPy 与 Pillow。几何报告比较需要 NumPy，生成点云评价样例还需要 plyfile。本轮几何点云距离使用已有 SciPy，评价器未作改动。

```sh
python3 -B -m unittest -v scripts.test_ply_coordinate_precision scripts.test_las_coordinate_precision native.worker.test_image_quality_measurement scripts.test_measurement_record_preflight scripts.test_bim_identity scripts.test_ptx_station_preflight scripts.test_compare_geometry_reports native.backend.tests.test_geometry_evaluation scripts.test_e57_station_preflight scripts.test_package_research_tools scripts.test_scan_preflight scripts.test_preflight_resource_records scripts.test_audit_snapshot_identity
python3 -B scripts/test_rc26_research_tools.py -v
```

第二条使用临时目录和独立进程逐项调用实际脚本，校验样本原始字节。缺少 RC26 基准时会给出 `baseline_status=not_run`。要验证相同输入下的原版与合并版输出，可从已有本地 Git 历史中只提取下列八个文件。在 Linux shell 中运行，使用新的临时目录。

```sh
ref=$(mktemp -d) &&
git archive a31f9bbcc05b48abb639d8768d6861ca0ab2be2f \
  scripts/measure_image_quality.py native/worker/image_quality_measurement.py \
  native/backend/__init__.py native/backend/atomic_file.py native/backend/camera_dataset.py \
  native/backend/geometry_evaluation.py native/worker/geometry_evaluation.py native/worker/camera_import.py | tar -xf - -C "$ref" &&
python3 -B scripts/test_rc26_research_tools.py --rc26-root "$ref" -v
```

脚本先校验原版源文件的 SHA-256，复制已核对的字节到临时目录。提供上版五文件基准时，图像仍可核对，几何基准标为 `not_run`。使用完整八文件基准时，图像分别比对报告和标准输出，几何分别比对 `report.json` 及 `distances.npz`。每组 `baseline_status=byte_equal` 表示本组原始文件逐字节相等。报告含输入路径，请在同一轮内比较各自的原版及组合版。

### Linux CPU 合成结果

本轮分项测试 140 项全部通过（PLY 5、LAS / LAZ 10、图像 30、定尺度 9、构件 15、PTX 9、报告比较 3、原评价 20、E57 10、源码包 5、统一扫描入口 10、资源 9、快照 5），另通过组合测试 9 项。

- 两种图像输入分别为普通清单、带显式相机和裁剪的已准备清单。16×16 RGB8、通道值 0 对 2、掩去前两行。两组默认报告均与 RC26 逐字节相等，均为 224 个有效像素、672 个通道值、24 个完整 SSIM 窗口，PSNR 42.110204 dB、SSIM 0.619138。`split=unverified` 且 `held_out_verified=false`。无相机声明时请求准备清单返回 2，未留下新文件。
- Y 约 4 200 100 m 时，二进制 float32 PLY 的间距为 500 mm，示例 LAS 的 Y 网格为 1 mm。Z 单位缺失时不换算。仅含头部和 VLR 的 LAZ 样例，负载状态为 `unknown`。
- 定尺度样例的两行相符，输入 0.01 m/单位、拟合 0.02 m/源单位，1 个残差不可用。缺表时为 `unknown`。两条构件映射在源端唯一，对照端为 `unique` 和 `not_found`。
- 仓库中由独立 pye57 写入的合成 E57 样例声明 2 站，各 1,617 条记录。预检只核对 68 页中的 9 页（第 0 页及第 60 至 67 页），有效点数均为 `null`。未执行 GUI 或点流解码，不能据此推断其他点流完整。
- 两站合成 PTX 在全流模式下共 4 格、3 有效、1 缺测，默认单位未知。截去最后一条记录时首站头通过，全流模式定位第 2 站第 24 行，未给出已确认单位。
- 几何例子以独立的四角参考点云为准，单位 m、每侧请求 4 点、种子 3。A 整体偏移 0.125 m，B 缺一个角。阈值 0.125 m 时分别覆盖 4/4 和 3/4。B 正向 RMSE 为 0 m，反向 0.5 m，1 个有限超阈、0 个非有限缺测。B 改阈值至 0.25 m 后与原 A 不可比，缺参考摘要的旧报告为未知。三份默认几何报告及距离文件均与 RC26 对应结果逐字节相同。
- 合成资源记录报告全步 22 ms，峰值发生迭代为 `null`。未执行的计划和性能排名均保留未知。快照检查分别识别无基准、原件副本与同名同长异内容替换。
- 仅覆盖上述合成与 CLI 路径。未重跑原生桌面、训练、Windows、实体 GPU、真实建筑或真实 IFC 验收。RC26 既有风险仍需单独跟踪。
