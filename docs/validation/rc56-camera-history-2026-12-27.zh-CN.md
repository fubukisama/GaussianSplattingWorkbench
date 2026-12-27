# 移动工程后实验档案的相机清单路径

基线为 [RC56](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/33973a649fc09af959c3d87b0f1b551335f23db1)。正常保存后，工程清单和实验的数据集路径已经更新，但实验参数 `cameraDatasetPath` 仍指向旧目录。旧目录离线时，实验记录指向的相机清单已经不存在。[实验历史](../../native/src/GenerationHistoryDialog.cpp)展示这些参数，[恢复流程](../../native/src/MainWindow.cpp)也从记录读取参数。

[实验档案](../../native/src/GenerationHistoryStore.cpp)现在将该字段与其他工程路径一起保存、读取和迁移。[单文件工程](../../native/src/PortableProject.cpp)打包已有记录时，对该字段使用原有的路径映射。没有新增资源收集、目录搜索或按文件名猜测。旧包中已经失联且无法映射的绝对路径不保证可以还原。外部数据未随普通目录移动时仍保留外部引用。

## 定向复核

在 Linux x86-64、Qt 6.8.2 上，用相同的[新增测试函数](../../native/tests/GenerationHistoryStoreTests.cpp)单独组成无窗口 QtTest。实际调用 `GenerationHistoryStore::upsert` 和 `record`，三组单文件对照还调用 `portable::save` 和 `portable::open`，重开前将原目录改名。样本使用含中日文及空格的目录、合成清单与单像素图，后端名称只是记录字段。

| 合成场景 | RC56 | 修复后 |
| --- | --- | --- |
| 移动工程目录，内部数据集，3DGS | 旧路径 | 通过 |
| 移动工程目录，外部数据集位置未变，2DGS | 通过 | 通过 |
| 单文件重开，内部数据集，2DGS | 旧路径 | 通过 |
| 单文件重开，已收录的外部数据集，3DGS | 旧路径 | 通过 |
| 单文件重开，原档案保存绝对路径，gs_depth | 旧路径 | 通过 |

5 组从 1 组通过变为 5 组通过，未计初始化和清理。复核重开后的数据集、相机清单路径、清单与图片字节、身份和锁定策略。3 组打包还核对原实验档案和原清单字节未变。相机标识使用合成值，未执行训练、身份认证或检查点加载。没有修改这些机制。

在已构建对应测试目标的环境中可用 `gsw_generation_history_tests cameraManifestFollowsDatasetOnReopen` 复查。完整测试源通过 moc 与 C++ 语法检查。本次仅运行新增函数，未构建完整应用，未验证窗口、Windows、GPU、真实数据或训练恢复，未发布或安装。
