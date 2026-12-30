# RC37 网格与点云定尺度后的切向量复核

2026-12-27 · [RC37 源码基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6ca68e016bcb9168ab1bb3419faaa094fe4be1e8) · 独立修复候选，未发布或安装。

**原版在旋转模型时会旋转位置和法向量，却把顶点、面上的切向量和副切向量留在原方向。** 倾斜三角面的切向量因此偏离表面。网格和普通点云均能复现，定尺度命令会正常返回成功。修复后如需更新已有导出，可用保留的原始模型和原约束重新创建版本。

## 入口与改动

- [工作流 → 当前模型定尺度](../../native/src/ScaleConstraintsDialog.cpp) 调用 [scale_constraints.py](../../native/worker/scale_constraints.py) 的 `--model`、`inspect` 和 `create-version`。产品改动仅在 [model_scale_version.py](../../native/backend/model_scale_version.py) 的 `_transformed_ply`。
- [记录坐标导出](../../native/src/ModelExport.cpp) 使用 [camera_scale_export.py](../../native/backend/camera_scale_export.py) 的 `--representation mesh` 或 `point_cloud`、`--coordinates`、`--unit` 及可选的 `--scene-transform`。这一入口原先已识别两组方向，本次用作对照，保留原实现。
- 已有模型按正相似变换 `p′ = s R p + t` 烘焙时，顶点或面的完整浮点三元组 `tangent_x/y/z` 和 `bitangent_x/y/z` 各自只应用 `R`。无需同时提供面法向量。保留字段宽度和原有列表类型。仅缩放、非浮点或不完整的同名属性、其他元素的自定义切向量字段沿用原值。无法用字段精度有限表示的新方向会阻止写出。

## 手算与两条路径的对照

取以米表示的四点 `(1,2,3), (3,2,3), (1,5,7), (3,5,7)`，面顺序为 `(0,1,2)` 和 `(2,1,3)`。沿两条边的单位方向分别为 `T=(1,0,0)`、`B=(0,0.6,0.8)`，法向量 `N=T×B=(0,−0.8,0.6)`。另用相同顶点生成普通点云。

四个非共面控制点确定 `(x,y,z) → (10−2y,20+2x,30+2z)`。输出点应为 `(6,22,36), (6,26,36), (0,22,44), (0,26,44)`。绕 z 轴正转 90° 后，`T′=(0,1,0)`、`B′=(−0.6,0,0.8)`、`N′=(0.8,0,0.6)`，法向量和切向量仍应正交。

| [对照程序](rc37-mesh-export-check-2026-12-27.py) | RC37 | 修复后 |
|---|---:|---:|
| 定尺度的方向与正交性 | 0/8 | 8/8 |
| 方向分量最大绝对差 | 1 | 7.78 × 10⁻¹⁶ 以内 |
| 法向量与切向量点积的最大绝对值 | 约 0.8 | 2.88 × 10⁻¹⁶ 以内 |
| 记录坐标导出与再导出 | 32/32 | 32/32 |

8 组为网格、点云 × 米、厘米等价输入 × ASCII、大端二进制。米和厘米组分别采用 1 和 100 的训练坐标倍率，模型定尺度的控制点使用相应源数值。每组记录坐标导出仅第一次传入场景编辑，依次转米、转厘米、保持厘米、转回米。四步的场景尺度倍率均为 2，未发现二次应用。检查的是工作进程收到的正确场景请求，未实测桌面对请求的构造。

两版 8 组源数据的 SHA-256 逐组相同，源 PLY、配套记录、两张纹理以及版本内原件副本均按字节复核。两版的 XYZ、法向量、面绕序、每角 UV、颜色、32 位标签、材质与纹理索引及纹理引用顺序均通过。模型和配套记录中的哈希一致。

初次制作大端夹具时，现有 `plyfile 1.0.3` 在混合列表与标量的面记录中写出了错误字节序的标量，材质值 320 读成了 16385。该次不计入产品结果。对照程序改用显式大端打包，并在调用产品前逐字段回读源文件。没有改动第三方依赖。

## 回归与复跑

- 原版 [模型版本](../../native/backend/tests/test_model_scale_version.py) 17/17、[记录坐标](../../native/backend/tests/test_recorded_ply_export.py) 20/20，共 37/37。先在原版运行新增的斜面与兼容性方法，1/2 通过，斜面方法的点云顶点、网格顶点、网格面三个子例失败。修复后另加异常与重试方法，最终 20/20 和 20/20，共 **40/40，无跳过**。
- 非有限切向量及旋转后超出 float32 范围两例均返回退出码 2 和 `model_scale_nonfinite_geometry`，未生成目标版本。两次失败后以合法数据在同一目标重试成功。另测四组属性，包括整数自定义属性、独立浮点副切向量，以及不带方向性 SH 的 2DGS、3DGS 各一组附加切向量，4/4 通过。带方向性 SH 的已有模型旋转仍沿用未烘焙清单。
- 三语目录覆盖 2,957 条界面消息和 3,095 个词条，本地化测试 17/17。Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3，使用已有依赖。

从候选仓库根目录运行以下命令，`RC37_DIR` 指向原版仓库根目录。原版对照程序会先输出各组核查结果，最后因方向错误返回 1。候选应返回 0。

```sh
python3 -B -m unittest -v native.backend.tests.test_model_scale_version native.backend.tests.test_recorded_ply_export
python3 -B docs/validation/rc37-mesh-export-check-2026-12-27.py "$RC37_DIR"
python3 -B docs/validation/rc37-mesh-export-check-2026-12-27.py .
python3 -B scripts/native_i18n.py
python3 -B scripts/test_native_i18n.py
```

范围限于 Linux CPU 合成 PLY 文件和上述 Python 入口。未改变非均匀缩放、镜像或其他格式的支持范围。未运行桌面、原生普通格式导出、OBJ/GLB、OpenGL、更新器、Windows、硬件 GPU 或真实训练。数据一致性检查不能判定纹理显示效果、渲染性能或实际测量精度。[RC37](rc37-2026-12-27.zh-CN.md) 的其他未通过项与环境限制仍保留。
