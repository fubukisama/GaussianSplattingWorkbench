# RC78 · 2026 年 12 月 28 日

[上一篇 RC77](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5c35cc67b69ce4b95185c2de63f3c1fa3dee8356/docs/rc77-progress/README.zh-CN.md) · [首选源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/8f69ee932f115bf983de50bc266d23fcc41e2629) · [三语指南](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8f69ee932f115bf983de50bc266d23fcc41e2629/docs/TEXT_POINT_IMPORT.md) · [独立 CLI](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8f69ee932f115bf983de50bc266d23fcc41e2629/scripts/export_text_point_attributes.py) · [累计验收](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8f69ee932f115bf983de50bc266d23fcc41e2629/docs/validation/rc78-cumulative-2026-12-28.zh-CN.md) · [数据与摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8f69ee932f115bf983de50bc266d23fcc41e2629/docs/validation/rc78-cumulative-2026-12-28.json) · [复跑脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8f69ee932f115bf983de50bc266d23fcc41e2629/docs/validation/rc78-cumulative-2026-12-28.py)

**按图层导出原始属性。** 在源码根目录用 Python 3.11 或更高版本运行下列命令。先保存并备份单文件工程，查看列表，再用实际图层 ID 和全新的目标名导出。只访问包内保存的成员。本版不读取外部链接，桌面 XYZ/CSV 仍仅输出坐标和显示色。

```sh
python scripts/export_text_point_attributes.py "project.gsw" --list
python scripts/export_text_point_attributes.py "project.gsw" --layer-id "LAYER_ID" --output "attributes.csv"
```

仅支持具备明确 m、cm 或 mm 单位和原始颜色或强度记录的 XYZ/CSV 图层。按工作 PLY 的源坐标写出并跳过已保存删点。请同时保留回执、工程与原表。读回时手动指定 RGB 范围以及各自的 1 有效、0 无效标志。颜色有效位不表示透明度，原表 Alpha 未被保存。旧工程遗漏的标志无法推回，需要从原表重新导入。

源码分支 `cloud/gsw-rc78-20261228`，提交 `8f69ee932f115bf983de50bc266d23fcc41e2629`，树 `9f1f8750431c1ed47e1dfe26bb7ed217b5d77170`。第一父为[累计 RC77](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/539d239757ddff70edfac0067c9592ea7f695509)，第二父为[独立属性导出](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/76f7b23564f797d539c0666378022ba4e10d70c7)。原生源码树未变，未发布或安装。

- Linux CPU 和无窗口 Qt 验收通过。8 组另存重开与明确重映射共 56 个保留点，16 份普通导出前后字节相同。20 组拒绝或取消未写出。另测 32,768 点写入中取消及同名保护，换名重试成功。四份单独搬移的工程共五个图层核对通过。
- 14 份历史锁定计划和 14 份搬移副本严格重开。旁文件和几何评价选测 7/7，文本与 PTX 程序 2/2。Full Mip 完整交付 7/7 选用，错迭代及不完整或错配 33/33 拒绝。
- [Full Mip 留存包预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1da32626590020faf729ab054153711ec207c8c6/docs/validation/rc77-full-mip-rescale-2026-12-28.zh-CN.md)独立保留。匹配原始相机资料可另建新尺度数据集，未生成新模型，单模型质量重绑仍拒绝。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)继续独立，旧成对标签需从原件复核，保留旧指纹和检查点。
- Windows 的同名保护尚待实机验收。Linux CP932 子进程对照仅覆盖管道编码。[构建限制](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)仍适用，未验完整构建和 CTest、Windows、GUI、GPU、E57、真实扫描及训练。
