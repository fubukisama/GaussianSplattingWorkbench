# RC78 累计验收 · 单文件工程导出原始文本属性

[累计 RC77](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/539d239757ddff70edfac0067c9592ea7f695509) · [独立属性命令](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/76f7b23564f797d539c0666378022ba4e10d70c7) · [操作说明](../TEXT_POINT_IMPORT.md) · [结果与摘要](rc78-cumulative-2026-12-28.json)

**使用单独的 [Python 命令](../../scripts/export_text_point_attributes.py)。** 桌面普通 XYZ/CSV 仍输出坐标与显示色，整个 `native/` 与累计 RC77 同树。这里的颜色为映射过的原始 RGB 和独立的颜色有效位，**没有 Alpha 透明度**。需要未映射的列时应保留原始表。未修改旧工程、训练或检查点。

## 留存与读回

1. 保存并备份单文件 `.gsw` 工程。用 Python 3.11 或更高版本在源码根目录运行 `python scripts/export_text_point_attributes.py "project.gsw" --list`。只列候选层，读到列表不代表可以导出。
2. 明确选定已保存的 XYZ/CSV 图层，用 `python scripts/export_text_point_attributes.py "project.gsw" --layer-id "LAYER_ID" --output "new.csv"` 写到未占用的新名称。保留回执的图层 ID、工作 PLY SHA-256 与 CSV。仅访问包内指定成员，不按工程记录打开外部路径。原表摘要取自导入记录，未重新读取原表。保存前的编辑和外部链接数据不在本轮支持范围内。
3. 在“导入文本点云（自选列）”明确选择 XYZ、可用的原始 RGB、对应上限、强度和各自的有效标志。仅在已知 1 有效、0 无效时映射。对旧版未选标志的记录，有限值如 −9999 仍按已保存解释处理。不能自动补回漏选的标志。已知历史导入有误时从原表另行导入。
4. 坐标沿用 PLY 声明的 m、cm 或 mm，不套用场景变换。强度不推断单位。已保存删点在原 PLY 上应用，`ply_index_0` 随图层独立编号。另存裁剪层和重新导入都会建立自己的行号。

## 实际结果

Linux CPU、GCC 14.2、Qt 6.8.2、Python 3.12.16。使用[无窗口探针](rc78-attribute-text-export-2026-12-28.cpp)调用真实导入、保存、删点、裁剪、重开与 `exportModelFile`。首轮链接缺 `ModelInteraction.cpp` 中的 `ModelTransform::isValid`，补齐该已有编译单元后通过。未更改产品源码或放宽比较条件。

| 范围 | 核对结果 |
| --- | --- |
| [独立验收复跑](rc78-attribute-text-export-2026-12-28.py) | 8/8 组，保留 56 点。明确映射另存重开后逐行比较双精度坐标、显示 RGB、原始分量、强度和有效位。强度显示码随新范围重新计算。工具使用前后桌面 XYZ/CSV 16/16 字节一致。整份回执与[原记录](rc78-attribute-text-export-2026-12-28.json)相同 |
| 失败与取消 | 20/20 组按预期未写出，包括无单位、无属性、错编码、图层歧义、错 PLY、缺删点记录及全删。另在 32,768 点写出中途取消，退出 130，目标和暂存均未残留。提交前出现同名文件，保留对方字节，换名成功写出 32,768 点 |
| [新增对照](rc78-cumulative-2026-12-28.py) | 单独搬移 4 个包后按精确 ID 导出 5 个图层，原件不变，5/5 重名拒绝。母层 10 点，裁剪层 5 点，对应母层 0、1、2、3、5，子层索引 0 至 4。两份已编辑工程均验证删点记录自身摘要、点数、PLY 摘要、索引 1 和 8，读回各 8 点 |
| 属性边界 | 两张表仅未映射的 Alpha 不同，原表摘要不同、工作 PLY 与导出 CSV 均相同。未映射标志的另一组中，有限 −9999 与黑色为有效，缺测标记仍无效。Linux 子进程继承 CP932 后，新增对照结果逐字节一致 |
| 兼容性 | 文本与 PTX 原生测试程序 2/2。RC62–68、RC70、RC72–77 合成计划原件和迁移副本各 14/14 严格重开，每份 18 项指纹和 4 个待运行项不变。来源、派生、照片不匹配各拒绝 1 次。旁文件和评价取消等选测 7/7 |
| Full Mip | 完整交付 7/7 选用，错迭代 7/7、缺件或错配 26/26 拒绝，522 文件摘要不变。[单独预检与数据集说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1da32626590020faf729ab054153711ec207c8c6/docs/validation/rc77-full-mip-rescale-2026-12-28.zh-CN.md)未合入。新尺度数据集不产生新模型，单模型质量重绑仍拒绝。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)继续独立 |

Linux 在同一目标目录暂存，关闭后以硬链接提交新名。不支持硬链接的文件系统可能停止。Windows 分支依赖重命名拒绝重名，尚未实机验证。最后一次取消检查与提交之间仍有竞争窗口。未验证断电或网络卷。未运行完整 GUI、Windows、GPU、E57、真实扫描、训练、全量构建或 CTest。未发布、未安装。

## 复跑

按[原验收所列组件](rc78-attribute-text-export-2026-12-28.zh-CN.md)构建探针。此次另编译 ModelInteraction、ModelExport、GaussianGlb、SpzIO、SPZ 两个实现单元、TextPointImport、SourceCropPartition、SourceCropPly，复用源码已核对的工程、ZIP、场景、PLY 和质量组件，链接 Qt Core、Gui、zlib、zstd。使用 C++20、`-O2 -fPIC -ffunction-sections -fdata-sections` 和链接器 `--gc-sections`。从源码根目录运行以下命令，测试只创建合成临时数据。

```sh
python3 -B docs/validation/rc78-attribute-text-export-2026-12-28.py ./probe scripts/export_text_point_attributes.py
python3 -B docs/validation/rc78-cumulative-2026-12-28.py ./probe scripts/export_text_point_attributes.py
```
