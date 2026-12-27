# RC36 高斯 PLY 的尺度、旋转与外观属性复核

2026-12-27 · 基于 [RC36 `314226cb`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/314226cbf37c06ee0afa67d9a066700928e71ca5) 的独立源码候选。Linux CPU 合成验证，未发布或安装。

**模型定尺度后，2DGS 和 3DGS 的整数单位四元数都曾被写成全零。** 在 RC36 上，导出命令返回成功，文件也可由 PLY 读取器打开，但旋转已失效。新版本只在烘焙旋转时将该路径中的整数四元数分量提升为 PLY `double`。不旋转时保留整数类型与原值。另修正两条 Python 路径的中间舍入。

## 实际入口和范围

- [记录坐标导出](../../native/src/ModelExport.cpp) 调用 [`python -m native.backend.camera_scale_export`](../../native/backend/camera_scale_export.py)。实测源坐标导出、回到训练坐标、保持现坐标和错误返回。该入口原有的浮点旋转字段要求保持不变。
- [已有模型定尺度](../../native/src/ScaleConstraintsDialog.cpp) 调用 [`native/worker/scale_constraints.py`](../../native/worker/scale_constraints.py) 的 `--model`、`inspect` 和 `create-version`，由 [模型版本后端](../../native/backend/model_scale_version.py) 另存结果和源副本。该入口接受整数旋转分量。带方向 SH 的旋转仍按原规则保留未烘焙清单。
- 仅修改以上两个 Python 后端及相应测试。没有改变普通 PLY 的原生烘焙、SPZ、GLB、相机位姿、训练、输出单位、筛选或坐标记录格式。原有文件不会自动重写。若旧输出已是零四元数，需用保留的原始模型重新导出，单靠全零分量无法恢复方向。

## 手算对照

### 旋转与四元数顺序

将 4 个非共面控制点按 `(x,y,z) → (10−2y,20+2x,30+2z)` 映射。这是正尺度 2 加绕 z 轴正转 90° 和平移。整数 `rot_0…3 = (1,0,0,0)` 表示 wxyz 单位四元数，目标为 `(1/√2,0,0,1/√2)`。原版将约 0.707 的分量逐项截断为 0，2D 和 3D 均得到零长度。修复后，两份有符号短整型样本的输出长度均为 1，最大分量绝对差 5.49 × 10⁻¹⁶ 以内。仅缩放时仍保留原有短整型字段。无符号 8 位样本也通过了旋转后重读。

对浮点输入，使用 `p = (1,2,3,4)` 及其 2⁻⁹⁰、2⁹⁰ 倍。旋转按 Hamilton 左乘，目标为 `(−3,−1,5,5)/√60`。先除以最大分量再归一化，现将运算保持在双精度，写回时沿用原有浮点字段宽度。两条入口、两种轴数、三种幅值共 12 行，四元数与手算结果一次舍入到 float32 后完全相等的行数从 0/12 变为 12/12。另测 float64 旋转字段，修复前后最大绝对差均为 3.34 × 10⁻¹⁶ 以内。这些比较针对分量和存储舍入，不代表肉眼可见的画质变化。

### 对数尺度与平面高斯

正尺度 s 对物理长度执行乘法，对 `scale_i` 执行 `log_length + ln(s)`。2DGS 保留 `scale_0, scale_1` 两轴，不生成厚度。3DGS 保留三个轴。测试先把 `−ln(s)` 写成 float32 再重读，输入已含一次舍入。原有就地加法在本次 NumPy 环境中提前把增量也舍入到了 float32，结果刚好抵消。新计算以双精度相加，最后按字段精度存储。

| 入口 | s | RC36 的 scale_0 | 高精度计算后应存的 float32 与修复结果 |
|---|---:|---:|---:|
| 训练坐标恢复到源坐标 | 5 | 0 | −3.007078319683387 × 10⁻⁸ |
| 已有模型创建定尺度版本 | 2 | 0 | −1.9046542121259336 × 10⁻⁹ |

表中的 0 表示对数长度为 0，物理长度为 1。两类输入的轴数和字段顺序保持不变。两个源坐标样本回到训练坐标后，`scale_0` 与原始存储值一致。连续多次改写其他数据仍会受到 PLY 字段精度限制。

### 外观与来源

- 原始 `opacity` 为 logit。取 −80、0、80，保持原始数值，未计算 sigmoid 写回。三个 `f_dc_*`、单独的 8 位 RGB 和自定义无符号标签 4000000123 均保持原值。显式普通点云继续按普通属性处理同名字段。
- 一阶实球谐基按通道排列，每个通道的三个方向项正比于 `(−y,z,−x)`。仅设置 `f_rest_0=1, f_rest_4=2, f_rest_8=3`，上述正转后预期为 `(0,0,−1, 0,2,0, 3,0,0)`。两版最大绝对差均小于 10⁻¹⁵。逆向重导按原系数复核。已有 1 至 4 阶方向函数对照继续通过。
- 样本包含 ASCII 与大端二进制 PLY。原件、输入坐标记录及模型版本归档的原始文件按字节复核，输出哈希与配套记录一致。非坐标注释、元素注释和对象信息保留。沿用现有小端二进制输出规则，不保证转换后整个文件的字节相同。

## 回归和恢复

Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。使用已有依赖。首次精简测试目录遗漏深度测试所需的源码指纹文件，该方法的两个后端子例报文件缺失。补齐 RC36 原始文件后，在未修改的产品上复跑原有套件 73/73。新增三个方法先在 RC36 上运行，0/3 通过，共 6 个失败子例。修复后以下四组共 **76/76 通过，无跳过**。

| 测试 | 通过 |
|---|---:|
| [高斯坐标导出](../../native/backend/tests/test_camera_scale_export.py) | 24/24 |
| [已有模型定尺度](../../native/backend/tests/test_model_scale_version.py) | 17/17 |
| [记录坐标及属性保留](../../native/backend/tests/test_recorded_ply_export.py) | 20/20 |
| [质量模式 Mip 导出](../../native/backend/tests/test_quality_mip_export.py) | 15/15 |

补充验证 2DGS 与 3DGS 各三条失败恢复路径。输入零四元数时，模型旋转以及记录坐标的保持、恢复均返回 `camera_scale_export_invalid_quaternion` 和退出码 2。六次均未发布目标，用有效合成输入向同一目标重试均成功。另有三语目录检查及本地化测试 17/17 通过。

从候选仓库根目录运行下面的纯 CPU 套件。若需重现 RC36 的失败，在隔离的 RC36 源码中仅使用本分支两份对应测试文件，保留原版后端。

```sh
python3 -B -m unittest -v native.backend.tests.test_camera_scale_export native.backend.tests.test_model_scale_version native.backend.tests.test_recorded_ply_export native.backend.tests.test_quality_mip_export
```

本次实际运行 Python 工作进程和导出 CLI，没有运行桌面、OpenGL、Windows、硬件 GPU 或真实训练。深度测试使用既有的合成 CPU 输入。没有实景精度或硬件渲染结论。
