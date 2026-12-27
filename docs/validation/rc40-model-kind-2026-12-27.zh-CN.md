# RC40 模型类型检查与几何评价修复

2026-12-27 · [RC40 `abad06100e05a98b3b78b0d4d10a7797bf0f823a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/abad06100e05a98b3b78b0d4d10a7797bf0f823a) 的独立源码候选。Linux CPU 合成文件，未发布或安装。

**几何评价应选普通点云、三角网格或受支持的深度点云产品。** 原始 2DGS、3DGS 的中心位置不能直接当作重建表面。若旧评价曾使用大小写混合的高斯属性，建议检查原件并用合适的表面数据重做评价。旧报告不会自动改写。

## 问题和改动

用三点 PLY 生成两轴和三轴模型，保留同一组 XYZ、不透明度、对数尺度、四元数和颜色。仅把属性名 `opacity` 改为 `Opacity`，RC40 就能将原本拒绝的模型作为 `points` 生成 `measured` 报告。两种模型分别放在候选和参考侧均可复现。与相同 XYZ 的独立普通点样本对照时，报告甚至会给出 RMSE 0。这个数值只反映点位重合。

- [工作进程](../../native/worker/geometry_evaluation.py)的初次评价和按报告复算共用[输入检查](../../native/backend/geometry_evaluation.py)。保留原有针对小写属性组合的拒绝条件。仅对没有面的点集（含空 `face` 元素）增加大小写无关的检查，按原生加载器的顺序取第一个同名属性。
- 新检查要求 `opacity`、`scale_0`、`scale_1` 及 `rot_0` 至 `rot_3` 都为数值标量。`scale_2` 若存在也须为标量。颜色可为 RGB 或 SH，判断原始中心不要求高阶 SH。命中时返回已有的 `geometry_gaussian_centres_not_surface`，退出码 2，不生成结果目录。
- 单个相近字段、缺分量的混合大小写字段、列表属性、带三角面的扩展数据不会触发新增条件。原有全小写检查仍会拒绝部分不完整的高斯记录。显式声明 `kind=points` 不能把高斯中心变为表面。
- 未修改导入器、定尺度、训练、导出、距离公式、阈值、报告格式和来源验证。对全套高斯标量恰好同名的无面自定义数据，单凭 PLY 字段无法辨认其作者意图。

## 真实调用与结果

[复核程序](rc40-model-kind-2026-12-27.py)创建 12 份三顶点文件，含 ASCII、二进制小端和大端，分别用作候选和参考。另有两次显式类型冲突。每版实际执行 26 次 `native/worker/geometry_evaluation.py --config`，逐次核对原文件、对照文件和请求哈希。每次拒绝均检查退出码和未发布结果，每次受理均检查报告类型和对应的输入哈希。

| 工况 | RC40 符合预期 | 修复后符合预期 |
| --- | ---: | ---: |
| 常规小写 2DGS 和 3DGS，含 DC 或一阶 SH | 4/4 | 4/4 |
| 只改变不透明度字段的大小写 | 0/4 | 4/4 |
| 大写的两轴 RGB 模型、三轴一阶 SH 模型 | 0/4 | 4/4 |
| 小写模型缺一个旋转分量或一阶 SH 只剩 8 项 | 4/4 | 4/4 |
| 普通 XYZ/RGB/标签点及带相似测绘字段的点 | 4/4 | 4/4 |
| 带附加属性的两个索引三角网格 | 4/4 | 4/4 |
| 点声明成网格、网格声明成点 | 2/2 | 2/2 |
| **合计** | **18/26** | **26/26** |

另外核验以下路径，分母各自独立。

- [几何评价单测](../../native/backend/tests/test_geometry_evaluation.py)在原代码上加两项回归后，29 项中 28 项完全通过，剩余一项包含 4 个失败子例。修复后 29/29，无跳过。模型发现、几何来源、后端冲突及显式类型相关测试 14/14。本地化 17/17，三语校验覆盖 2,957 条界面消息、3,095 条目录记录。
- [既有几何报告复核](../../native/tests/verify_geometry_report.py) 9/9，两版合计 18 次调用。扣除不同目录的候选路径，报告一致。
- 对 RC40 生成的两份误判报告，分别用两轴候选和三轴参考的原件及报告 SHA-256 复算。两次均拒绝发布，报告、距离文件和原件哈希不变。换用相差 0.125 m 的普通点样本，新请求均能在先前未发布的位置成功写入，RMSE 均为 0.125 m。

## 不同入口的识别边界

**实际 Python 检查**

| 入口 | 本轮观察 |
| --- | --- |
| [训练输出发现](../../native/backend/compute.py) | `training_point_cloud` 对完整小写两轴、三轴文件均能找到候选。另测两组最新迭代 8 只有文件头、迭代 7 内容完整的样本。目录枚举返回 8，自动选择返回 7，指定 8 时拒绝。缺 `rot_3` 或 SH 仅剩 8 项仍可通过轻量检查。 |
| [后端选择](../../native/backend/compute.py) | 无标记时按小写尺度字段推断，高斯属性全大写的两轴样本回落为 3dgs。有效 `training_backend.json` 的声明优先，即便和尺度轴数矛盾。不要把发现结果当作完整验证。 |
| [严格几何来源](../../native/backend/gs_geometry.py) | 单独调用 `_validate_gaussian_ply`，两轴 DC 与三轴一阶 SH 在对应后端分别读出 0 阶、1 阶，交换后端均拒绝。缺旋转和不完整 SH 均拒绝。另用带合成相机记录的 3DGS 样本调用完整 `inspect_geometry_source`，一致时通过，仅把后端标记换成 2dgs 后报 `geometry_backend_mismatch`。 |
| [模型定尺度检查](../../native/backend/model_scale_version.py) | 小写样本的 `gaussianDimensions` 为 2、3，混合大小写样本返回 0。仅有声明的文件头也可得到维数摘要。此处只检查识别结果，未验证这些特殊拼写的定尺度写出。 |

**原生源码审阅**

[工程元数据](../../native/src/WorkspaceDocument.cpp)保留原始属性名，`looksLikeGaussianSplat` 查小写的 opacity、scale_0、rot_0。[网格生成对话框](../../native/src/MeshGenerationDialog.cpp)优先读后端标记，缺失时根据头部及 scale_2 推断。[原生 PLY 加载器](../../native/src/PlyPointCloudLoader.cpp)的 `findProperty` 忽略大小写，`hasGaussianAttributes` 检查完整标量组，缺第三轴时标记为 surfel。[几何评价对话框](../../native/src/GeometryEvaluationDialog.h)通过同一 Python 工作进程发起请求和复算。上述 C++ 路径仅阅读代码，未运行 Qt 或桌面界面。

## 复跑

使用已有 Python、NumPy、Pillow、SciPy 和 plyfile，从候选仓库根目录运行。将 `RC40_DIR` 指向原版源码。第一条命令预期返回 1 并列出八项差异，第二条预期返回 0。

```sh
python3 -B docs/validation/rc40-model-kind-2026-12-27.py "$RC40_DIR"
python3 -B docs/validation/rc40-model-kind-2026-12-27.py .
python3 -B -m unittest native.backend.tests.test_geometry_evaluation
python3 -B native/tests/verify_geometry_report.py "$RC40_DIR" .
python3 -B -m unittest native.backend.tests.test_gs_geometry \
  native.backend.tests.test_scene_workspace.SceneWorkspaceTests.test_model_lookup_keeps_original_gaussian_attributes_for_both_backends \
  native.backend.tests.test_scene_workspace.SceneWorkspaceTests.test_all_mesh_modes_keep_their_output_paths_inside_the_model \
  native.worker.test_mesh_generation.MeshJobTests.test_selected_ply_must_match_backend_before_any_mesh_environment \
  native.worker.test_mesh_generation.MeshJobTests.test_backend_mismatch_and_duplicate_run_never_overwrite \
  native.backend.tests.test_camera_scale_export.CameraScaleExportTests.test_plain_point_cloud_and_indexed_mesh_are_not_labelled_complete_gaussians \
  native.backend.tests.test_recorded_ply_export.RecordedPlyExportTests.test_explicit_point_attributes_are_not_interpreted_as_gaussian_parameters \
  native.backend.tests.test_recorded_ply_export.RecordedPlyExportTests.test_cli_explicit_representation_and_scene_request_use_the_shared_exporter \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_model_only_inspection_and_scale_version_need_no_fake_cameras_and_preserve_input
python3 -B scripts/native_i18n.py
python3 -B scripts/test_native_i18n.py
```

只测试合成 PLY 及相关元数据，未测试其他格式、Windows、GPU、真实模型、训练、渲染、安装或实景精度。
