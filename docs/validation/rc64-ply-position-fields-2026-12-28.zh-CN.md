# RC64 候选验证 · PLY 坐标轴大小写与重名

2026-12-28 · 父提交 [`76daaa11`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/76daaa11c4c533ffd4dc6b5d719c22c2621361cd) · Linux CPU 合成输入

**如果原始 PLY 同时有 `X` 和 `x` 等同轴字段，请先核对旧导出。** 旧版可能只变换其中一列，另一列仍是原值。请保留原件和旧版本，在生成 PLY 的软件中确认真正的坐标列，用各轴唯一的独立副本重新导出。程序不会猜测重名字段的含义或修写历史文件。

## 复现与改动

[桌面 PLY 读取器](../../native/src/PlyPointCloudLoader.cpp)的 `findProperty` 忽略大小写并取第一个匹配项。[记录坐标导出](../../native/backend/camera_scale_export.py)和[模型定尺度](../../native/backend/model_scale_version.py)原来只取小写列。合成样本中 `X` 在前，值为 −4500000.125，`x` 在后，值为 100。三倍定尺度后，旧命令返回成功，排在前面的 `X` 原值不变，`x` 变为 300。毫米导出也只更新了小写列。

两个入口现在按 XYZ 轴序查找唯一数值标量，保留字段原名和写入顺序。坐标仍以双精度写出。源文件摘要和定尺度请求身份仍绑定原始字节及原始表头。缺轴、坐标为列表或同轴重名均在写出前停止，使用原有错误码 `camera_scale_export_invalid_vertex_positions` 或 `model_scale_missing_xyz`。新识别的大小写组合在自动识别时也检查高斯标记，避免把带这些标记的输入自动降为普通点云。记录坐标导出的严格高斯格式要求不变。

## 实际命令对照

- [记录坐标命令](../../native/src/ModelExport.cpp)用 `python3 -B -m native.backend.camera_scale_export`，传入匹配摘要的相机记录，指定 `--representation mesh` 或 `point_cloud`、`--coordinates metric --unit mm --deleted-vertex-count 4` 和内容为 `[3]` 的 `--deleted-indices` 文件。再用 `--coordinates preserve --representation auto` 输出到新文件，复核模型摘要和单位。
- [模型定尺度命令](../../native/worker/scale_constraints.py)用 `--model` 和 `--operation inspect` 获取身份，再用 `--operation create-version` 将 2 个源单位对应到 6 m。对导出的模型再次执行 `inspect`。未改控制点求解、训练设置或检查点校验。

样本列顺序为 `Red Z X Green y Blue tag`，坐标分别使用 int32、float64、float32。四点为同一矩形的角点。X 从 −4500000.125 增加 1/1024，y 从 650000.25 增加 1/4，Z 固定为 −329。按记录换算到毫米为 `500 × (y+6,10−X,Z−3)`。前两点输出 y 分别为 2250005062.5 和 2250005062.01171875，差 0.48828125 mm。本组二进制可精确表示的数值逐项相等，不能据此推断实物精度。

| 合成输入 | 父提交 | RC64 候选 |
| --- | --- | --- |
| `X/y/Z` 的 ASCII、小端、大端点云及网格，另加 `X/Y/Z` 小端网格 | 两个入口各 0/7 成功 | 两个入口各 7/7 通过，分别再次导出或重新检查 7/7 |
| `X`、`x` 同时出现，`X` 在前 | 两个入口都成功写出不同坐标系的两列 | 两个入口均拒绝，未新增输出 |
| 缺轴、单轴为列表 | 两个入口各拒绝 2/2 | 两个入口各拒绝 2/2 |
| 全小写小端网格 | 正常 | 输入身份、裁剪 PLY、两份配套 JSON 及定尺度 PLY 的摘要与原版相同 |

另在两个列序上使用父提交实际签发的歧义模型身份请求创建新版本。两次都未生成新报告或版本目录，原始 PLY 和已有检查报告均未变更。改用经过检查的正常模型后，两次都能复用原目标目录名。所有成功样本均核对坐标、RGB、32 位标签及源文件，网格另查面索引及其列表类型、UV、材质索引，定尺度另查归档原件。

## 回归

```sh
python3 -B -m unittest -v native.backend.tests.test_recorded_ply_export native.backend.tests.test_model_scale_version
```

Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。新增 5 个方法在父提交上 0/5 通过，分支上 5/5 通过。最终[记录坐标](../../native/backend/tests/test_recorded_ply_export.py) 28/28、[模型定尺度](../../native/backend/tests/test_model_scale_version.py) 31/31 通过，包含新增项。CLI 对照另计。

本次只验证上述后端。桌面读取顺序来自源码，未实际运行 GUI 或打开旧项目。[独立几何评价](../../native/backend/geometry_evaluation.py)仍按小写 `x/y/z` 取列，本次未修改或验证该入口。未检验 Windows、GPU、完整构建、实际采集或训练。未发布或安装。
