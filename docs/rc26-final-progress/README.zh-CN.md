# RC26 最终交接索引

核对时点为 2026-12-26 05:44:35 UTC。本页区分桌面源码、后续验证和可选科研命令行工具。**桌面仍为 RC26。** 本次保留[前一版 RC26 索引](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d4405f7375ce7b6712a2a264a9b7a160fad17a6b/docs/rc26-progress/README.zh-CN.md)及更早的 RC25 记录。这里的版本不表示发布、安装或更新许可。

## 按用途选取

- 需要原生工作台时，使用 [RC26 代码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f)。它已包含 RC25、重建辅助进程、扫描取消及跨层拾取。
- 复核照片驱动与导航风险时，查看[独立验证组合](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3fa129ba0a62aab689f314427483fb5c324972f8/docs/validation/RC26-validation.zh-CN.md)。仅纳入该组合的校验和测试改动没有并回 RC26。
- 使用可选脚本时，查看[便携源码包快速开始](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e95c23d626261a2ffa809391585bdf524169699b/docs/RESEARCH_TOOLS_QUICKSTART.zh-CN.md)。上版四格式、资源记录和快照核对均纳入此组合。它的原生目录和 RC26 保持一致。
- Windows 静态审阅与双机验收计划各自独立。两者均没有提供两台 Windows 的实际验收结果。

## 提交与纳入关系

下表的“纳入”指该提交本身或其后代是列标题对应的版本。以固定提交为准，分支以后可能移动。[结构化索引](index.json) 给出完整提交、树、父提交、分支和三组 GitHub 对比。每次对比左侧为该行条目，右侧为目标，`ahead` 计目标独有提交，`behind` 计条目独有提交。

| 内容与依据 | 提交 | 桌面 | 验证组合 | CLI 组合 | Git 树 |
| --- | --- | --- | --- | --- | --- |
| [RC26 桌面](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f/CHANGELOG.zh-CN.md) | [`a31f9bbc`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 本版 | 纳入 | 纳入 | `f174a35d047768472ec3904de62644315e132967` |
| [后续验证组合](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3fa129ba0a62aab689f314427483fb5c324972f8/docs/validation/RC26-validation.zh-CN.md) | [`3fa129ba`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3fa129ba0a62aab689f314427483fb5c324972f8) | 未纳入 | 本版 | 未纳入 | `7b62127d6dc34fc89d04e0f2bbca0ae59a691d69` |
| [照片测试驱动和样本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/98760b703c7c58805d5b7328331f48f34a392405/docs/validation/reconstruction-review-2026-12-26.md) | [`98760b70`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/98760b703c7c58805d5b7328331f48f34a392405) | 未纳入 | 纳入 | 未纳入 | `6acfcc17dab327a910ee04091bc02528608cf8c3` |
| [导航中心与深度间距诊断](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c427a2720616d62d1c722392a19a8ea21f42e01b/docs/validation/coordinate-writeback-2026-12-26.md) | [`c427a272`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c427a2720616d62d1c722392a19a8ea21f42e01b) | 未纳入 | 纳入 | 未纳入 | `c8ef61beb81d55db11393d35967dde9ff8e60b46` |
| [科研 CLI 便携组合](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e95c23d626261a2ffa809391585bdf524169699b/docs/RESEARCH_TOOLS_QUICKSTART.zh-CN.md) | [`e95c23d6`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e95c23d626261a2ffa809391585bdf524169699b) | 未纳入 | 未纳入 | 本版 | `de28a8701bf5af7e203b5e3d881f77d62d6cf009` |
| [上版四格式便携组合](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/aa084081f00e40530722a8144827e1c22cb612a4/docs/RC26_RESEARCH_TOOLS.zh-CN.md) | [`aa084081`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aa084081f00e40530722a8144827e1c22cb612a4) | 未纳入 | 未纳入 | 纳入 | `0deae30b42c0146397d71cfbf75aa80bdf349f5f` |
| [资源记录核对](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c7c3e7b95efac27f1d6dd02542e921fb12ec9e78/docs/RESOURCE_RECORD_PREFLIGHT.zh-CN.md) | [`c7c3e7b9`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c7c3e7b95efac27f1d6dd02542e921fb12ec9e78) | 未纳入 | 未纳入 | 纳入 | `267506c77fee69fdb321e1478afefd5ed13de273` |
| [快照与所选 PLY 核对](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3e01242b158866b8bb86100ba6673e75d2e4af4a/docs/SNAPSHOT_IDENTITY_AUDIT.zh-CN.md) | [`3e01242b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3e01242b158866b8bb86100ba6673e75d2e4af4a) | 未纳入 | 未纳入 | 纳入 | `c26f421c254d29f1f3ffe116aef79660e6a02a7b` |
| [Windows 与 Qt 静态审阅](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a157012f541a52be383e1ece8f83819955c9d8c9/docs/validation/rc26-windows-review-2026-12-26.zh-CN.md) | [`a157012f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a157012f541a52be383e1ece8f83819955c9d8c9) | 未纳入 | 未纳入 | 未纳入 | `d6d823d6c022cf723c95717d25936f1fa8bbfe81` |
| [Windows 双机离线计划](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cdf3aefe0e500e174692b5c2eccfb52739633c70/docs/WINDOWS_ACCEPTANCE.zh-CN.md) | [`cdf3aefe`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/cdf3aefe0e500e174692b5c2eccfb52739633c70) | 未纳入 | 未纳入 | 未纳入 | `7a1f786106042f893e608432e40f2ca179aa418f` |

## 已知结果和限制

- **照片检查**　RC25 和 RC26 原始记录均为 8/12。独立验证调整了两项窗口输入驱动与两项远点合成对照，原阈值保留。后续中英文各 12/12 阶段、317 项检查通过。只有合成测试驱动改变，日常照片审查逻辑未改。
- **导航中心**　约 100 m 的合成平面在 m 与 cm 下仍有 **48.817698 mm** 轴向差。相邻深度的条件间距约 59.55 至 59.62 mm。这项诊断未修复差异，不能据此判断测量精度或给出误差上限。
- **扫描与视口**　原 Linux 合成联合记录包含 42 个辅助对话场景、10 次确认点击的扫描取消和 12 次视口对照。另 5 次 PTX 尝试未确认实际点击，不计通过。保留 RC25 小屏中文首次警告读取与重复记录。此次未重跑 GUI。
- **可选 CLI**　Linux CPU 独立重放补丁和解压源码包后，各通过 140 项分项及 9 项组合测试。新工具只核对已保存的记录。无基准的快照与未执行的训练均保留未知，不能据此排名、认证备份来源或判定可完整恢复。两份图像结果、三份几何报告及对应距离数组在同一轮配对中均与原版 RC26 逐字节一致。LAZ 和 E57 未作完整点流验证。
- **Windows**　仍需实际检查文件对话框、真实 Ctrl+E 输入、路径、渲染器和进程退出。Linux 的进程内存读数不能代替 Windows 观测。物理 GPU、现场资产、安装与发布均未验。

## 离线核对

便携源码 ZIP 为 331,761 字节，SHA-256 为 `ea55771c4bbf4acb7370d79b2c357a40600a13c60fa6af8589541072c4735935`。这只对应由上述 CLI 提交生成的固定文件包，GitHub 自动生成的全仓库归档具有不同内容。包中没有桌面程序或第三方运行时。

在仓库根目录或索引证据包解压根目录，保留相邻的三版索引目录，使用已有 Python 3.10 或更新版本运行以下命令。

```sh
python3 -IBS docs/rc26-final-progress/check_index.py
python3 -IBS docs/rc26-final-progress/test_index.py -v
```

校验器从 RC19 锚点重新计算 50 个提交节点的关系，核对 10 个条目与 3 个目标间的 30 组比较。结果 `consistent` 仅表示固定数据和本地校验一致。它不联网、不扫描项目、不执行更新。独立复核请打开各条目的固定链接，核对提交中的树与父提交。切勿把测试资料或静态审阅当作 Windows 验收。
