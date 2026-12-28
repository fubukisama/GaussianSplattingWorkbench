# RC69　定长二进制 PLY 坐标导出

[RC68 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/80199efd8cf6b2dcf492b8c0ec7dbbc42d68d888) · [复跑脚本](rc69-coordinate-read-2026-12-28.py) · [启用取消轮询的记录](rc69-coordinate-read-2026-12-28-poll.json) · [无取消文件的对照](rc69-coordinate-read-2026-12-28.json)

**三组 Linux CPU 合成数据的完整导出命令耗时中位数下降 78.0% 至 83.4%。** 使用[桌面端调用的命令](../../native/src/ModelExport.cpp#L352)及取消轮询参数。结果涵盖子进程启动、解释器和模块加载、读取、坐标转换、来源核验、写出及退出。未计入 Qt 的进程管理或界面时间。

## 瓶颈和改动

在 [坐标导出器](../../native/backend/camera_scale_export.py) 中，原先禁止映射源文件时，plyfile 1.0.3 对二进制顶点逐个标量读取。优化前单独剖析三组输入，解码分别占导出主函数耗时约 92.6%、91.5%、95.3%。表二是随后进行配对比较时重新记录的分段结果。

只对单个非空 `vertex` 表、无列表属性、二进制有效载荷长度精确匹配的输入，按原有库的字节序和结构化类型直接读入独立数组。每块至多 4 MiB，块间检查取消。短读会停止写出。保留原来的输入哈希、发布前复核、裁剪、双精度坐标、属性、投影和单位计算。未建立跨任务缓存，未改变样本数、阈值、训练或检查点。

文件头沿用 plyfile 1.0.3 的私有 `_parse_header`。若该入口缺失或不可调用则用原完整读取器。ASCII、列表、多个元素、长度不匹配继续走原解码，可能多解析一次头部。未实测其他库版本的私有接口兼容性，特别是 SuGaR 环境固定的 0.8.1。未测这些回退路径的速度。

## 配对测量

Linux，Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3，限制 OpenBLAS、OMP 和 MKL 为单线程。种子 20261228。点云用小端、双精度 XYZ、大原点和附属属性，2DGS 用大端 25 字段，3DGS 用小端 62 字段。源 PLY 分别为 2,425,079、2,458,205 和 4,064,762 字节。每种输入在同一临时目录重复读取，文件缓存未清空。每种条件先单独剖析两版各一次，再用未插桩的新进程交替先后顺序测六对。时钟为 `perf_counter_ns`，CPU 时间及峰值常驻内存来自 Linux `wait4`。

**表一　有取消文件轮询。** 实际未请求取消。墙钟时间给出中位数 [最小–最大]，降幅按两版中位数计算。末两列为中位数。

| 输入 | 顶点数 | RC68 墙钟 ms | RC69 墙钟 ms | 降幅 | CPU ms，前 → 后 | 峰值 RSS KiB，前 → 后 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 点云 | 65,536 | 808.5 [737.6–852.2] | 177.8 [141.7–218.3] | 78.0% | 802.3 → 173.6 | 38320 → 38296 |
| 2DGS | 24,576 | 824.6 [805.3–919.3] | 176.6 [163.1–212.5] | 78.6% | 820.2 → 173.8 | 38416 → 38944 |
| 3DGS | 16,384 | 1125.5 [1029.1–1260.8] | 187.2 [152.0–238.5] | 83.4% | 1121.0 → 184.6 | 39932 → 40338 |

三组峰值 RSS 中位数分别变化 −24、+528 和 +406 KiB，未观察到一致的内存节省。分块读取仍需完整的输入顶点数组和原有输出数组。

**表二　剖析和独立对照。** 前两列数值来自启用轮询时单独计时的主函数，不包括进程启动。最后两列为不传取消文件时另六对完整进程的墙钟结果。

| 输入 | 解码 ms，前 → 后 | RC68 解码占主函数 | 无轮询中位数 ms，前 → 后 | 降幅 |
| --- | ---: | ---: | ---: | ---: |
| 点云 | 568.05 → 3.15 | 90.8% | 750.1 → 152.7 | 79.6% |
| 2DGS | 567.31 → 1.24 | 95.2% | 748.7 → 185.2 | 75.3% |
| 3DGS | 936.54 → 4.34 | 95.5% | 1226.9 → 198.6 | 83.8% |

两种条件共 36 对，候选版 36/36 更快。每个输入的 PLY、相机、坐标 JSON、含进度的标准输出均与基线逐字节一致，输入 PLY 与记录的 SHA-256 未变。剖析记录中每次导出仍调用 8 次 `_hash`。各次读写和进程调度会波动，不能把这些合成结果外推到整套软件、冷盘、超大文件或真实训练。

## 复跑和回归

已有两个对应的源码根目录和依赖时，在候选版仓库根目录执行。将环境变量 `RC68` 指向上方固定基线，将 `TMPDIR` 设为可用的临时目录。脚本在 Linux 上输出原始 JSON。每次仅保留当次合成输入和一份输出。

```sh
python3 -B docs/validation/rc69-coordinate-read-2026-12-28.py --baseline "$RC68" --candidate . --pairs 6
python3 -B docs/validation/rc69-coordinate-read-2026-12-28.py --baseline "$RC68" --candidate . --pairs 6 --no-cancel-file
python3 -B -m unittest \
  native.backend.tests.test_camera_scale_export \
  native.backend.tests.test_recorded_ply_export \
  native.backend.tests.test_quality_mip_export
python3 -B -m unittest -v \
  native.worker.test_quality_delivery.QualityDeliveryTests.test_worker_delivers_the_validated_nested_fused_file_and_preserves_raw_and_bundle \
  native.worker.test_quality_delivery.QualityDeliveryTests.test_cancel_and_late_raw_entry_changes_never_report_quality_delivery_ready \
  native.worker.test_quality_delivery.QualityDeliveryTests.test_raw_fused_hash_and_cross_contract_mismatches_fail_without_reclassifying_training \
  native.worker.test_quality_delivery.QualityDeliveryTests.test_canonical_output_spelling_change_keeps_nested_mip_delivery_and_receipt
```

- 三个导出模块 **72/72** 通过，含 [3 个新增回归](../../native/backend/tests/test_recorded_ply_export.py)。覆盖大小端混排属性和裁剪、跨 4 MiB 读取时取消后同名重试、ASCII、列表、网格、尾随字节及截断文件。原有变换、质量、来源变化与取消测试保留。
- 第一次运行上述模块的隔离副本缺少工作进程及来源指纹引用的模块，两个测试方法产生三条错误。补齐和基线哈希一致的文件后原样重跑通过，未关闭来源校验。
- 另测 Full Mip 合成交付、变更、取消和路径记录 **4/4** 通过。使用 CPU 夹具，未执行实际训练、Windows、GPU、原生界面、实景或完整构建。独立源码候选，未发布或安装。
