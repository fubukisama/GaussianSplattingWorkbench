# RC47 普通点云与三角网格的 PLY 编码互操作

2026-12-27 · [RC47 `b045d3a66e4eb283fb352f7de8326366fb265f5c`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b045d3a66e4eb283fb352f7de8326366fb265f5c) · [独立写入与解包脚本](rc47-ply-encoding-2026-12-27.py) · [数值、文件身份及拒收记录](rc47-ply-encoding-2026-12-27.json)

**本组 12 个合法 PLY 在 ASCII、小端二进制、大端二进制下都能读取、测量和定尺度写出。** 每个配置的三种输入编码生成相同的距离归档和相同的定尺度 PLY 字节。输入的 SHA-256 和模型数据身份仍各有 12 个不同值。未发现需要修改产品的差异，仅新增复验材料。使用既有报告复算时请保留当时的原文件，重新编码的几何即使等价也不能替代原文件。

## 样本与结果

每行三种 PLY 1.0 编码。每个文件 4 个顶点。两种常用属性配置分别配对测试，未穷举字段类型的全部组合。

| 源模型 | XYZ / RGB | 面索引字段 | 成功数 | 每个方向样本数 | 首点导出 X（m） |
| --- | --- | --- | ---: | ---: | ---: |
| 普通点云 | float / uchar | 无面 | 3/3 | 4 | 1.024 |
| 三角网格 | float / uchar | `vertex_indices` | 3/3 | 8 | 1.024 |
| 普通点云 | double / ushort | 无面 | 3/3 | 4 | 1.024000030517578 |
| 三角网格 | double / ushort | `vertex_index` | 3/3 | 8 | 1.024000030517578 |

- **实际几何入口**。运行 [geometry_evaluation.py](../../native/worker/geometry_evaluation.py) 的 `--config`。候选为 2000 × 1000 mm 的水平矩形，全部顶点 Z = 32 mm。另写同范围、Z = 0 m 的无色参考，点对点、网格对网格分别比较。请求明确指定候选 mm、比例 0.001，参考 m、比例 1。固定种子 17，请求 8 个样本。点云使用全部四行，网格按面积采样到三角面。12 份报告双向均值都是 0.032 m。逐项核对 144 个双向距离、均值、中位数、RMSE 和默认分位数，距手算值的绝对误差不超过 1e−15 m。阈值 0.04 m 时每份覆盖率为 1。
- **精度边界**。输入 X 从 `1024 + 2⁻¹⁵` mm 起。ASCII 保留该十进制数值并按头部声明的类型读取，二进制用 Python `struct` 分别按两种字节序写入。float 在此处舍入到 1024 mm，double 保留增量。将已有 float 坐标输出为 double 无法恢复舍去的部分。这里的偏移仅用于区分存储精度。
- **实际定尺度接口**。用 [inspect_model_scale_input 和 create_scaled_model_version](../../native/backend/model_scale_version.py) 检查、创建独立版本。输入注释为 `units mm`，显式距离约束把 2000 个源单位对应到 2 m。逐一核对 12 个原件及版本内的原始归档、来源身份、侧车和导出哈希。输出按现有约定为小端二进制、double XYZ、`units m`。脚本直接解包，核对 48 条顶点的坐标、乱序存放的蓝红绿、alpha、置信度、32 位无符号站号，以及 12 个三角面的索引顺序与分区号。16 位颜色含高低字节不同的值，如绿色 `0x1234`，可暴露字节序错误。普通模型的高斯维度均为 0。这里验证原始颜色数值，未测显示色彩。
- **重新读取**。每行选取 1 个已经转为米的输出重新测量，4/4 的坐标、双向距离和覆盖掩码与对应原始归档逐数组相同。以原文件和原报告 SHA-256 调用 `--replay-report`，1/1 复算一致。相同归档只指样本数组与本环境中的 NPZ 文件，报告仍记录各自输入路径及身份。

## 正常边界与拒收

| 对照 | 实际结果 |
| --- | --- |
| ASCII 原报告改选几何等价的大端文件 | `geometry_replay_input_mismatch` |
| 将 ASCII 模型身份用于大端文件的检查 | `model_scale_input_identity_mismatch` |
| 含两个三角面的文件显式声明为点云 | `geometry_declared_input_kind_mismatch` |
| 合法四边形 PLY 交给要求三角面的几何评价 | `geometry_triangle_mesh_required` |

3 次 CLI 拒收均未生成目标目录，输入和旧报告内容保持。四边形限制仅针对本几何评价入口。先前[网格方向](rc37-mesh-export-invariance-2026-12-27.zh-CN.md)、[大坐标写回](rc38-coordinate-storage-2026-12-27.zh-CN.md)、[模型分类](rc40-model-kind-2026-12-27.zh-CN.md)和[高斯字段](rc41-scale-export-2026-12-27.zh-CN.md)的结论不扩展到其他格式。

## 复跑

在仓库根目录用已有依赖运行。Linux CPU，Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。第二条命令的相关旧回归 3/3 通过。

```sh
python3 -B docs/validation/rc47-ply-encoding-2026-12-27.py
python3 -B -m unittest \
  native.backend.tests.test_geometry_evaluation.GeometryEvaluationTests.test_report_replay_retains_mesh_search_and_sampling \
  native.backend.tests.test_geometry_evaluation.GeometryEvaluationTests.test_similar_survey_fields_and_list_properties_do_not_make_a_splat \
  native.backend.tests.test_geometry_evaluation.GeometryEvaluationTests.test_report_quantiles_use_one_batch_without_reordering_archived_distances
```

仅验证合成 PLY、Python 数据层与几何 CLI。未运行定尺度命令行包装器、桌面导入窗口、Windows、GPU、真实模型、训练、安装或发布。未测真实建筑的物理精度，沿用 [RC47 已记录的限制](rc47-2026-12-27.zh-CN.md)。
