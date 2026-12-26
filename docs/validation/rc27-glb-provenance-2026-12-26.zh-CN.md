# RC27 高斯 GLB 来源记录回归 · 2026-12-26

验证提交 [dae3f3ac](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/dae3f3ac744b7d22940b91f5935792f8e60d736d)。这组样本在另存、移包、历史恢复和新进程重开后保留了 GLB 源名和完整源文件摘要。只提交验证记录，未修改生产代码、默认值或工程格式。

**请单独保存原始 GLB。** 工作台保存从 GLB 解码出的工作 PLY。三个工程包的文件表都没有 GLB，也没有与原件字节摘要相同的条目。来源记录不能重建原件，也不能证明外部文件仍在。

## 方法与观察

云端 Linux、Qt 6.8.2、中文菜单、Mesa 软件渲染、1920 × 1080。RC27 相对快照候选 `6d1e5427` 的生产代码仅改动 `LasPointWindow.cpp`。按 RC27 精确版本编译这一文件，复用已核对的 144 个对象并重新链接。最初未配置测试平台的屏幕描述，程序未进入菜单。补用已有屏幕配置后，以下三个独立进程均返回 0，共 37 条驱动记录，含启动和退出。

| 进程 | 从文件菜单执行 | 结果 |
| --- | --- | --- |
| 1 | 导入普通 `panel.ply`，追加 `packed3.glb`，另存为两个不同的单文件工程 | 第二层显示原名、源摘要与图层 ID。两包当前场景一致。第一包内尚无历史，第二包带一条可选历史 |
| 2 | 将第二包移到新目录并改名，工作目录不放 GLB。打开后用普通 `note.ply` 替换活动层，从版本历史还原首次保存的场景，再另存为 | 替换沿用图层 ID，来源说明清空。历史框提示会核对工作 PLY 摘要。恢复后活动层回到 `packed3.ply`，原名、摘要和 ID 重新显示。恢复时有修改，另存后清除修改标记 |
| 3 | 将恢复后另存的包移至另一目录，再次改名，无原 GLB，启动新进程打开 | 当前层、两层 ID、工作文件摘要和来源说明一致，窗口未标记修改 |

逐一核对项目树的辅助说明、工程包 CRC、`project.json` 当前场景、选中历史记录及工作 PLY。两次移动前后的包摘要一致，打开及另存未改写输入包。合成原件和普通 PLY 导入后字节不变。

## 本次可核对的记录

`sceneCollection.objects` 中对应图层的 `glbImport` 与原始 GLB 独立计算的 SHA-256 一致。三个包中该字段完整相同，恢复后仍保留所选快照的 ID 和项目内容。

```json
{
  "schema": "gsw.glb_import/1",
  "sourceName": "packed3.glb",
  "sourceFormat": "GLB",
  "workingFormat": "PLY",
  "originalEmbedded": false,
  "sourceSha256": "e31f6f777fc8ab0616cf7b2bd9230772b31c6a76f9faeff58f608119a4511da5"
}
```

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| 原件 packed3.glb | 4548 | `e31f6f777fc8ab0616cf7b2bd9230772b31c6a76f9faeff58f608119a4511da5` |
| 工作副本 packed3.ply | 2483 | `118914e98c466a0b84bcb614dbe457fcc7a1d0c605b8debfbef09dee496e233e` |
| 普通图层 panel.ply | 243 | `7c62487f82953f84f250a263b01e2bc0ad00cc059a9fe1cbe4c871496e15eb27` |

选中历史的 `snapshotPlyIdentity` 版本为 1。两项摘要分别与包内两份 PLY 对应。最后一个包内共有四条历史，其中三条包含 GLB 工作层，均保留相同的来源记录和工作摘要。另有一条对应临时替换的普通 `note.ply`，其摘要对应临时输入，使用 `unavailable-history/` 占位，包内没有该临时文件，不能据此声称这条历史可恢复。普通图层和该占位记录都没有误带 GLB 来源。

本次桌面程序 SHA-256 为 `ce79182655e9320a6f119aade535b9d40ba32ccc7a83d854c51fba6e9a86618a`。首次另存、移动前第二包、恢复另存后三份归档的 SHA-256 依次为

```text
5e5c5b15be6091d470496c23474ff877993c9949315bea5fe932c0647dee6fad
5afb91dd3db29a4989696d81024c8fb24c7685e28a95eca78f5866c53cc5f6d2
995872af2c66c4e78dbbff08f2b46cdde3f50ebfa6f8088eec051054f842b5e4
```

以上归档摘要只用于比对此次样本。复查时使用自己的小型合成高斯 GLB 和普通 PLY，按表中操作逐层核对同一批输入。新建工程会产生新的 ID 和时间。未核验无来源记录的旧工程、Windows、物理 GPU 或实物数据。缺少来源摘要时无法据工作 PLY 推断原 GLB 摘要。
