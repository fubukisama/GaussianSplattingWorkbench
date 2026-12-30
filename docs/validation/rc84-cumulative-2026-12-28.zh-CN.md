# RC84 · 保存版本与当前图层联测

[累计 RC82](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/00fb0fd7ba75110b622913657c4006be38418716) 为第一父，[独立 RC81](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/60b8c686ac7c20b2580c10da7ff77365bedba9c3) 为第二父，共同基线为 [RC79](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/190b5ed83e183caf4886ba35b7bc91eac3ebd850)。保留 RC82 的文本解析器，按原字节引入 RC81 的 13 个非日志文件，三语日志各保留两项。本轮只新增本文、[数据](./rc84-cumulative-2026-12-28.json)、[图层切换探针](./rc84-cumulative-2026-12-28.cpp)和[联测脚本](./rc84-cumulative-2026-12-28.py)。未合并 PTX 或 E57 专项。

## 怎样避免导错保存版本

在可信单文件工程中核对当前文本点云。按 [Ctrl+E 指南](../TEXT_POINT_IMPORT.md)取得保存版本与图层标识，关闭对话框，自行指定对应工程和全新 CSV。窗口内普通 XYZ/CSV 仍导出坐标与显示色。复制动作只取两个 ID，代码路径不代存、不运行外部命令。标识不能证明某份文件最新、完整可信，也不能恢复缺失属性。历史快照仍要求显式提供匹配的工作 PLY 和必要的删点记录。

- 两个十点图层，第二层保存删除索引 1 和 8。新探针加载后仅活动的第二层有标识。切换第一层后工程处于修改状态，两层都没有标识，目标尚不存在。测试显式另存并重开后仅第一层有新标识，第二层删点记录不变。
- 两份工程的 `--list` 相同。互换标识时 2/2 以 `revision` 拒绝且没有 CSV。正确指定原件、另存件和搬移副本，导出分别为 8、10、10 行。回执中的版本、图层、工作 PLY 和原表 SHA-256 均相符，后两份 CSV 字节相同。重复写入 3/3 拒绝，所有合成输入和两个新包逐文件校验不变。
- [同一个图层的两个版本](./rc81-saved-layer-2026-12-28.py)另测 10 与 8 行，交叉指定 2/2 拒绝。错图层、错路径、位图差异或未保存编辑均不能取得标识。已有目标 2/2 保留，取消返回 130，换回有效请求可重试。隔离目录随附脚本用 Linux 子进程 `PYTHONIOENCODING=cp932` 再跑，结果 JSON 与默认执行逐字节一致。
- 新编译的 RC78、RC79 样本程序与实际 CLI 复测单文件 8 组往返、普通 XYZ/CSV 16 份不变、单文件 20 项及历史模式 25 项未发布控制。搬移后两层各保留 32,768 和 32,766 点，核对错层掩码、写入中取消、同名竞争与重试。未自动读取历史路径。

## 文本解析回归

按 [RC82 复跑方法](./rc82-cumulative-2026-12-28.zh-CN.md#复跑)，使用当前源码和 RC79 分别重编解析器。两组输入各 32,768 点，每项交替 6 对。新进程首次和同进程第二次都计入预览及转换，仅比较同一轮 Linux 合成数据。表中为毫秒中位数。

| 模式 | RC79 | RC84 | RC84 耗时较低 |
|---|---:|---:|---:|
| XYZ 首次 | 610.56 | 119.27 | 6/6 |
| 双标志 CSV 首次 | 624.88 | 132.68 | 6/6 |
| XYZ 再次 | 180.65 | 130.13 | 5/6 |
| 双标志 CSV 再次 | 217.48 | 149.60 | 6/6 |

同进程 XYZ 有一次从 151.01 ms 增至 309.74 ms。峰值常驻内存没有稳定改善。解析器沿用 RC82，未测相对 RC82 的加速或整应用交互耗时。24 对的工作 PLY 摘要、元数据、进度序列一致。另取各模式完整结果逐字节对照，XYZ 为 1,704,228 字节，CSV 为 2,032,021 字节。原生字段测试和两遍间等长改动拒绝后重试均通过。合法 15/15、拒绝 18/18、混合列 5/5、取消 10/10 和重试 2/2 符合预期。

## 兼容检查

RC62–68、70、72–79、82 的 17 份合成锁定计划及 17 份迁移副本严格重开。每份 18 项来源指纹、4 项待执行、尝试 0 次，27 个文件字节不变。来源指纹、尺度派生、照片摘要三类错配均拒绝。旁文件 5 项和评价 4 项共 9/9，通过取消后重试、旧结果保全及角色与单位对照，方法名见数据。复用已核对的未改动 Full Mip 选用探针，合法 7/7、错迭代拒绝 7/7、缺件与错配拒绝 26/26，522 个文件摘要不变。单模型定尺度仍不支持质量重绑。控制点重准备和 Full Mip 留存预检仍独立，旧指纹和历史数据保持原样。

## 构建与复跑边界

Debian 13 x86_64，GCC 14.2，C++20，`-O2 -DNDEBUG -fPIC -ffunction-sections -fdata-sections`，Qt 6.8.2，CMake 3.31.6，Python 3.12.16。隔离源子集执行前后核对 263 个 Git 文件对象，另核对本次两个探针文件。重编完整 MainWindow、ModelExportDialog、WorkspaceDocument 翻译单元及对应的三份 moc，另编 SceneEditModel、TextPointImport、TextPointImportTests 和探针。主窗口启用原生 LAS 定义及项目版本定义，10 条警告位于导入、训练与其他既有代码，未出现在 Ctrl+E 变更处。用 `g++ -r` 局部链接三个入口对象和 moc，`nm -C` 确认图层标识方法与新对话框构造函数均有定义。无窗口程序复用未变的工程、ZIP、几何与导出模块。单文件探针首次手工链接缺压缩库，补入现有库后通过。翻译脚本检查子集 1,055 条消息与目录 3,112 项。

沿用 [RC81 探针构建说明](./rc81-saved-layer-2026-12-28.zh-CN.md#复跑)。`history-probe` 使用 RC79 样本源码和本版 TextPointImport，`switch-probe` 用本页 C++ 源码替换驱动，链接本版 WorkspaceDocument、moc、CameraDatasetInfo、工程与 ZIP 库和 Qt Core、Gui。两个程序均只用 QCoreApplication。由源码根目录执行以下命令，样本由脚本在临时目录生成。

```sh
python3 -B docs/validation/rc84-cumulative-2026-12-28.py ./history-probe ./switch-probe scripts/export_text_point_attributes.py
```

独立取出项目两条原样 `install(FILES ...)` 规则，使用 CMake 的独立暂存前缀生成 `source/docs/TEXT_POINT_IMPORT.md` 和 `source/scripts/export_text_point_attributes.py`，两文件逐字节一致。正式 `cmake -S native` 在源子集发现 Qt Core、Widgets、OpenGL 后，止于第 34 行必需的 Qt6Svg 配置文件缺失。还提示 XKB 与 Vulkan 头缺失，后续 LinguistTools 和 E57 查找尚未执行。别处 E57 的独立结果不计入本轮。完整应用链接、CTest、实际 Ctrl+E 和剪贴板、Windows、GPU、真实工程与训练仍待验。未发布或安装。
