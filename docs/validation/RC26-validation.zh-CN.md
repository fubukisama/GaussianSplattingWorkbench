# RC26 验证资料索引

2026 年 12 月 26 日。本分支汇集两项独立验证，未创建新版桌面候选或安装包。

| 需要做什么 | 应选版本或资料 |
| --- | --- |
| 使用已验的 RC26 工作台源码 | [RC26 原提交](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f)，保留原生产源码和默认设置 |
| 复核重建照片检查 | [照片验证说明](reconstruction-review-2026-12-26.md)及内置冒烟测试驱动，来自 `98760b703c7c58805d5b7328331f48f34a392405` |
| 复算导航中心及深度间距 | [写回诊断](coordinate-writeback-2026-12-26.md)和两个 Python 脚本，来自 `c427a2720616d62d1c722392a19a8ea21f42e01b`，已包含其父提交 `a11884a3` |

**照片检查。** 原 RC26 的完整记录为 **8/12**。两项下拉菜单测试未触发预期操作，另外两项远处合成点采样宽度不足。后续专项修正窗口输入驱动及合成对照样本，保留原验收阈值。中文和英文两次历史运行各 **12/12 阶段、317 项检查通过**。唯一有差异的原生文件是内置测试驱动 `native/src/ReconstructionReviewSmokeTest.cpp`，不改变日常照片审查或渲染逻辑。

**导航风险。** 约 100 m 的合成对照中，米制与厘米制旋转中心轴向差仍为 **48.817698 mm，尚未修复**。固定各自投影后，相邻深度对应的轴向间距约 59.55 至 59.62 mm。间距不能用作实物测量精度或误差上限。导航时可局部取景、多角度核对表面，研究量测应另存坐标、尺度和独立控制点记录。本分支未改动近远裁剪、拾取或模型数据。

在仓库根目录使用 Python 3.8 或更新版本运行离线检查。

```sh
python3 -IB scripts/audit_pick_writeback.py
python3 -IB scripts/audit_pick_writeback.py --spacing
python3 -IB scripts/test_pick_depth_spacing.py -v
```

本次仅核对源码、既有 Linux/Qt/Mesa 软件 OpenGL 合成记录和离线计算，未编译或运行原生桌面程序。Windows 验收仍处于计划阶段。实体 GPU、现场资产和测量精度均待验证。
