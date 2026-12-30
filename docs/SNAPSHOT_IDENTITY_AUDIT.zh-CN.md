# 恢复前核对一份历史快照和一个工作 PLY

适用基线为 RC26 `a31f9bbcc05b48abb639d8768d6861ca0ab2be2f`。使用 Python 3 标准库，工具只读命令行指定的文件，结果输出到标准输出。不会遍历工作区、跟随 JSON 中的路径打开文件、恢复工程或改动工作台。每次只核对一个明确配对的工作 PLY。

## 为什么要单独备份

- [MainWindow.cpp](../native/src/MainWindow.cpp#L2273) 将恢复清单交给 [RecoveryStore.cpp](../native/src/RecoveryStore.cpp#L466)。`.gsw/history/*.snapshot.json` 保存版本、快照 ID、时间、源工程路径和 `project`。仅有更新时间变化可能复用上一快照，历史还受保留数量限制。
- [WorkspaceDocument.cpp](../native/src/WorkspaceDocument.cpp#L1466) 的一般图层记录 ID、路径、变换、顶点数及可见性等。各层没有统一的工作 PLY 摘要。[单文件工程快照恢复](../native/src/WorkspaceDocument.cpp#L777) 检查工作区、文件可读性和 PLY 结构，应用后保存工作清单。菜单恢复后需要另行保存工程才会更新单文件。旧式 JSON 工程有不同的恢复路径。
- 删点记录另核对源文件。部分 [相机尺度文件](../native/src/SceneCoordinates.cpp#L456) 和 [打包流程](../native/src/PortableProject.cpp#L194) 会核对特定 PLY 的摘要。不能把原始 GLB、LAS、相机或其他产物的哈希套给工作 PLY。

## 操作

1. 在确定文件对应且停止写入时，将原样快照和所需模型、附属文件一并独立备份。手动核对 `project.sceneCollection.objects` 中的 `id` 和 `path`，明确选中对应副本。同名跨目录时尤其需要核对。工具要求文件名大小写一致，允许整体搬移，不推断目录对应关系。仅在没有对象的旧工程中省略 `--layer`，使用 `project.scenePath`。
2. 首次备份时，用下方第一条命令生成记录。将输出的完整 JSON 另存为独立保护的全新文件，如 `receipt.json`，每一层单独保存。不要覆盖原件或旧记录，不要事后用可疑副本生成记录追认过去。工具无法验证记录的来源与保存时间。
3. 日后恢复前在静止副本上用第二条命令复核。快照原始字节、对象位置和 PLY 的字节数与 SHA-256 必须匹配。重排 JSON 也会使旧记录失配。核对全部所需图层，保留当前工程和未保存编辑的独立副本。若不符或无法认证，暂停覆盖并找回独立备份。

```sh
python3 scripts/audit_snapshot_identity.py --snapshot sample.snapshot.json --layer layer-a --ply cloud.ply --record
python3 scripts/audit_snapshot_identity.py --snapshot sample.snapshot.json --layer layer-a --ply cloud.ply --trusted-receipt receipt.json
```

若只有当时可信、能确定对应关系的同名尺度文件，可以把第二条命令的 `--trusted-receipt receipt.json` 换为 `--trusted-scale cloud.camera-scale.json`。只核对三种 RC26 已知 schema 的 `ply_sha256` 字段，不校验整个尺度合同，不认证快照。不会自动采用模型旁的新文件。

| 退出码 | 含义 |
| --- | --- |
| 0 | `recorded_only` 仅生成记录。核对模式只有 `snapshot_and_selected_ply_match` 表示所选一对与可信记录相符 |
| 1 | `ply_mismatch` 或 `snapshot_or_layer_mismatch`，拒绝匹配 |
| 2 | 输入、基准、图层选择或读取有误，无法认证 |
| 3 | `unverified_no_baseline` 缺基准，或 `ply_matches_scale_snapshot_unverified` 仅 PLY 摘要相符，快照无法认证 |

## 可复验范围

运行 `python3 -IB scripts/test_audit_snapshot_identity.py -v`。Linux Python 3.12.16 合成测试 5 组通过，覆盖同名同长替换、异地原件、换层、换快照、缺基准、尺度摘要、旧式路径及无效输入。每次 CLI 调用前后比较样本目录中的文件与字节。两份 118 字节的 ASCII PLY 均通过测试内的三点格式解析，第二点 X 从 1 改为 2，原摘要以 `f00fe27b` 开头，替换后为 `2585152f`，用旧记录核对返回 1。

这是一项字节一致性核对。它不检查 PLY 结构、全部项目依赖或恢复就绪状态，未改原生逻辑及工程格式。本轮未运行原生界面、Windows、GPU 或真实用户工程。
