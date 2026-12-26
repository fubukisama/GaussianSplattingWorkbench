# Gaussian Splatting Workbench · RC26 公开进度增量

**RC26 已纳入三个此前独立的功能候选。** [提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) `a31f9bbcc05b48abb639d8768d6861ca0ab2be2f` 对应 Git 树 `f174a35d047768472ec3904de62644315e132967`。按顺序，四个直接父提交为 RC25、重建检查辅助进程、扫描取消和跨层拾取。五个轻量工具仍在独立分支。

本次核对时点为 2026-12-26 04:56:08 UTC。[前一版 RC25 快照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/461471bdeda720a5c14c42e13c8d5cfa9d8a859e/docs/rc25-progress/README.zh-CN.md) 保持原样。其功能候选未纳入的结论仅适用于当时的 RC25。[本次索引](index.json) 记录精确提交、树、分支、父提交、比较计数和证据路径。短码均链接到固定完整提交，分支名可能随后移动。

## 累计候选和纳入的功能

| 内容与依据 | 提交 | 相对 RC26 | 共同祖先与对比 | RC26 独有 / 条目独有 |
|---|---|---|---|---:|
| [RC26 累计候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f/CHANGELOG.zh-CN.md) | [`a31f9bbc`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 目标 | [`a31f9bbc`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 0 / 0 |
| [原累计基线](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/CHANGELOG.zh-CN.md) | [`c1ecc731`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c1ecc7314d89408c9c73b1357ef0ccd0718c380b) | 已纳入 | [`c1ecc731`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/c1ecc7314d89408c9c73b1357ef0ccd0718c380b...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 4 / 0 |
| [重建检查辅助进程的取消和释放](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9b8dce22afab4779e3d50b4402c503bec37a94a7/CHANGELOG.zh-CN.md) | [`9b8dce22`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9b8dce22afab4779e3d50b4402c503bec37a94a7) | 已纳入 | [`9b8dce22`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/9b8dce22afab4779e3d50b4402c503bec37a94a7...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 14 / 0 |
| [E57 与 PTX 取消后避免进度框重弹](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b52543d42e5a16085f3cb4c800bd9e760185ffcf/docs/SCAN_IMPORT_RESPONSIVENESS.zh-CN.md) | [`b52543d4`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b52543d42e5a16085f3cb4c800bd9e760185ffcf) | 已纳入 | [`b52543d4`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/b52543d42e5a16085f3cb4c800bd9e760185ffcf...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 14 / 0 |
| [锁定编辑时双击设置跨层旋转中心](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/d8c9f55fd2cd6a1a83255636e9edf230c779ec61/docs/validation/surface-picking-2026-12-26.md) | [`d8c9f55f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d8c9f55fd2cd6a1a83255636e9edf230c779ec61) | 已纳入 | [`d8c9f55f`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/d8c9f55fd2cd6a1a83255636e9edf230c779ec61...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 14 / 0 |

## 五个独立工具

| 内容与依据 | 提交 | 相对 RC26 | 共同祖先与对比 | RC26 独有 / 条目独有 |
|---|---|---|---|---:|
| [PLY 逐轴存储间距，仅描述编码](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/974605e446552c79350a541736fd4aec5ff30a90/docs/PLY_COORDINATE_PRECISION.zh-CN.md) | [`974605e4`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/974605e446552c79350a541736fd4aec5ff30a90) | 独立 | [`82c7703e`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/974605e446552c79350a541736fd4aec5ff30a90...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 10 / 1 |
| [显式相机配对清单，不证明真实留出](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fafdb65c1d20a451bc6f4a2f0332468f84e8047c/docs/TRAINING_QUALITY.md) | [`fafdb65c`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fafdb65c1d20a451bc6f4a2f0332468f84e8047c) | 独立 | [`82c7703e`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/fafdb65c1d20a451bc6f4a2f0332468f84e8047c...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 10 / 1 |
| [定尺度 JSON 与观测 CSV 对照，不复算原几何](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1cc53c910fb09cfbc2ea81243f1de6ccae57c211/docs/MEASUREMENT_RECORD_PREFLIGHT.zh-CN.md) | [`1cc53c91`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1cc53c910fb09cfbc2ea81243f1de6ccae57c211) | 独立 | [`c1ecc731`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/1cc53c910fb09cfbc2ea81243f1de6ccae57c211...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 4 / 1 |
| [构件标识字符串核对，不证明 IFC 对应](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5888c54bcf65014c88e04e4ece99354c5780be39/docs/bim-identity/README.zh-CN.md) | [`5888c54b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/5888c54bcf65014c88e04e4ece99354c5780be39) | 独立 | [`c1ecc731`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/5888c54bcf65014c88e04e4ece99354c5780be39...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 4 / 1 |
| [Windows 工具扩展到 RC26，仅核对记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cdf3aefe0e500e174692b5c2eccfb52739633c70/docs/WINDOWS_ACCEPTANCE.zh-CN.md) | [`cdf3aefe`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/cdf3aefe0e500e174692b5c2eccfb52739633c70) | 独立 | [`82c7703e`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/cdf3aefe0e500e174692b5c2eccfb52739633c70...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 10 / 3 |
| [Windows 工具的原 RC24、RC25 计划](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8b259ac71cb68afe62d38f3afaef631c09fdc87d/docs/WINDOWS_ACCEPTANCE.zh-CN.md) | [`8b259ac7`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8b259ac71cb68afe62d38f3afaef631c09fdc87d) | 独立 | [`82c7703e`](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/8b259ac71cb68afe62d38f3afaef631c09fdc87d...a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 10 / 2 |

Windows 工具列出两个时间点。原先的 `8b259ac7` 保留核对 RC24 与 RC25 的用法，其直接后继 `cdf3aefe` 新增 RC26 计划。它们属于同一条工具分支，均未并入 RC26 软件树。能核对某一版本的证据不表示已完成实际验收。

## 联合测试的证据边界

下列数字来自 RC26 的 Linux 合成联合测试交接，本次仅复核公开源码、父提交关系和索引，未重跑原生测试。独立候选文档中的次数不能与联合批次相加。

| 项目 | 可用记录 | 必须保留的限制 |
|---|---|---|
| 重建检查 | 三语辅助对话场景 42 个 | 完整重建照片检查在 RC25 与 RC26 均为 8/12，每版仍有 4 个既有断言失败。 |
| 扫描取消 | 确认实际点击的取消 10 次 | 另有 5 次 PTX 尝试没有确认实际点击，不计通过。 |
| 跨层定位 | 视口对照 12 次 | 约 100 m 处等价 m、cm 样本写回中心仍相差约 48.8 mm。导航误差不能当作建筑测量精度或验收阈值。 |

本索引未验证 Windows 双机、物理 GPU、真实工程、安装或发布。保留 RC25 的中文小屏坐标警告首次与重复读取记录。Windows 工具中的合成测试不能填入真实验收结果。

## 离线复核

在仓库根目录或交付包解压目录，保留相邻的 `docs/rc25-progress` 和 `docs/rc26-progress`。使用已有 Python 3.10 或更高版本执行以下命令。

```text
python -I -B -S docs/rc25-progress/check_index.py
python -I -B -S docs/rc26-progress/check_index.py
python -I -B -S docs/rc26-progress/test_index.py -v
```

核对器只读两份指定 JSON，先核验旧快照摘要，再按全部父边重算 RC26 归属。以条目为基准和 RC26 为目标重算各自独有提交数与最近共同祖先。合并两份快照中的历史节点并按完整 SHA 去重后有 32 个节点，其中 25 个可从 RC26 回溯到，包括 RC19 起点与 RC26 自身。其余 7 个是五个工具及 Windows 工具的两个旧版本。仅比较提交关系，不判断代码等价或功能覆盖。

退出码 0 只表示快照内部一致。脚本检查固定摘要、重复记录、四父顺序、工具历史、纳入状态及未决事项，不联网、不写文件、不运行 Git 或工作台，也不能证明未来分支状态或授权更新。
