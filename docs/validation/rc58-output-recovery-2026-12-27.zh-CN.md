# 初始化版本与报告共用路径时保留重试机会

2026-12-27 · [RC58](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9736655993399207e55f4294e7f5fadb9e6e2c9b) · [命令用法](../GENERAL_RECONSTRUCTION.md)

[初始化命令](../../native/worker/initialization.py)的 `--operation create-version` 接受版本目录 `--output-directory` 和独立报告文件 `--report`。如果两处误填同一个尚不存在的路径，原版分别检查时都认为可用。版本目录先完成写入，随后报告因同名写入失败。命令返回 2，残留版本占用了目录名。现在在创建版本前使用已有的路径检查，发现两者指向同一位置就返回 2 和 `initialization_unsafe_output`。可以仅改正报告路径再试。

旧命令已经写出的版本仍会保留。遇到旧版本时请先核对目录内容，再选新的输出路径。此修改不自动删除或覆盖任何旧版本，也不保证两个独立输出能在任意磁盘故障下同时提交。

## 同一批合成请求的实测

Linux CPU，Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0。核对 12 个 RC58 Python 文件的 Git 对象标识后，使用 16 × 12 的合成图像、锁定相机和种子 0 的 16 点随机初始化请求，分别指定 3DGS、2DGS。两种请求均通过实际 CLI 子进程，未启动训练。下表每行分母为 2。

| 步骤 | RC58 原版 | 修复后 |
| --- | --- | --- |
| 报告父目录缺失 | 2/2 拒绝，未生成版本 | 2/2 相同 |
| 目标报告已存在 | 2/2 拒绝，原报告保留 | 2/2 相同 |
| 同一个新路径同时用作报告和版本目录 | 2/2 失败后仍可重读 16 点版本 | 2/2 提前拒绝，无新目录或文件 |
| 只改正报告路径并重试 | 0/2 成功，目录已被占用 | 2/2 成功，报告与重读版本的身份一致 |

各组源图像、清单和已有报告字节均未变。[回归测试](../../native/worker/test_initialization.py)另外验证了请求文件字节、正常新建和取消时不发布，3/3 个方法通过，0 跳过。没有改动后端初始化算法、训练来源指纹或检查点约束。

```sh
python3 -B -m unittest -v \
  native.worker.test_initialization.InitializationWorkerTests.test_report_conflict_leaves_version_name_available_for_retry \
  native.worker.test_initialization.InitializationWorkerTests.test_real_create_version_returns_an_admittable_identity_and_an_immutable_actual_report \
  native.worker.test_initialization.InitializationWorkerTests.test_real_pipe_cancel_returns_130_without_publishing_or_changing_source
```

[桌面对话框](../../native/src/InitializationDialog.cpp)通常将报告放在请求临时目录，并为版本单独生成目录名。本次只复现了 CLI 参数冲突。未验收完整应用、GUI、Windows、GPU、真实训练和安装。
