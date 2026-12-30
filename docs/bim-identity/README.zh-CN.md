# 核对 GLB / glTF 中的 IFC 构件标识

**本工具只比较指定的元数据字符串。** 先由使用者确认 IFC 版本、构件 `GlobalId` 和源文件中的位置。核对器不会读取 IFC、推算几何对应、生成 GUID 或修改模型，也不会创建 BIM、转换 IFC 或证明某个标识确实属于该构件。

## RC25 实际保存的内容

检查的源码提交为 [`c1ecc7314d89408c9c73b1357ef0ccd0718c380b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c1ecc7314d89408c9c73b1357ef0ccd0718c380b)，树为 `00d24022ed532850249fed2dc6dbe0d5add1b24f`。

- [桌面导入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/MainWindow.cpp#L4004-L4026)把支持的高斯 GLB 解码为工作 PLY，另读原件计算摘要。[图层来源记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/GlbImportRecord.h#L14-L30)包含原文件名、格式、可用时的原件 SHA-256 和 `originalEmbedded: false`。[项目保存](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/WorkspaceDocument.cpp#L1490)按图层记录来源。图层 ID 标识槽位，原件哈希标识文件字节，二者都不能单独确定构件。
- [高斯读取器](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/GaussianGlb.cpp#L181-L189)允许并跳过 `extras`。其[单节点、单网格限制](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/GaussianGlb.cpp#L224-L245)和[工作 PLY 字段](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/GaussianGlb.cpp#L335-L345)没有建立构件对应表。它只支持限定的 Gaussian GLB 配置，不能据本工具能检查多节点文件推断桌面可以导入同一文件。
- [高斯 GLB 写入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/GaussianGlb.cpp#L117-L123)会[重建输出节点](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/GaussianGlb.cpp#L169)。[普通网格和点云写入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/ModelExport.cpp#L770-L782)在根级 `extras` 写入源坐标与应用变换标记。[多模型清单](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c1ecc7314d89408c9c73b1357ef0ccd0718c380b/native/src/ModelCollectionExport.cpp#L180-L190)按层列出文件。上述路径没有把任意输入节点或网格的 IFC 标识写回。请保留原始 GLB、对应 IFC 版本、人工映射和独立证据。对 glTF 还应保存所有外部资源。

## 无需安装的合成示例

在仓库根目录使用已有的 Python 3.10 或更新版本。按顺序执行，程序只把 JSON 写到标准输出。源码和示例在 [scripts](../../scripts/audit_bim_identity.py) 与本目录中。

```text
python -I -B -S scripts/audit_bim_identity.py docs/bim-identity/mapping.json docs/bim-identity/source.gltf
python -I -B -S scripts/audit_bim_identity.py docs/bim-identity/mapping.json docs/bim-identity/source.gltf docs/bim-identity/comparison.gltf
python -I -B -S scripts/test_bim_identity.py -v
```

[源文件](source.gltf)有两个名为 Wall 的节点、两个单点网格及一个匿名父节点。两行[人工映射](mapping.json)分别把示例标识指定到节点 0 和网格 1。[对照文件](comparison.gltf)调换了两个同名节点的顺序，并去掉第二个标识。它是手工构造的导出后情形，未运行 Workbench 导出器。

| 操作 | 映射行 0 | 映射行 1 | 退出码 |
|---|---|---|---|
| 仅检查源文件 | 节点 0 唯一 | 网格 1 唯一 | 0 |
| 加入对照文件 | 在节点 1 找到同一字符串 | 指定字段内未找到 | 1 |

## 自备映射

1. 确认原 IFC 构件表和源模型版本。将 [mapping.json](mapping.json) 复制为独立文件，保留 `schema`，填写可信的源文件完整字节 SHA-256，使用 64 个小写十六进制字符。若有工作台导入时的原件摘要，可用于核对 GLB。修改、换行变化、重打包或把 glTF 换成 GLB 都会改变摘要，先核查来源，切勿为消除报错直接替换摘要。
2. `fields` 在 `node` 或 `mesh` 下各指定一条相对 `extras` 的键路径。示例的 `["BIM","GlobalId"]` 读取 `nodes[i].extras.BIM.GlobalId`，`["IfcGUID"]` 读取 `meshes[j].extras.IfcGUID`。键名和标识均区分大小写，点号不拆分。只需一种位置时可省略另一类。两份文件按相同规则扫描，不自动猜测新字段。
3. `bindings` 每行列出 `globalId`、`owner` 和源数组零基 `index`。只支持一对一映射。IFC 压缩标识的词法要求为 22 个字符，首字符 0 至 3，其余为数字、大小写英文字母、下划线或美元符。词法有效不能证明标识来自真实 IFC。多构件合并、构件拆分、实例或多个项目重用标识时，应另存人工关系表。
4. 第一个参数是映射 JSON，第二个是源模型，可选第三个为待核对模型。源端同时核对位置和标识。对照端只在指定字段中查找完全相同的标识，允许节点顺序变化。每个导出文件分别检查。若按图层导出，应为该文件限定预期构件范围，避免把其他文件里的构件记为缺失。

## 结果和限制

- 退出码 **0** 表示列出的映射在所选字段中唯一。**1** 表示需要复核。**2** 表示输入、结构、映射或源摘要无效。重复的人工标识或位置直接拒绝。输出用零基 `binding` 回指映射行，不列原始名称、ID 或本机路径。文件摘要也能关联文件，分享前仍须审阅。
- `missing_owner`、`missing_field`、`invalid_field`、`mismatch` 区分源位置不存在、字段缺失、值格式错误和标识不符。`duplicate` 表示同一标识出现在多个指定位置。`shared_mesh` 和 `unused_mesh` 表示网格被多个或零个节点引用，无法据此归属到唯一实例。
- 对照端 `not_found` 仅说明在所选字段内未找到。字段改名、拆分或导出省略都可能产生此结果。只有先确认源端 `unique` 才适合讨论同一字符串是否仍可找到。对照端 `unique` 也不能证明几何未换、语义仍完整或实际发生过导出。
- 计数中的 `unnamed` 表示未命名，`missing` 表示没有找到指定路径。允许未映射的分组节点和无标识网格。`outsideMap` 为有效但不在人工清单中的出现次数，不自动扩充清单。所选字段出现重复 ID 或非法值时，即使不在清单中也需复核。工具扫描整个节点和网格数组，不判断当前场景可达性。
- 只处理 glTF 2.0 JSON 和带一个 JSON 块、可选一个 BIN 块的 GLB 2.0。映射与每段 JSON 各限 8 MiB，BIN 分块计算摘要。不会打开任何 URI、缓冲区外链、纹理或其他文件。glTF 摘要仅绑定顶层文件。未验证几何、扩展语义、材料、外部资源、完整 glTF 规范或 IFC 属性集。

本次在 Linux Python 3.12 用合成 glTF 和 GLB 做了 15 项测试，包括标识重复、共享网格、匿名节点、位置错误及缺失。测试在临时目录生成微型输入，核对前后字节与修改时间。未编译或运行工作台，未在 Windows、物理 GPU、真实 BIM 数据或实际 IFC 映射上验证。
