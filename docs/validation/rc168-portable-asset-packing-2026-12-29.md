# RC168 · 保存中的模型变更 / 保存中の変更 / Portable save consistency

[RC167](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/14a9c8a2282057b933fd94fdfde22d561385facb) · [工程格式 / 形式 / Format](../PORTABLE_PROJECTS.md) · [实现 / 実装 / Code](../../native/src/PortableProject.cpp) · [Qt](../../native/tests/PortableProjectTests.cpp) · [结果与复跑 / 再実行 / Evidence](./rc168-portable-asset-packing-2026-12-29.json)

**中文**　在有删点记录的工程上，保存前请停止其他写入。若保存失败，请保留上次可正常打开的工程、原始 PLY 和工作副本。核对并恢复与记录匹配的原件，再用新文件名另存和重开。旧版本报错后留下的文件需先用副本确认能否打开，本修复不会补回已损坏的存档。不同路径即使字节相同也要为每份预留空间。只有确实共用同一源时才重复引用同一路径，图层变换与删点各自保存。

**日本語**　保存前に他の書き込みを止めてください。失敗したら、前に開けたプロジェクト、元の PLY、作業コピーを保持します。記録に一致する原本を確認・復元し、新しい名前で保存して開き直してください。旧版のエラー後に残ったファイルはコピーで確認します。破損済みのデータは復元されません。別パスは内容が同じでも個別に格納されます。実際に同一の原本を共有する場合だけ同じパスを使ってください。変換と削除はレイヤーごとに保持されます。

**English**　Stop other writers before saving. After an error retain the last working package, original PLY and workspace. Restore the exact matching input, save under a fresh name and verify reopening. Check a copy of any file left after an older version reported failure. This change cannot recover earlier damage. Budget space per distinct path. Reuse one path only for layers intended to share the same source. Their transforms and edit records remain independent.

## 实测 / 実測 / Linux CPU

- 在首次有正总量的进度回调中，替换临时模型的一个强度字节或换入另一份合法删点记录。长度和修改时间保持不变。这是可重复的写入时序对照，不估计真实发生率。
- **原版 2/6，新版 6/6**。原版四次都报错，原地保存有两次替换旧包且无法重开，另存两次留下新目标。新版四次均拒绝，旧包字节不变、可重开，另存没有新目标。恢复原内容后重试均通过。完整 `native_portable_project` 一组通过，含这六例共 33/33，不计初始化和清理。
- [打包计划](../../native/src/PortableProject.cpp)继续核对[原始记录](../../native/src/ScenePointEdits.cpp)。本次把记录中绑定的模型 SHA-256 和记录键交给原有 ZIP 写入校验，实际传给 miniz 的字节须匹配，包含另存时的暂存副本。仍保留预检、文件状态、取消、目标版本冲突与原子提交检查。保护范围是当前图层已绑定的模型与删点记录。不能据此保证未绑定资源不变或阻止一切并发修改。
- 三层均用相同文件名。A 和 B 是不同路径的同一内容，C 保持大小和坐标、仅第一条不透明度参数不同。三层各有 4,096 条 3DGS 记录，第二层隐藏。核对两次另存的完整模型字节出现次数、移走合成外链目录后的重开、独立变换与掩码。单文件使用路径映射和无压缩 ZIP64，未走单件 [DurableArtifactStore](../../native/src/DurableArtifactStore.cpp)，未做内容去重。

| 引用 / パス / Paths | 完整 PLY 载荷 / PLY bytes | 首包 / First .gsw | 再另存 / Second .gsw | 首存 ms | 再另存 ms | 重开 ms |
|---|---:|---:|---:|---:|---:|---:|
| A, A, C | 459,472 | 464,420 | 464,886 | 34.19 → 32.75 | 21.93 → 22.22 | 12.90 → 11.23 |
| A, B, C | 689,208 | 694,368 | 695,006 | 30.09 → 33.43 | 21.83 → 26.01 | 14.96 → 12.21 |

大小在两版间一致。每行 3 对交替顺序测量，时间为原版 → 新版中位数。进度总量 922,304 / 1,381,776 字节包含工作副本与归档两个阶段，不能作为物理磁盘读写量。保护增加了校验开销，未宣称节省空间或提速。仅 Linux CPU 合成测试，未重建完整应用或安装，未验 Windows、GUI、GPU 或训练。

保存データと削除記録の両方を確定前に照合します。サイズは両版で同一です。時間は 3 組の中央値であり、高速化の保証はありません。Linux CPU の合成試験のみです。

Both bound byte streams are checked before commit. The four failure controls preserved the previous package and allowed retry. Sizes were identical across builds. Times are medians of three paired runs, with extra validation cost on repeat Save As. No speed claim or full application build. Synthetic Linux CPU only.
