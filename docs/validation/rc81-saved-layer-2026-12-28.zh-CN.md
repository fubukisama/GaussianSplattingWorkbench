# RC81 · 按保存版本核对文本图层

基线 [RC79](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/190b5ed83e183caf4886ba35b7bc91eac3ebd850)，树 `ab733764567540871bd9609737b33a7d4634de0a`。独立候选。[使用步骤](../TEXT_POINT_IMPORT.md) · [合成结果](./rc81-saved-layer-2026-12-28.json)

## 复现与改动

用原生接口把两个十点图层保存为单文件工程，对第二层删去索引 1、8 后另存。两份工程的 `--list` 输出、图层 ID、原表摘要和工作 PLY 摘要都相同。RC79 按 ID 从指定工程正确导出 10 或 8 点，但不能核对用户原本选中的保存版本。[导出对话框](../../native/src/ModelExportDialog.cpp)原先只说明普通文本格式的属性限制。[CMake](../../native/CMakeLists.txt)已列入操作说明，却遗漏了说明所引用的独立脚本。

- [工程文档](../../native/src/WorkspaceDocument.cpp)只为未修改的单文件工程给出保存版本与活动图层两个规范 UUID 组成的标识。核对视口 ID、工作路径、文本图层记录、点数和删点位图。单独导出模型后，即使编辑器已标记导出，也仍需比对工程保存的删点状态。
- [Ctrl+E 入口](../../native/src/MainWindow.cpp)限定当前可导出、无待保存视口编辑的文本图层。单模型 XYZ/CSV 页要求普通点云且单位已声明、无冲突。提供复制标识按钮和固定命令示例。仅复制两个 ID，不拼接路径，不代存、不启动进程。源码打包规则补入 `source/scripts/export_text_point_attributes.py`。
- 用户在对应源码根目录执行[脚本](../../scripts/export_text_point_attributes.py)，明确选定工程与新 CSV。`--saved-layer` 在同一次打开的包内核对版本和唯一图层，沿用单位、映射、工作数据、删点绑定、输入变更和禁止覆盖检查。新模式回执含 `package_revision`。原 `--list` 和 `--layer-id` 不变。快照仍走原显式流程，不能用此标识替代工作 PLY 或删点记录。
- 标识用于避免错选保存版本。它不校验来源真实性、最新状态或整个工程的字节身份。可信副本可以使用同一标识，重新保存后应重新取标识。使用源坐标，不烘焙视口变换。未知单位、缺少原始属性等情况仍不能借此恢复。

## 实际验收

Debian 13，GCC 14.2，Qt 6.8.2，Python 3.12.16。重新编译 WorkspaceDocument、SceneEditModel、ModelExportDialog 及两份 Qt 元对象。运行 QCoreApplication 探针，与真实 Python 命令联测。两轮分别使用默认编码和 Linux 子进程 `PYTHONIOENCODING=cp932`，结果 JSON 完全相同。下表为每轮结果。

| 检查 | 结果 |
|---|---|
| 两个版本实际重开和读取 | 2/2 为毫米普通点云。活动层匹配。换错 ID、换错路径、错误位图长度、未保存删除、单独导出后删除仍有差异或工程已改时均无标识 |
| 按对应标识导出 | 2/2 与 RC79 对应 CSV 字节相同。保留 10 点与 8 点，后者索引为 0、2、3、4、5、6、7、9 |
| 交叉指定版本 | 2/2 返回 `revision`，退出 1，无新 CSV。快照和不完整标识也分别拒绝 |
| 目标与输入 | 2/2 已存在目标不变。预取消退出 130，无暂存残留，同一目标重试得到 8 点。合成输入逐文件 SHA-256 不变 |

另复跑[单文件](./rc78-attribute-text-export-2026-12-28.py)、[搬移与再映射](./rc78-cumulative-2026-12-28.py)、[历史快照](./rc79-linked-attribute-export-2026-12-28.py)三组。复用已核对的既有原生样本程序，调用本次脚本。输出 JSON 分别与原记录逐字节一致，含 8 组往返、16 份普通 XYZ/CSV 对照、20 个单文件与 25 个历史模式拒绝或取消控制，另含写入中取消和同名竞争。静态翻译检查覆盖隔离源码子集 568 条消息和目录 3,112 项，新增 4 条中英日文本。

## 复跑

用 C++20 构建[本次探针](./rc81-saved-layer-2026-12-28.cpp)和 [RC79 样本生成器](./rc79-linked-attribute-export-2026-12-28.cpp)。使用 Qt Core、Gui、WorkspaceDocument 及 moc、CameraDatasetInfo、工程和 ZIP 模块。样本生成器使用文本导入，本次探针使用 SceneEditModel、PlyPointCloudLoader、SceneCoordinates 及其缓存、质量和预算依赖。在源码根目录将第二个参数指向保留的 RC79 脚本。

```sh
python3 -B docs/validation/rc81-saved-layer-2026-12-28.py ./history-probe ./rc79-export.py scripts/export_text_point_attributes.py ./reference-probe
```

| 文件 | SHA-256 |
|---|---|
| scripts/export_text_point_attributes.py | `5abc641bba0ae78ba66495266ed97e4631a7b4588f8456c774338e1618fedeee` |
| native/src/WorkspaceDocument.cpp | `31db215eb1f4db2323ee8dbb3c94df1da4571cf43eac459f29750c2470723018` |
| native/src/ModelExportDialog.cpp | `f2a4b4f2c94ab0f36b8f3808efc6cde082bd73120d9a9e9adbbc704e1e073226` |
| 验证结果 JSON | `b0e45d2ad6415d89463bf8c66d822e3c1db6e83c4d94ca29cf8ef15955d67d1d` |

主窗口接线和安装规则仅静态核对。环境缺 CMake 和完整 OpenGL 开发头，未构建主窗口或完整应用。未运行桌面、剪贴板、Windows、GPU、真实工程或训练，未安装或发布。实机需复查三语切换、单模型与集合切换时的显示、复制和关闭动作、随附脚本位置及用户明确选择新目标后的导出。
