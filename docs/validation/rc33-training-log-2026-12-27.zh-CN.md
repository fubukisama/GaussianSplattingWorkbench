# RC33 任务状态与日志选区验证 · 2026-12-27

基线为 `fe580c10dfe2ae12e742875ecd9b7ceb5d6a22c1`，树为 `5e339b3b2e3accf5862d889028292fccc178c164`。这次检查在 Debian 13 云端使用 Qt 6.8.2、GCC 14、单线程低优先级编译和离屏控件。全部任务、工作目录、恢复记录和日志均为合成样本。

## 复现和修复

- [ProcessSupervisor](../../native/src/ProcessSupervisor.cpp) 在启动通知、启动失败输出和末条无换行记录的同步回调期间，底层进程可能还没启动或已退出。此时再次调用 `start()`，原版三种情形都接受了第二项任务。最严重的一例是第一项发出 `failed` 后以 0 退出，监控却把成功记给了第二项，随后又报告一次空任务名的成功。现在从受理到发出 `taskFinished` 之前保留当前任务，即使任务名为空也一样。暂停、停止仍检查实际进程。完成回调可正常启动下一项。
- 在 `taskLaunchRequested` 中同步调用 `shutdown()`，原版随后仍发出 `taskStarted`。现在返回启动通知后再次检查关闭状态，避免继续启动。Windows 分离进程路径也保留原有的所有权记录关闭流程，未在 Windows 实测。
- [任务详情](../../native/src/TaskDetailsDialog.cpp) 保留最近 524,288 个 UTF-16 码元。截断发生在 CR 和 LF 之间时，保留下来的 LF 仍占原换行的一格。原版把这格也从光标和锚点中扣掉，复制的选区会前移。修复只调整显示位置换算，原文、导出和跟随行为不变。

## 定向验证

| 入口 | RC33 原版 | 修复后 |
| --- | --- | --- |
| `gsw_process_supervisor_tests` | 25 通过，0 失败，15 跳过 | 29 通过，0 失败，15 跳过 |
| 新增的三个重入样本和一个启动中关闭样本 | 4 个都失败 | 4 个都通过，已计入上行 |
| `gsw_task_record_tests` | 10 通过，0 失败 | 10 通过，0 失败 |
| 实际 `TaskDetailsDialog` 选区、显示和导出探针 | 5/9 通过，4 次选区前移 | 9/9 通过 |
| 三语任务详情测试片段 | 未运行 | 中、英、日各 8/8 |

QtTest 的汇总包含初始化和清理。15 项跳过覆盖 Windows 进程树、持久进程身份和批处理控制。保留全部原有断言。新用例和原有串行衔接用例另跑三轮，每轮 5 个测试样本均通过。三语片段从 [TaskActionsSmokeTest](../../native/src/TaskActionsSmokeTest.cpp) 提取日志边界部分，使用实际翻译资源和对话框，外层为普通 QWidget。该源文件单独通过 C++ 语法检查。`scripts/native_i18n.py` 校验 2,957 条界面消息和 3,095 条目录记录。

复现自动化断言时，使用仓库已有的 `gsw_process_output_fixture`、[监控测试](../../native/tests/ProcessSupervisorTests.cpp) 和任务记录测试目标。已构建环境可执行以下命令。完整桌面测试入口为 `GaussianSceneWorkbench --smoke-test-task-actions --language zh_CN`，另有 `en_US` 和 `ja_JP` 两种语言，本轮未启动完整主窗口。

```sh
gsw_process_supervisor_tests pendingAttemptRejectsReentrantLaunch shutdownDuringLaunchDoesNotStartWorker aChainedTaskStartsWithFreshState
gsw_process_supervisor_tests
gsw_task_record_tests
python3 -B scripts/native_i18n.py
```

要复现额外选区样本，先写入 `abc\r\n模型😀仮`，用多行文本补到上限，最后一个字符为 CR。关闭跟随，正向、反向各选中一次 `模型😀仮`。分别追加 `tail`、`tails`、`\nEND`、`\nEN`，每次重建初始记录。再开跟随追加 `tail` 并检查光标位于末尾。每次都比对保留原文、规范化显示和新文件的 UTF-8 导出。

## 有限的端到端样本

额外的本地探针将真实 `QProcess` 监控的 `outputReady` 同步接入 `TaskRecord::appendLog` 和实际离屏详情控件，并将收到的普通日志另写入临时文件作比对。5/5 个样本通过。正常完成返回 0 且成功。先发 `done` 再退出 7、响应取消后退出 130、无终态且末行无换行退出 23、由监控停止后退出 15 均未报成功。每次检查合成旧成果、配置和未保存工程的占位文件字节，并核对 `findLatestTrainingOutputScene` 的输出路径与旧恢复记录，均保持原值。

正常样本含 288 行，每行 2,048 个 UTF-16 码元，含中文、日文、emoji 和 CRLF。首行在 emoji 的 UTF-8 序列中间分块，11 条状态事件也分块，末条无换行。收到 288 次普通日志更新，临时比对文件 592,704 字节与预期一致，内存记录峰值 524,288 个码元。共享云端单次观察的墙钟时间为 236 毫秒，监控父进程 CPU 时间约 212 毫秒。5 毫秒定时器触发 14 次，最长间隔 56 毫秒，仍有短暂停顿。这些数据不能证明提速或长时间无卡顿。

本轮未运行 Windows、完整工程关闭及恢复流程、GPU 渲染、训练、重建或外部 CI。占位文件检查无法验证主窗口中真实的未保存编辑。没有修改训练公式、日志保留上限、恢复格式、输出定位、任务计划或检查策略。
