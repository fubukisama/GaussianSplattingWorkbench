# RC70 累计候选验收 · 2026 年 12 月 28 日

[RC68 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ac260c1a8908894306227ac6c117cb487151d1c1) · [RC69 原始分块测试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c6726262a0bd3cfd7bf17c2a83af3de89221877d/docs/validation/rc69-coordinate-read-2026-12-28.zh-CN.md) · [RC70 读取兼容性](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/15d491485c01c432e7e5645e94e5e3eaddf7ba3d/docs/validation/rc70-ply-reader-2026-12-28.zh-CN.md) · [Full Mip 文件核对](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9f55f71a8df5611eddb088eb5cb0db85182b6a25/docs/validation/rc68-full-mip-selection-2026-12-28.zh-CN.md) · [本次 CLI 及配对原始数据](rc70-cumulative-2026-12-28.json)

**本次采用带兼容检查的读取器和经过全链核对的 Full Mip 自动选用。** 请勿单独使用未加保护的 RC69 作为更新版本。各独立报告保留各自测试时的状态。本页记录合在同一源码目录后实际复测的范围。未发布或安装。

## PLY 坐标导出

[桌面调用的 CLI](../../native/src/ModelExport.cpp#L544) 对长度精确匹配、单个定长顶点表的二进制 PLY 分块读取，每块至多 4 MiB。仅在 plyfile 发行版本、模块位置与接口签名均匹配时启用。其他布局和无法确认的环境走公开读取器。真实解析失败不会切换解码器重试。仍需完整的输入和输出数组。

Linux CPU，Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0、Pillow 13.0.0。复核了已有 0.8.1 wheel 和模块、1.0.3 模块与先前官方摘要。另以相同的 1.0.3 模块单文件且不带发行元数据，实测只走公开路径。没有更换依赖。**未复现训练环境固定的 NumPy 1.24.4、1.26.4 环境组合**，也未实测其他 plyfile 版本。

- [CLI 回归](rc70-ply-reader-2026-12-28.py) 分别运行 RC68 对照和 RC70 的三种读取环境，共 44 次。每组 7 个合法输入覆盖大小端、2DGS、3DGS、ASCII、列表及网格。累计候选 21/21 成功，比较 PLY、相机、坐标记录、含进度的 stdout 共 84/84 项 SHA-256 与 RC68 相同，输入和旧目标保持不变。
- 每种环境另测四种失败或取消。RC70 共 12/12 符合预期。已登记为短文件时，RC68 退出 1 并给出异常堆栈，RC70 三种环境均退出 2 并返回 `camera_scale_export_invalid_ply`。登记后改变文件仍优先返回 `camera_scale_export_model_hash_mismatch`，已有附件仍返回 `camera_scale_export_requires_new_output`，均退出 2。取消退出 3，无新增半成品。
- 两个正式包各运行坐标、记录 PLY、Full Mip 三个导出模块，分别 76/76 通过，包含块间取消后同目标重试。最初 0.8.1 隔离副本漏带几何测试依赖，首轮 75 通过、1 错误。按源码摘要补齐五个文件后原样重跑。1.0.3 另测模型定尺度 36/36、worker 质量交付选测 4/4，最终各组无跳过。

## 这次加速和兼容性成本

沿用[配对脚本](rc69-coordinate-read-2026-12-28.py)及种子 20261228，plyfile 1.0.3，数值库单线程，每种输入各四对新进程，交替先后顺序。开启进度和取消轮询，不请求取消。时间包含 Python 启动、读取、变换、核验、写出与退出。各表均为中位数。主机负载和文件缓存会影响结果，两轮对照应分别比较。

| 输入 | 顶点数 | RC68 → RC70 墙钟 ms | 耗时下降 | 峰值 RSS KiB 变化 |
| --- | ---: | ---: | ---: | ---: |
| 小端点云 | 65,536 | 838.6 → 212.3 | 74.7% | +776 |
| 大端 2DGS | 24,576 | 822.1 → 212.0 | 74.2% | +830 |
| 小端 3DGS | 16,384 | 1182.5 → 227.2 | 80.8% | +940 |

| 单独复测兼容检查 | 未加强的 RC69 → RC70 墙钟 ms | 增量 ms | RC70 较慢 |
| --- | ---: | ---: | ---: |
| 小端点云 | 148.7 → 181.5 | +32.7 | 4/4 |
| 大端 2DGS | 163.4 → 169.4 | +6.0 | 2/4 |
| 小端 3DGS | 151.2 → 170.5 | +19.3 | 4/4 |

相对 RC68，12/12 对耗时较短。单独对照 RC69 时，10/12 对较慢，启用版本和签名检查后的读取阶段剖析耗时约 20–22 ms，未加强的版本约 1–2 ms。不能把所有墙钟差值都归因于一次检查。两组共 24 对的输入、输出及进度摘要均一致，每次独立剖析仍调用 8 次哈希函数。没有观察到内存节省。未测巨大模型、冷盘、0.8.1 或公开回退的性能、整个桌面操作时间或帧率。

## 归档、回执和旧计划

| 入口 | 同一累计候选的结果 |
| --- | --- |
| 模型定尺度与再次导出 | 2DGS、3DGS 各一份，移走原输入和整组新版本后均成功。原 PLY、坐标记录、相机字节和再次导出的视图保持一致。无相机引用的旧包通过，错配相机、纹理仍拒绝 |
| 普通高斯交付 | 6/6 旧合法文件复用，8/8 手动裁剪、变换或普通点云同名冲突拒绝。保存整组和失败回执后 8/8 在空目标重试通过。14/14 再次复用，14/14 全新交付与既有预期字节一致，578 个原始样本文件不变 |
| [原生回执入口](../../native/src/ModelExport.cpp#L290) | 复用与本树变动原生源文件逐项匹配的 Qt 6.8.2 无窗口探针。34 份普通有效交付全部选用。8 份误报成功、6 份阻塞或失败或取消、12 份证据不足或冲突的旧 Full Mip 全部跳过。旧样本共 632 个文件摘要不变 |
| [完整 Full Mip 流程](../../native/tests/verify_full_mip_selection.py) | 三个读取环境各自调用真实归档与交付函数，使用合成宽度和预览。每组 6 个完整新包加 1 个迁移副本，均 7/7 正确选中并经原生 PLY 加载。每组错迭代 7/7、缺件与错配 26/26、内存中的视图、焦距、位姿与裁剪冲突 28/28 拒绝，每组 522 个文件摘要不变 |
| RC62 至 RC68 锁定计划 | 七份正常合成计划和七份整组迁移副本严格重开，每份 18 项来源指纹、4 个任务、0 次尝试，27 个文件内容不变。来源指纹变化、控制点求解重放冲突和照片改动继续拒绝 |
| 几何评价声明 | 生成新报告及运行记录。携带声明时，RC64 与 RC70 即使报告摘要相同也拒绝混比，退出 4，CSV 仅表头。RC65、RC68 与 RC70 均可比，退出 0。旧报告只读复算验证输入并得到相同距离归档。原始两轴或三轴高斯中心和重名坐标轴仍拒绝 |

[模型归档恢复说明](rc68-model-source-archive-2026-12-28.zh-CN.md)仍适用。**Full Mip 仅模型定尺度仍不能重新绑定质量记录**。自动选用只覆盖有完整清单的受支持 3DGS 包，要求核对原始快照、滤波、融合模型、相机和米制交付。不要删除质量附件或重写摘要。原始模型仍拒绝直接显示，`quality_accepted` 仍为 `false`。[控制点候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)保持独立，旧版成对标签冲突须从原始材料逐对复核，合格后另建版本和批次。

## 复跑入口

在对应的读取器环境中从源码根目录执行。`RC68` 和 `RC69` 分别指向上方固定基线和仅作对照的分块版本。Full Mip 脚本使用[已有原生探针](../../native/tests/TrainingDeliveryReceiptProbe.cpp)，目标目录必须尚不存在。原始计时脚本使用固定键名 `RC68` 和 `RC69`，分别表示传入的基线和候选。上方 JSON 的各组 `labels` 给出真实对应关系。

```sh
python3 -B docs/validation/rc70-ply-reader-2026-12-28.py .
python3 -B -m unittest native.backend.tests.test_camera_scale_export native.backend.tests.test_recorded_ply_export native.backend.tests.test_quality_mip_export
python3 -B -m unittest native.backend.tests.test_model_scale_version
python3 -B -m native.tests.verify_full_mip_selection ./delivery-probe ./new-mip-check
python3 -B docs/validation/rc69-coordinate-read-2026-12-28.py --baseline "$RC68" --candidate . --pairs 4
python3 -B docs/validation/rc69-coordinate-read-2026-12-28.py --baseline "$RC69" --candidate . --pairs 4
```

没有执行完整构建、Windows、完整 GUI、GPU、真实训练、优化器恢复、真实数据精度测试、安装或发布。
