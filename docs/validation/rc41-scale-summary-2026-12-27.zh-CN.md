# RC41 定尺度摘要的高斯轴数

2026-12-27 · 基于 [RC41 `0558a85de6cfca732ce45d28b4215fbda249404a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0558a85de6cfca732ce45d28b4215fbda249404a) 的独立源码候选。仅用 Linux CPU 合成 PLY 验证，未发布或安装。

**`summary.gaussianDimensions` 只说明输入文件头中的轴数。** 定尺度写出仍按原来的精确字段名处理。在本次两份大小写混合样本中，生成三倍定尺度版本后 XYZ 变成三倍，对数尺度仍为原值。请保留原模型，不要仅凭摘要中的 2 或 3 判断高斯变换、训练或渲染已受支持。

## 改动范围

[定尺度工作进程](../../native/worker/scale_constraints.py)的 `inspect`、`solve` 和 `create-version` 都返回[模型摘要](../../native/backend/model_scale_version.py)。RC41 把只有 `opacity` 改成 `Opacity` 的完整两轴和三轴输入均报告为 0。此次仅修改返回给调用者的 `summary.gaussianDimensions`。

- 对没有面的 PLY，若相关名字含大写字母，按小写核对 `opacity`、`scale_0`、`scale_1`、`rot_0` 至 `rot_3`。只有这七个数值标量时返回 2，另有标量 `scale_2` 时返回 3。颜色、SH、法线、标签和无关测绘字段不参与轴数判断。
- 大小写折叠后重名、缺少必要分量、出现其他编号的尺度或旋转字段、相关属性为列表时，该分支返回 0。全小写和带面的输入沿用原有规则。小写轴编号不连续且已被原解析器拒绝的文件仍会被拒绝。
- 原始 `model.header` 参与身份计算，`model.gaussian_dimensions` 参与写出。两者均未修改，可能与新摘要不同。`hasDirectionalSH` 仍按原有大小写规则报告。旧版全小写样本即使缺 `rot_3` 仍可能显示 2，轴数不能证明姿态、SH 或文件载荷完整。
- [桌面端调用](../../native/src/ScaleConstraintsDialog.cpp)只读代码确认。未找到直接显示这一字段的控件。本次结果指工作进程返回的 JSON，未验证桌面显示。

## 实测

| 合成输入 | RC41 | 本候选 |
| --- | ---: | ---: |
| 小写两轴、三轴 | 2、3 | 2、3 |
| 仅将 opacity 改成 Opacity，两轴、三轴 | 0、0 | 2、3 |
| 两轴 RGB 模型、三轴含一阶 SH 模型，高斯字段大写 | 0、0 | 2、3 |
| 仅第三轴写为 SCALE_2 | 2 | 3 |
| 普通点、带相似字段的点、两组带面模型 | 全为 0 | 全为 0 |
| 混合拼写缺旋转、大小写重名、额外尺度轴、缺不透明度 | 全为 0 | 全为 0 |
| 小写缺 rot_3、轴编号跳过 1 | 2、拒绝 | 2、拒绝 |

1. 实际调用两版 `--operation inspect --model` 比较上表 17 组。16 组成功，使用 RC41 返回的身份再次检查，输入字节、身份和检查报告逐字节一致。1 组均返回 `model_scale_invalid_gaussian_scales`，未产生报告。另用只改属性名大小写的两组文件交叉提交原身份，均报 `model_scale_input_identity_mismatch`，以正确文件重新检查成功。
2. 各选两份小写和两份混合拼写的两轴、三轴输入，用同一条 2 个源单位对应 6 m 的合成距离约束执行 `solve` 和 `create-version`，校验解的 SHA-256。四组解、归档原件和生成的 PLY 在两版间均逐字节相同。标准小写高斯对数尺度加上 ln(3)，混合拼写的两例仍未改变对数尺度。此限制在 RC41 已存在。
3. 原定尺度套件 20/20。新增两项回归在原代码上 1/2 通过，另一项的两个维数子例均失败。修复后 22/22，无跳过。[模型类型对照](rc40-model-kind-2026-12-27.py)的 26/26 次几何评价判断保持不变。12 份输入的观测记录只有四个轴数摘要变化。本地化测试 17/17，三语静态检查覆盖 2,957 条界面消息及 3,095 项目录记录。
4. [原训练来源校验](../../native/backend/training_batch_plan.py)的 18 份文件指纹均未改变，`text-lf-v1` 集合摘要仍为 `a1c69419e5079caef49676a7848ef6c19f4f5cbeac04fa41cc385c3aa06513da`。未修改相机导入、几何评价、训练入口或变换逻辑。

## 复跑

从仓库根目录、在已有 Python 依赖环境下运行。第二条命令的 `dimensions` 为摘要值，末行计数仅对应几何评价工作进程。

```sh
python3 -B -m unittest -v native.backend.tests.test_model_scale_version
python3 -B docs/validation/rc40-model-kind-2026-12-27.py .
python3 -B scripts/native_i18n.py
python3 -B scripts/test_native_i18n.py
```

未测真实模型、Windows、GPU、训练、渲染或安装。上述结果不表示物理测量精度。
