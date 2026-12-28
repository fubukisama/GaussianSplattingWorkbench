# RC79 累计验收 · 核对历史快照与指定工作 PLY

[累计 RC78](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8f69ee932f115bf983de50bc266d23fcc41e2629) · [独立快照命令](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/699eff294146ea3c17283343ad5deabf8bcb3962) · [三语操作说明](../TEXT_POINT_IMPORT.md) · [实际摘要和测试清单](rc79-cumulative-2026-12-28.json)

**导出范围是明确指定的历史图层。** 请先保留可信的原生快照、工作 PLY、原表和配套删点文件。只有旧工程清单时，`textCloud.sourceSha256` 对应原表，不能证明工作 PLY 的历史身份。应先核实原件和删点状态。若只需要当前状态，可另存全新单文件工程并重开核对。不要用当前文件替旧历史补证。

在源码根目录用 Python 3.11 以上版本运行[独立命令](../../scripts/export_text_point_attributes.py)。先查 `--list` 返回的快照 ID、UTC 时间、图层 ID 和 `point_edit_key`。只有当该层的键非空时才提供对应的 `--point-edits`。快照中的路径只用于辨识记录，命令不会沿它们打开外部模型。列表不验证实际文件。成功回执应保留 `source_scope=saved_snapshot`、快照摘要、层 ID、工作 PLY 摘要和删点键。它们仅支持所选记录的一致性核对，不证明作者、来源真实性、最新工程状态或其他图层的内容。

## 实际结果

调用[原生快照探针](rc79-linked-attribute-export-2026-12-28.cpp)，从两份合成文本创建链接工程、单文件副本和保存删点后的版本。按桌面调用方式使用 `recoveryManifestJson()` 和 [RecoveryStore](../../native/src/RecoveryStore.cpp)，搬离原工作目录与会话目录后再运行 CLI。产品变化仅为独立 Python 命令。原生代码树与累计 RC78 完全相同。

| 核对 | 本轮 Linux CPU 结果 |
| --- | --- |
| [快照与单文件](rc79-linked-attribute-export-2026-12-28.py) | 快照导出 10 点，删去索引 1 和 8 后导出 8 点。两次与累计 RC78 命令读取相应单文件工程所写 CSV 逐字节一致。整份结果与[独立记录](rc79-linked-attribute-export-2026-12-28.json)相同 |
| 错件和缺件 | 25/25 拒绝且未写出。包括同名、同为 1,022 字节但坐标与摘要不同的 PLY，旧 JSON、缺证据和错误删点绑定。32,768 点在写入中取消，退出 130，无目标或暂存残留，原目标重试保留 32,766 点 |
| [同一快照两层](rc79-cumulative-2026-12-28.py) | 两份 PLY 和一个删点文件分别改名并移入中日文带空格目录。未删点层 32,768 点、已删点层 32,766 点，逐行索引和分别导出的 CSV 均与 RC78 对应。多给、漏给记录各拒绝 1 次。暂存已有内容时出现同名文件，现有字节保留，换名成功。所有输入摘要不变。Linux CP932 子进程产生同一份测试回执 |
| 单文件回归 | [RC78 既有测试](rc78-attribute-text-export-2026-12-28.py) 8 组 56 点读回通过，桌面普通 XYZ/CSV 16 份字节不变，20 个拒绝场景、写入中取消、重名和 32,768 点重试通过。[另 4 份搬移副本](rc78-cumulative-2026-12-28.py) 5 个图层结果也与 RC78 一致。RGB 有效位不能恢复原表 Alpha |
| 其他兼容性 | RC62–68、RC70、RC72–78 的 15 份锁定计划及 15 份迁移副本严格重开。每份 18 项来源指纹、4 个待执行项不变。来源变更、错误派生和照片变化均拒绝。旁文件与几何评价选测 7/7。Full Mip 7/7 选用，错迭代及缺件错配 33/33 拒绝，522 文件摘要未变 |

[Full Mip 留存预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1da32626590020faf729ab054153711ec207c8c6/docs/validation/rc77-full-mip-rescale-2026-12-28.zh-CN.md)和[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)继续独立。另建相机尺度数据集不产生新模型，单模型质量重绑仍拒绝。旧成对标签应从保留原件复核，旧指纹和锁定检查点保持不变。

## 复跑与边界

GCC 14.2、C++20、Qt 6.8.2、Python 3.12.16。重编快照探针、RecoveryStore、TextPointImport 和 ScenePointEdits，链接已核对的 WorkspaceDocument、moc、CameraDatasetInfo、工程和 ZIP 组件及 Qt Core、Gui。历史对照使用[累计 RC78 原命令](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8f69ee932f115bf983de50bc266d23fcc41e2629/scripts/export_text_point_attributes.py)。从源码根目录运行以下测试，令 `HISTORY` 为无窗口快照探针路径，`PRIOR` 为单独保留的 RC78 命令，`PORTABLE` 为[RC78 探针](rc78-attribute-text-export-2026-12-28.cpp)路径。

```sh
python3 -B docs/validation/rc79-linked-attribute-export-2026-12-28.py "$HISTORY" "$PRIOR" scripts/export_text_point_attributes.py
python3 -B docs/validation/rc79-cumulative-2026-12-28.py "$HISTORY" "$PRIOR" scripts/export_text_point_attributes.py
python3 -B docs/validation/rc78-attribute-text-export-2026-12-28.py "$PORTABLE" scripts/export_text_point_attributes.py
python3 -B docs/validation/rc78-cumulative-2026-12-28.py "$PORTABLE" scripts/export_text_point_attributes.py
```

仅覆盖有版本 1 PLY 身份表的受支持快照与已保存文本属性。请使用静止的可信副本，提交前的文件状态复核不能锁定并发写入。最终取消检查与提交间仍有竞争窗口。只在 Linux 验证了同目录硬链接提交。Windows 重命名策略、网络卷、完整构建与 CTest、GUI、GPU、E57、真实扫描、训练和实际安装未验。没有新增桌面按钮，未发布或安装。
