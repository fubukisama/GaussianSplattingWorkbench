# RC132 · 一次定位全部未通过初始化检查的训练图像

[只读命令](../../scripts/check_training_initialization.py) · [合成回归](../../scripts/test_check_training_initialization.py) · [实测 JSON](rc132-init-diagnostics-2026-12-29.json) · [基线 RC130](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/337cddf2795a4b793a6f5712634675c8078d00fc)

**当准备任务只显示一个视图 ID 时**，可用此命令核对同一份已导入、位姿锁定的数据集。它按清单顺序列出所有未通过的训练视图、相对图像名、错误码和原因。只向标准输出写 UTF-8 JSON，不开训练、不建版本、不改原件。原有任务和界面不会自动调用它。

## 使用

在固定版本仓库根目录，用可信且已具备所需依赖的 Python 执行。将示例变量换成所选数据集的绝对目录和该版本原有导入回执中的 `dataIdentity`。也可明确指定其 `camera_dataset.json`。请勿把不同版本的路径和身份混用。

```sh
python3 -I -B scripts/check_training_initialization.py --dataset "$DATASET" --expected-identity "$IDENTITY" --backend 3dgs --resolution 1 --language zh_CN
```

按任务选择 `3dgs` 或 `2dgs`。保持原分辨率时填 1，手动缩放时用原任务的整数参数。语言可选 `zh_CN`、`en_US`、`ja_JP`。脚本使用该版本的初始化配方，不接受替换点集、改近裁剪面或删视图的选项。输出含相对图像名和数据身份，分享前请核对隐私。

| 退出码与状态 | 含义 |
|---|---|
| 0 · `geometry_pass_only` | 每个训练视图都有通过几何检查的初始点中心。训练环境、可训练性和实际效果仍未验证 |
| 2 · `rejected` | 查看 `rejected_views`。请核对图像对应、内外参、点集和坐标系，保留原件及旧记录 |
| 2 · `needs_input` | 缺少初始化范围，无法计算可见性。没有把未知计为零 |
| 3 · `not_checked` | 数据身份、图像摘要、输入、依赖或检查失败。先核对错误码和所选版本 |

命令格式错误由参数解析器处理。原检查 worker 的 `success=true` 表示生成了检查报告，还须读取报告的 `status`。新命令不更改这一既有约定。

## 看懂结果

- `behind` 表示相机 Z 深度为正的点数为零，含落在相机平面上的点。`near` 表示有正深度点，但没有通过保守近裁剪检查的点。`outside` 表示通过近裁剪的中心全部落在画幅外。单个视图仍可能同时含三类点，详见每行的三个计数。
- 原规则要求训练坐标下的相机 Z 深度超过 0.2，并避开 float32 舍入边界。0.2 不能直接当作 0.2 米。`near_boundary_uncertain` 单列边界计数，可能和其他类别重叠，不应再相加。`any_training_view` 是训练视图覆盖的不同初始点数，不累加多视图重复命中，不计验证或测试视图。
- 这里只检查中心投影，不推断曲面可见性、遮挡或实际精度。该检查不用有效像素掩码，不能据此确认掩码是否另有绑定。可另见[掩码核对说明](rc95-camera-validity-mask-preflight-2026-12-28.zh-CN.md)。`rgb_basis` 说明读取路径。COLMAP 有 RGB 数值字段仍不能证明经过取色，全黑既可能是合法黑色，也可能是占位。工具不将任何一类认定为实测颜色。

## 实测边界

[现有准备入口](../../native/worker/canonical_training.py#L203-L215)先用[原始检查器](../../native/backend/initialization.py#L181-L227)检查全部训练视图，再在遇到首个失败时抛错。[现有界面源码](../../native/src/InitializationDialog.cpp#L481-L495)已有按视图 ID 展示的计数表。新增命令将结果与已核验图像路径关联，直接说明失败原因。原生树与 18 个训练来源文件逐一比对无变化，未修改批次、检查点、配方、分母或裁剪阈值。

Linux CPU 全合成。原临时卷未恢复，按固定 Git 摘要重取 23 份源码与说明。复用既有 Python、NumPy 和 Pillow。既有 PLY 测试另用官方 PyPI 的 23,562 字节纯 Python 轮包，核对 RC130 轮包与模块 SHA-256，未安装。

1. 用真实 `gsw_worker.py --task import` 导入 6 张合成图和 6 个稀疏点。5 个训练视图、1 个测试视图。准备函数仅报首个 `camera_no_visible_initialization`，未创建准备目录。原 `inspect` 成功写出 `invalid` 报告，`create-version` 退出 2，未发布版本或版本报告。
2. 新命令对同一身份一次列出 4 个失败视图，两个出框、一个近裁剪、一个全在相机平面后方，训练视图覆盖并集 4/6。两后端与三种语言均检查。另一份正常样例有两个训练视图各命中 4 点，并集仍是 4。原准备结果可重开，三个准备文件、输入和原报告保持原字节。
3. 既有直接 Python 测试 43/43（初始化 19、相机准备等 15、worker 选测 9），含实际管道取消。新增测试首轮 2/5，脚本将目录字符串直接传给需要 Path 的接口。修正后 5/5，覆盖原错误码、身份冲突、图像变化后恢复重试、浮点边界和缺失范围。复跑用 `python3 -B -m unittest -v scripts.test_check_training_initialization`。

未重新解算相机，未读取真实扫描或照片。未验证 Windows、Qt 桌面、GPU、训练、完整构建或安装。没有发布软件版本。
