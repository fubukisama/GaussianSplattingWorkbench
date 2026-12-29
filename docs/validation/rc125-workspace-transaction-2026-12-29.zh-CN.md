# 恢复工程版本失败时保留当前编辑

RC125 基于 [RC117](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3c22499babd10c51853d40f00e11687f2e135590) 独立验证。仅修改单文件工程的快照恢复。RC123 的卸载提示、RC124 的导出改动均未合入。[测试记录、源文件与二进制摘要](rc125-workspace-transaction-2026-12-29.json)

## 用户会遇到什么

在“工程版本历史”中恢复快照时，如果工作目录里的清单无法提交，旧版会报错，但当前编辑已经被快照替换，还会增加一条历史。此次修复让失败保留当前编辑。应先保留工程包和恢复目录，确认所需模型完整、工作目录可写后再重试。**成功恢复仍会切换当前编辑，操作前请先另存想保留的修改。** 恢复成功后，需保存工程才会更新单文件包。此变更不会找回此前已丢失的编辑。

[主窗口](../../native/src/MainWindow.cpp) 的 `snapshotHistoryAction` 调用 `showSnapshotHistory()`。原先 [WorkspaceDocument::restorePackageSnapshot](../../native/src/WorkspaceDocument.cpp) 先应用快照并发出信号，主窗口随即刷新、记录历史，最后才尝试写工作清单。现用独立文档共享本次会话的锁，沿用工作 PLY、快照身份、删点、站点和清单校验。仅当同一工作清单写入成功后，才接收已准备的场景、网格、相机、数据集及相关状态，随后通知主窗口。不会再次读取资产来完成状态切换。常规保存、旧 JSON 工程和训练代码未改。

## 真实动作与结果

Debian 13 x86-64、GCC 14.2、Qt 6.8.2。两组使用同一个新增 [Qt 操作测试](../../native/tests/ProjectPortabilityUiTests.cpp) 对象。由真实主窗口的打开动作载入移动后的合成工程，保留一个已保存版本。通过文档接口加第二层，平移至 `(7,-2,4)`。通过版本历史动作选择同一个快照，操作实际 Qt 表格、按钮和错误对话框。工作副本中先暂存原清单，在原名称创建空目录，稳定触发写入失败，再原字节恢复清单。这是临时工程上的路径占用，未模拟磁盘故障或更改权限。

| 写入失败后 | RC117 | RC125 |
|---|---:|---:|
| 操作测试退出码 | 1 | 0 |
| 活动图层及场景与操作前一致 | 否，2 层变 1 层 | 是，保留 2 层 |
| 文档变更信号 / 网格变更信号 | 1 / 1 | 0 / 0 |
| 仍有未保存修改 / 修改标志切换次数 | 是 / 0 | 是 / 0 |
| 历史条数 | 3 → 4 | 3 → 3 |
| 已发布包、暂存清单、指定快照和两个 PLY 逐字节一致 | 是 | 是 |

两版都正确处理取消、暂缺工作 PLY 两项对照。RC125 还验证两次失败均显示错误、上次保存目录设置不变、编辑历史列表不变，撤销游标为 0 → 0，仅覆盖空栈。归还原清单，再次选择同一版本成功，文档与网格各通知一次。随后用真实“另存为”动作写新包，以 `WorkspaceDocument::load` 重开核对活动层、零平移和原 PLY 字节。原包保持不变。RC117 因断言失败未继续重试。

[常规工程包回归](../../native/tests/PortableProjectTests.cpp) 另覆盖原本已保存的工程。扩展 `emptyProjectAndZeroVertexHistory` 后，RC117 在失败后把一层零顶点模型替换成了空场景，该项 0/1。RC125 在失败时保持一层和未修改状态，变更与修改标志信号均为 0，正常重试各 1 次。候选使用原测试及扩展后的测试各跑同一组 9 个方法、15 个数据用例，均为 **15/15**，无失败或跳过。Qt 计入初始化与清理时每次为 17/17，不合并重复计数。包含历史 PLY 身份、旧 JSON、搬移、删点、中断副本和缺失来源。三语静态检查通过，2,978 条界面消息，3,116 项目录。

## 复跑

项目已具备 Linux 原生依赖时，在独立测试构建目录按[现有 CMake 测试入口](../../native/tests/ProjectPortabilityUi.cmake)构建。以下为复跑示例。新选项仅用于测试可执行文件。

```sh
cmake -S native -B build-history -G Ninja -DBUILD_TESTING=ON \
  -DCMAKE_PROJECT_GaussianSceneWorkbenchNative_INCLUDE="$PWD/native/tests/ProjectPortabilityUi.cmake"
cmake --build build-history --target GaussianSceneWorkbench gsw_project_package_tests
QT_QPA_PLATFORM=offscreen build-history/gsw_project_portability_probe --snapshot-transaction
build-history/gsw_project_package_tests historySelectionChecksOnlyLocalPlyPresence unpackagedLayerTakesPriorityOverMissingWorkingPly unavailableHistoryModelPreservesEdits snapshotPlyAfterSaveAs snapshotPlyLegacyJson interruptedWorkingCopy emptyProjectAndZeroVertexHistory moveAndReopenWithoutSources movedCropAndRejectedChangedSourcePreserveOriginalArchive
```

本次使用已验证的 RC117 原生树及现有 CMake 编译、Ninja 链接参数，在隔离目录重新编译变更单元、重链测试程序。界面测试按上述入口用测试源替换启动单元，链接真实主窗口对象，主窗口不展示，使用 Qt 离屏对话框和隔离的测试设置。原桌面程序未替换或完整重建。Qt 明示该平台不支持 QOpenGLWidget，本项不依赖渲染。未测非空撤销栈、实际断电、全套 CTest、Windows 原生对话框、硬件 GPU 或真实用户工程。未发布或安装。
