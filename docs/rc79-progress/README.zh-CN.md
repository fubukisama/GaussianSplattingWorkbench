# RC79 · 2026 年 12 月 28 日

[上一篇 RC78](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/766008821fa2ebac3a35527ec8518f85e94b0a4f/docs/rc78-progress/README.zh-CN.md) · [首选源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/190b5ed83e183caf4886ba35b7bc91eac3ebd850) · [三语指南](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/190b5ed83e183caf4886ba35b7bc91eac3ebd850/docs/TEXT_POINT_IMPORT.md) · [属性 CLI](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/190b5ed83e183caf4886ba35b7bc91eac3ebd850/scripts/export_text_point_attributes.py) · [累计验收](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/190b5ed83e183caf4886ba35b7bc91eac3ebd850/docs/validation/rc79-cumulative-2026-12-28.zh-CN.md) · [数据与摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/190b5ed83e183caf4886ba35b7bc91eac3ebd850/docs/validation/rc79-cumulative-2026-12-28.json) · [复跑脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/190b5ed83e183caf4886ba35b7bc91eac3ebd850/docs/validation/rc79-cumulative-2026-12-28.py)

**导出可信备份中的指定历史图层。** 在源码根目录使用 Python 3.11 或更高版本，先用下列命令核对快照 ID、UTC 时间和图层 ID。

```sh
python scripts/export_text_point_attributes.py "survey.snapshot.json" --list
```

同一快照中，各层的删点记录可以不同。按下表选择参数，替换成真实文件名和精确 ID。目标 CSV 须为未占用的新名称。

| 已选图层 | 在快照路径后追加 |
| --- | --- |
| `point_edit_key` 为 `null` | `--layer-id "ID" --working-ply "points.ply" --output "new.csv"` |
| `point_edit_key` 为摘要 | `--layer-id "ID" --working-ply "points.ply" --point-edits "selected.bin" --output "new.csv"` |

命令核对工作 PLY 的字节数、完整 SHA-256 和必要的删点记录，不沿旧路径寻找外部文件。只核对指定快照与明确提供的资料，不认证快照来源、所有图层或最新工程。保留原始资料、回执与 CSV。

**只有旧式 JSON 清单时请停止。** 原表摘要不能证明工作 PLY 的历史身份。先备份并核实原件与删点状态。只需当前已核实内容时，可在原数据目录外将工程另存为全新单文件 `.gsw`，重开副本核实后照 RC78 单文件流程导出。另存不能补证历史。

源码分支 `cloud/gsw-rc79-20261228`，提交 `190b5ed83e183caf4886ba35b7bc91eac3ebd850`，树 `ab733764567540871bd9609737b33a7d4634de0a`。第一父为[累计 RC78](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8f69ee932f115bf983de50bc266d23fcc41e2629)，第二父为[快照独立候选](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/699eff294146ea3c17283343ad5deabf8bcb3962)。原生树不变。仅新增命令用法，未增加桌面按钮，未发布或安装。

- Linux CPU 与无窗口 Qt。两组搬移快照输出与对应单文件工程逐字节一致，25/25 项预期拒绝。写入中取消后原目标可重试。另测同一快照两层分别保留 32,768 和 32,766 点，竞争同名时已有文件保留，换名成功。
- 8 组单文件属性往返、16 份普通 XYZ/CSV 字节比对、20 项未写出对照均通过。旧计划和迁移副本各 15/15。旁文件和评价选测 7/7。Full Mip 完整选用 7/7，错迭代及缺件错配拒绝 33/33。
- [Full Mip 预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1da32626590020faf729ab054153711ec207c8c6/docs/validation/rc77-full-mip-rescale-2026-12-28.zh-CN.md)与[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)保持独立。新尺度数据集不产生新模型，单模型质量重绑仍拒绝。旧成对标签应从原件复核并保留锁定指纹及检查点。
- [构建限制](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)仍适用。未验证 Windows、完整 GUI、GPU、E57、真实扫描、训练、完整构建与 CTest。
