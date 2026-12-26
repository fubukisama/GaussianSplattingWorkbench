# Gaussian Splatting Workbench · RC19 至 RC25 公开源码增量

**本次核对目标为 RC25。** [目标提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c1ecc7314d89408c9c73b1357ef0ccd0718c380b) 为 `c1ecc7314d89408c9c73b1357ef0ccd0718c380b`，Git 树为 `00d24022ed532850249fed2dc6dbe0d5add1b24f`。核对时点为 2026-12-26 04:41:05 UTC。此前进度参见[原 RC1–19 交接](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b2e88aa63aca4773ba7a74cbe310b8cfad0f0a6d/docs/rc19-handoff/README.zh-CN.md)。

从 RC19 沿第一父提交关系可连续追到 RC25。另核对了 3 个独立功能候选和 3 个工具，它们的指定提交都没有进入 RC25 的提交历史。RC26 未列为已核验候选。本次索引没有 Windows 双机、物理 GPU、安装或发布验收结论。

[结构化索引](index.json) 保留完整提交、Git 树、全部直接父提交、核对时的分支名和证据出处。表中短码链接到固定的完整提交。各项试验范围摘自所列公开资料，本轮仅核对仓库记录与提交关系，未重跑原软件测试。

## 累计候选

| 本轮内容 | 提交 | 第一父候选 | 证据与限制 |
|---|---|---|---|
| RC19 · 增量起点 | [`4703c9b1`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4703c9b1aabfce691993e098d3571dece0e783f3) | 起点 | 此前进度见独立交接记录，仅用该提交连接本次增量。 [记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b2e88aa63aca4773ba7a74cbe310b8cfad0f0a6d/docs/rc19-handoff/README.zh-CN.md) |
| RC20 · 恢复历史和保存前检查 PLY 工作副本 | [`4696aaf5`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4696aaf5041b6609c515f5c8d70389ea28b36563) | RC19 | Linux 离屏 Qt 合成工程。长度和数量检查不能识别全部数值变化。 [记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4696aaf5041b6609c515f5c8d70389ea28b36563/CHANGELOG.zh-CN.md) |
| RC21 · 将 PLY 源单位与拟合尺度分列 | [`52d04605`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/52d04605ccff2dcfe991bdca53f3fa0d0a9c159a) | RC20 | 合成尺度观测 CSV 中 cm 为每单位 0.01 m，控制点拟合可为 0.02 m。 [记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/52d04605ccff2dcfe991bdca53f3fa0d0a9c159a/CHANGELOG.zh-CN.md) |
| RC22 · E57 站级 PLY 重开和 LAS/LAZ 色彩 | [`c3af10bf`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c3af10bf4937fd6202948fb9790b6756ed7d27c5) | RC21 | 合成扫描及原生导出验证。站级字段和 RGB 范围受目标格式约束。 [日志](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c3af10bf4937fd6202948fb9790b6756ed7d27c5/CHANGELOG.zh-CN.md) · [1](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c3af10bf4937fd6202948fb9790b6756ed7d27c5/docs/E57_STATIONS.md) |
| RC23 · 单位冲突提示、隐藏层取景和滚轮导航 | [`7b8c9a8b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7b8c9a8b40a735bbb8dc06d574f8c0027bcf6971) | RC22 | Linux Qt 与 Mesa 软件渲染。未覆盖硬件驱动或真实桌面的全部差异。 [日志](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/7b8c9a8b40a735bbb8dc06d574f8c0027bcf6971/CHANGELOG.zh-CN.md) · [1](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/7b8c9a8b40a735bbb8dc06d574f8c0027bcf6971/docs/validation/scene-navigation-desktop-2026-12-26.md) |
| RC24 · 独立几何报告复算和图像配对复核 | [`82c7703e`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/82c7703e841ef04595f4ebb3e1c43f4948212c1b) | RC23 | 合成数据和 Linux CPU、离屏 Qt。图像指标不能代替独立几何参考。 [日志](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/82c7703e841ef04595f4ebb3e1c43f4948212c1b/CHANGELOG.zh-CN.md) · [1](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/82c7703e841ef04595f4ebb3e1c43f4948212c1b/docs/GEOMETRY_REPLAY_QA.zh-CN.md) |
| RC25 · 远距成组平移、属性刷新、小屏布局、工程相机边界和近垂直定位 | [`c1ecc731`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c1ecc7314d89408c9c73b1357ef0ccd0718c380b) | RC24 | 分项依据包括合成工程、虚拟桌面和 CPU 投影。仍需复核真实 Windows 窗口、坐标警告首次读取和硬件渲染。 [日志](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/CHANGELOG.zh-CN.md) · [1](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/docs/validation/coordinate-desktop-2026-12-26.md) · [2](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/docs/validation/group-translation-2026-12-26.md) · [3](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/docs/PROJECT_PORTABILITY_QA.zh-CN.md) |

## 独立功能候选

以下三项分别直接基于 RC23。每项与 RC25 比较时各自有 1 个独有提交。后续累计版本仍需重新验证。

| 本轮内容 | 提交 | 与 RC25 的最近共同祖先 | 证据与限制 |
|---|---|---|---|
| 重建检查辅助进程退出后再释放对象 | [`9b8dce22`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9b8dce22afab4779e3d50b4402c503bec37a94a7) | RC23 | Linux 离屏 Qt 合成输入，针对关闭或重新检查时的生命周期。 [记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9b8dce22afab4779e3d50b4402c503bec37a94a7/CHANGELOG.zh-CN.md) |
| 取消 E57 和 Cyclone PTX 导入后避免进度框重弹 | [`b52543d4`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b52543d42e5a16085f3cb4c800bd9e760185ffcf) | RC23 | Linux Qt 与 Mesa 合成扫描，修复界面重弹。未覆盖 LAS/LAZ，也未证明导入提速。 [记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b52543d42e5a16085f3cb4c800bd9e760185ffcf/docs/SCAN_IMPORT_RESPONSIVENESS.zh-CN.md) |
| 双击观察时跨层优先选择距离光标最近的覆盖像素 | [`d8c9f55f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d8c9f55fd2cd6a1a83255636e9edf230c779ec61) | RC23 | Linux 软件渲染合成场景。仍存在深度反投影误差，不能由命中像素推断测量精度。 [记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d8c9f55fd2cd6a1a83255636e9edf230c779ec61/docs/validation/surface-picking-2026-12-26.md) |

## 独立工具

| 本轮内容 | 提交 | 与 RC25 的最近共同祖先 | 证据与限制 |
|---|---|---|---|
| RC24 和 RC25 双机验收记录核对 | [`8b259ac7`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8b259ac71cb68afe62d38f3afaef631c09fdc87d) | RC24 | 仅有 Linux 合成元数据验证。检查器记录完整性与版本身份，两台 Windows 实测仍待完成。 [记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8b259ac71cb68afe62d38f3afaef631c09fdc87d/docs/WINDOWS_ACCEPTANCE.zh-CN.md) |
| PLY 原始坐标逐轴存储间距预检 | [`974605e4`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/974605e446552c79350a541736fd4aec5ff30a90) | RC24 | 二进制编码间距与几何精度分开。ASCII 舍入精度未知，不能恢复已丢失的坐标。 [记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/974605e446552c79350a541736fd4aec5ff30a90/docs/PLY_COORDINATE_PRECISION.zh-CN.md) |
| 离线准备带显式相机配对的 v1 图像清单 | [`fafdb65c`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fafdb65c1d20a451bc6f4a2f0332468f84e8047c) | RC24 | 核对文件摘要及相机声明。新算出的摘要无法证明同尺寸图像选对，也不能证明独立留出。 [记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fafdb65c1d20a451bc6f4a2f0332468f84e8047c/docs/TRAINING_QUALITY.md) |

Windows 工具支持复核 RC25。其 Git 历史从 RC24 分出，先有 [`1edfd57c`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1edfd57c489d90c29a61d02835629e77dbe723f9)，再有当前工具提交。另两项工具各有一个独有提交。检查器能识别某个目标版本，并不意味着该工具已进入对应软件树。

## 如何复核

1. 在 [GitHub 的提交视图](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c1ecc7314d89408c9c73b1357ef0ccd0718c380b) 查阅树与父提交。对照 `nodes`，每个 `branch` 只记录当时的分支名称，空值表示按历史提交收录。分支可能前移，复查以完整 SHA 为准。RC19 的父提交保留为边界，旧索引另列，不展开更早历史。
2. 逐个以 `subjects[].commit` 为基准、RC25 为目标，核对 [GitHub Compare](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/9b8dce22afab4779e3d50b4402c503bec37a94a7...c1ecc7314d89408c9c73b1357ef0ccd0718c380b) 中的共同祖先与两侧独有提交数。按此方向，`ahead` 统计 RC25 一侧，`behind` 统计该条目一侧。只有目标自身或可沿所有父边回溯到的提交才计为已纳入。该判断不推断代码等价、复制补丁或后续覆盖情况。
3. 28 个提交节点中有 21 个可从 RC25 回溯到，包括起点和目标。7 个未纳入节点是 6 个独立分支的核对提交和 Windows 工具的前一版。13 个主条目为 7 个版本、3 个独立功能和 3 个工具，其余节点用于补全提交路径。

使用已有 Python 3.10 或更新版本，在本目录离线执行以下命令。核对脚本仅读取同目录的 `index.json`，测试在内存副本中修改记录。两者均不执行 Git、不联网、不写工程、不触发构建、更新或安装。

```text
python -I -B -S check_index.py
python -I -B -S test_index.py -v
```

退出码 0 表示固定快照内部一致。校验器检查重复键、分支和提交、缺失父节点、环、第一父提交顺序、归属、共同祖先、比较计数及固定内容摘要。它不能独立证明远端真实性或发现后续分支移动。请从可信提交取用校验器。将来扩充时应另行固定新目标提交和树，重新比对全部条目，保留本时点记录，不把独立测试直接记入新累计版。
