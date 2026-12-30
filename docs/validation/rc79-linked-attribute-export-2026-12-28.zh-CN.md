# RC79 · 用已保存的快照复核工作 PLY 并导出原始属性

[RC78 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/76f7b23564f797d539c0666378022ba4e10d70c7) · [三语操作说明](../TEXT_POINT_IMPORT.md) · [命令](../../scripts/export_text_point_attributes.py) · [结果和 CSV 哈希](rc79-linked-attribute-export-2026-12-28.json)

## 如何选取证据

旧式链接工程仅有 [textCloud.sourceSha256](../../native/src/TextPointImport.cpp) 时，摘要对应导入的原表。工作 PLY 是转换后的另一份文件。[原生快照](../../native/src/RecoveryStore.cpp)可以另存 `snapshotPlyIdentity`，按图层在场景中的位置和 ID 绑定 PLY 字节数及 SHA-256。旧式清单本身没有这项证据，命令会拒绝直接导出。

选用可信备份中的原生 `*.snapshot.json` 时，先看 `--list` 返回的时间和候选图层。按精确 ID 选择图层，用 `--working-ply` 指定实际文件。快照中有 `pointEditKey` 时还需明确提供 `--point-edits`。命令只把快照中的历史路径作为字符串核对，不会据此打开外部模型、工程或删点文件。清单列表不构成对文件内容的验证。

- 流式读取选中的 PLY，按 [RC78 规则](rc78-attribute-text-export-2026-12-28.zh-CN.md)核对布局、单位、编码、有效位、统计和映射。导出的原始属性和计算 SHA-256 的输入来自同一遍读取。
- 依据[删点格式](../../native/src/ScenePointEdits.cpp)核对记录摘要、点数、位图和绑定的源 PLY 摘要。缺少配套记录会停止，多给另一份记录也会停止。未保存的编辑不在历史快照中。
- 回执中 `source_scope` 为 `saved_snapshot`，并记录快照 ID、UTC 时间、快照和 PLY 摘要及删点键。有效性结论限于明确选中的图层与快照。没有核验其他图层文件、外部原表、快照签名或最新工程状态。

**没有带摘要的可信快照时**，请保留旧清单和关联文件，核实当前模型与删点状态。若需要导出当前状态，待任务结束后通过[文件菜单](../../native/src/MainWindowUi.cpp)的“工程另存为…”在原数据目录外保存全新 `.gsw`，重开并核对后按单文件流程导出。[保存副本](../../native/src/WorkspaceDocument.cpp)保留的是此时的内容。旧文件身份存疑时请先恢复可信备份，勿用当前文件给旧记录补摘要。

## 复核结果

Linux CPU、GCC 14.2、Qt 6.8.2、Python 3.12.16。使用合成的两个文本图层、双精度坐标、16 位颜色、有效黑色、强度零、无效占位和缺测。原生探针按[桌面调用方式](../../native/src/MainWindow.cpp)向 `createProjectSnapshot` 传入 `recoveryManifestJson()`。另存并重开单文件副本，再保存删点版本。移走原工作目录和会话目录后执行测试。

| 实测项目 | 单轮结果 |
|---|---|
| 旧式链接工程的历史快照与明确指定的 PLY 副本 | 10 点，CSV 与 RC78 单文件副本导出逐字节一致 |
| 带删点记录的独立快照 | 8 点，索引 0、2、3、4、5、6、7、9，CSV 与 RC78 删点版本逐字节一致 |
| 同名、同为 1,022 字节但坐标不同的另一层 PLY | 因完整摘要不匹配而拒绝 |
| 旧清单、错误来源、缺失或矛盾记录、重名、预取消等（含上一项） | 25/25 未发布，输入和已有结果字节不变 |
| 32,768 点，写入暂存后请求取消 | 退出 130，无目标和暂存残留。重试同一目标，按已有删点记录输出 32,766 点 |

普通环境和 `PYTHONIOENCODING=cp932` 各跑一轮，结果 JSON 逐字节相同。另用 RC78 原生探针复跑[原单文件套件](rc78-attribute-text-export-2026-12-28.py)，结果与[既有记录](rc78-attribute-text-export-2026-12-28.json)逐字节一致，包括 8 组往返、16 份原生普通导出对照和 20 个不发布控制。

## 复跑条件

[C++20 无窗口探针](rc79-linked-attribute-export-2026-12-28.cpp)链接文本导入、WorkspaceDocument（含 moc）、CameraDatasetInfo、工程与 ZIP 组件及 Qt Core、Gui。使用本分支源码和单独保留的 RC78 命令，在源码根目录运行[合成测试](rc79-linked-attribute-export-2026-12-28.py)。

```sh
python3 -B docs/validation/rc79-linked-attribute-export-2026-12-28.py ./history-probe ./rc78-export.py scripts/export_text_point_attributes.py
```

只接受带第 1 版 PLY 摘要表、完整图层记录且无待迁移状态的原生快照（上限 16 MiB）。工具不恢复工程或重写历史。保留的索引限于选中图层的工作 PLY。未运行完整桌面、实际 GUI、Windows、GPU、E57、真实扫描、训练、完整构建或安装。未发布。
