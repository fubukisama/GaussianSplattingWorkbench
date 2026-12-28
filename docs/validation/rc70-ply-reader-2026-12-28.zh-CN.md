# RC70　PLY 坐标导出读取器兼容性

[父提交 RC69](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c6726262a0bd3cfd7bf17c2a83af3de89221877d) · [合成输入与 CLI 脚本](rc70-ply-reader-2026-12-28.py) · [逐项回执和摘要](rc70-ply-reader-2026-12-28.json) · [实现](../../native/backend/camera_scale_export.py) · [回归](../../native/backend/tests/test_recorded_ply_export.py)

**真实的两个固定包都支持原快路径。** 本次修复的是短文件没有 JSON 回执的问题，并限制未来版本或接口变化时的快路径选择。增加了兼容性检查的开销。独立源码候选，未发布、未安装。

## 依赖与边界

- [SuGaR](../../scripts/requirements-native-sugar.txt) 固定 plyfile 0.8.1、NumPy 1.26.4。[2DGS](../../scripts/requirements-native-2dgs.txt) 和 [GS2Mesh](../../scripts/requirements-native-gs2mesh.txt) 固定 1.0.3、1.26.4。[3DGS](../../scripts/requirements-native-3dgs.txt) 固定 1.0.3、1.24.4。[检查环境](../../scripts/requirements-native-checks.txt) 要求 plyfile ≥ 1.0、NumPy ≥ 1.24。
- 在 Linux CPU、Python 3.12.16、NumPy 2.3.5 下实测两版读取器。按 PyPI 的 [0.8.1](https://pypi.org/pypi/plyfile/0.8.1/json) 和 [1.0.3](https://pypi.org/pypi/plyfile/1.0.3/json) 元数据分别校验官方 wheel 的 SHA-256。0.8.1 从 wheel 直接加载，现有 1.0.3 模块与其官方 wheel 的 `plyfile.py` 逐字节一致。摘要见上方记录。没有更改全局依赖。
- 分块读取只接受这两个发行版本，要求实际模块位置与发行信息相符，且私有解析入口仅接收一个可按位置传入的 `stream` 参数。接口缺失或无法确认时使用公开的 `PlyData.read(..., mmap=False)`。它仍须由库自身正常提供。这些是兼容性条件，不提供软件包真实性认证。未实测其他版本。
- 真正解析时报错不会换解析器重试。保留原有来源校验和坐标合同。已登记文件若随后少一个字节，仍先返回 `camera_scale_export_model_hash_mismatch`。若合成文件在登记时就缺最后一个字节，RC69 两个版本均退出 1、仅输出异常堆栈。RC70 均退出 2 并返回 `camera_scale_export_invalid_ply`。两者都未写出模型。

## 实际入口

使用两个正式包运行 RC69，再以两个正式包及无发行信息的原始 1.0.3 单文件模块运行 RC70。每种环境调用 11 次独立导出进程。所有测试只读自建输入。缺少发行信息的实际环境选中公开路径，两个完整环境均确认选中快路径入口。

| 场景 | RC69，两个环境 | RC70，三个环境 |
| --- | --- | --- |
| 小端、大端、2DGS、3DGS、ASCII、变长顶点属性、带面属性的网格 | 14/14 成功 | 21/21 成功，输出摘要均匹配 |
| 已请求取消、目标附件已有文件、登记后内容变化 | 6/6 正确拒绝或取消 | 9/9 正确拒绝或取消 |
| 登记时已短一字节 | 0/2 有 JSON 失败回执 | 3/3 有 JSON 失败回执 |

每种合法输入的 PLY、相机 JSON、坐标记录及含进度的标准输出均与原版本一致。检查大原点双精度坐标、无符号 32 位标签、面数和面属性。取消返回 3，目标冲突和来源变化返回 2。所有失败均保留已有附件，无新半成品。五组共 55 次检查均保持合成输入不变。

两个官方包的三个相关测试模块分别通过 **76/76**，无跳过。新增四个方法覆盖模拟缺失与签名变化、未确认发行信息、分块少读一个字节、CLI 短文件失败后换回完整输入重试。签名变化使用保留公开方法的测试适配器，分块少读使用缩短一次读取的测试流。这些情形和真实包实测分开记录。

## 保留的性能与新增成本

沿用 [RC69 合成脚本](rc69-coordinate-read-2026-12-28.py)，plyfile 1.0.3，限制数值库单线程。每种输入先单独剖析，再按相反顺序交替六对完整子进程。包含取消文件轮询和进度，未发出取消请求。墙钟给出中位数 [最小–最大]，峰值 RSS 给出中位数。未清系统缓存。两组独立运行，主机负载有波动，应在各组内比较。

[RC68 与 RC70 原始对照](rc70-ply-reader-2026-12-28-poll.json) 使用[分块优化前的 RC68](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/80199efd8cf6b2dcf492b8c0ec7dbbc42d68d888)。RC70 在 18/18 对中均较快，降幅按墙钟中位数计算。两版每次剖析依然各调用 8 次来源及输出哈希函数。

| 输入 | 顶点数 | RC68 ms | RC70 ms | 降幅 | 峰值 RSS KiB，前 → 后 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 点云 | 65,536 | 923.6 [757.6–1095.9] | 222.3 [175.9–352.3] | 75.9% | 38320 → 39868 |
| 2DGS | 24,576 | 939.0 [743.7–1101.9] | 270.3 [165.5–330.2] | 71.2% | 38540 → 39736 |
| 3DGS | 16,384 | 1155.7 [1051.1–1267.4] | 206.9 [174.7–274.8] | 82.1% | 39928 → 41220 |

[RC69 与 RC70 直接对照](rc70-ply-reader-2026-12-28-guard.json) 隔离本次检查的代价。三组墙钟中位数均上升，单次结果有重叠。剖析中包含模块信息和签名检查的读取阶段约为 23–28 ms，RC69 约为 1–2 ms。不能把全部进程时间差都归因于该检查。

| 输入 | RC69 ms | RC70 ms | 中位数差 ms | RC70 较慢的配对 | 峰值 RSS KiB，前 → 后 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 点云 | 173.7 [140.8–252.1] | 195.0 [173.9–243.6] | 21.3 | 3/6 | 38296 → 39868 |
| 2DGS | 171.3 [149.6–251.3] | 190.1 [172.6–210.3] | 18.8 | 3/6 | 38952 → 39734 |
| 3DGS | 163.1 [149.8–243.1] | 200.8 [178.7–230.5] | 37.7 | 5/6 | 40336 → 41222 |

两组计时共 36 对的输入与输出摘要均相同。未测 0.8.1 或回退路径的性能、完整锁定 NumPy 环境、实际 SuGaR、Windows、GPU、Qt 界面、真实训练、实景或完整构建。

## 复跑

在拥有相应依赖的隔离环境中，从 RC70 仓库根目录运行。用 `RC68` 和 `RC69` 环境变量指定两个固定源码根目录。前两行可在各读取器环境中分别执行。最后两行使用 1.0.3，脚本内固定的 RC68、RC69 键依次代表传入的基线和候选，归档时仅将这两个键改为实际版本名。

```sh
python3 -B docs/validation/rc70-ply-reader-2026-12-28.py .
python3 -B -m unittest \
  native.backend.tests.test_camera_scale_export \
  native.backend.tests.test_recorded_ply_export \
  native.backend.tests.test_quality_mip_export
python3 -B docs/validation/rc69-coordinate-read-2026-12-28.py --baseline "$RC68" --candidate . --pairs 6
python3 -B docs/validation/rc69-coordinate-read-2026-12-28.py --baseline "$RC69" --candidate . --pairs 6
```
