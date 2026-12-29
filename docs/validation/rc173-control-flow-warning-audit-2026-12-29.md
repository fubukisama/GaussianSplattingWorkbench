# RC173 · LAS/LAZ 读写的控制范围

[RC172 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/c11b2568cd70425edb7bd96591887a3119b4c6f9) · [原构建记录](rc172-final-clean-cpu-candidate-2026-12-29.json) · [逐处语义、行列、对象和输出摘要](rc173-control-flow-warning-audit-2026-12-29.json) · [原生探针](rc173-control-flow-warning-audit-2026-12-29.cpp) · [子进程复核](rc173-control-flow-warning-audit-2026-12-29.py)

**未复现运行时错误。** 两处返回语句紧跟可选错误提示，后续维护容易把返回也放进内层条件。只给提示赋值加花括号并分行，条件、返回值、消息和调用次序不变。

- [导入接纳](../../native/src/WorkspaceDocument.cpp#L1830) 遇到无效元数据或点数不符总是拒绝。仅当调用者提供空的错误字符串时补写提示。没有错误指针、已有提示也照常拒绝，保留当前图层。
- [导出](../../native/src/LasModelExport.cpp#L91) 仅在属性无法按要求解码时改写提示。无论是否改写，回调都返回几何读取器的结果。

## RC172 日志清点

核对原始构建日志 SHA-256 `e08beea5b1dcb4e0bf691d51eb88d4ffb029230dd5845d76f9a55ad9b9a5db09`。247 条警告中有 37 条 `-Wmisleading-indentation`，涉及 36 处。全部来自应用目标的 `native/src`。下表用改动前行号，JSON 的 `sites` 给出 GCC 标出的条件或循环位置、后续独立语句位置和实际包含它的编译单元。

| 范围 | 条数 | 位置数 | RC172 文件及行 |
| --- | ---: | ---: | --- |
| 数据接纳与写出 | 4 | 4 | GaussianGlb.cpp 387、392 · LasModelExport.cpp 92 · WorkspaceDocument.cpp 1831 |
| 现有任务与批次界面 | 12 | 12 | ExistingTrainingDialog.cpp 63、204、210、256 · MainWindow.cpp 4837 · TrainingBatchDialog.cpp 221、268、281、346、357、373、426 |
| 预览及设置 | 2 | 2 | InitializationPreview.cpp 121 · NativeUpdateUi.cpp 294 |
| 内置冒烟检查 | 19 | 18 | CoordinateSceneSmokeTest.cpp 1095 · E57StationSmokeTest.cpp 63、92、126 · LasPointSmokeTest.cpp 38、86 · MultiModelExportSmokeTest.cpp 143、240、251 · PointColorQa.h 9 · ReconstructionReviewSmokeTest.cpp 379、1725、1847 · SourceCropSmoke.cpp 57、137 · TextPointSmokeTest.cpp 64、167、168 |

`PointColorQa.h` 第 9 行由 LAS 和文本冒烟检查各报告一次。按出现次数为 29 个 if、6 个 for、1 个 while 和 1 个 else。其余 34 处仅核查源码。典型情况包括 GLB 写入成功才推进计数、批次循环结束后只刷新一次、测试生成多条合法记录后再追加一条错误记录。未触碰这些逻辑、第三方库、评估器、18 个训练源文件或默认选项。

## 定向实测

Linux x86-64，GCC 14.2.0，Qt 6.8.2，LASzip 3.5.1。沿用 RC172 的 CMake 编译命令和原警告参数，在同一个隔离路径先编原版再编修订版。对应用及 `gsw_native_tests` 分别重编这两个单元，其余对象沿用 RC172，按原 Ninja 顺序增量重链。

| 检查 | 结果 |
| --- | --- |
| 两个应用编译单元 | 缩进警告 2 → 0。成员初始化警告 42 → 42。未重新统计全工程 |
| 编译与链接 | 4/4 对象与原版字节相同。重链主程序及 Qt 测试程序均与 RC172 逐字节相同 |
| 三点合成 PLY，经真实 `exportModelFile`、`lidar::importCloud`、`adoptLasPointCloud` | 修订前后均通过 LAS、LAZ 两种格式。包含有效零强度、65535、末点缺测拒绝、取消保留目标、原路径重试、点数不符的三种错误指针状态、成功接纳只通知一次。探针输出逐字节相同 |
| Qt 直接选测 `mixedE57StationRoundTrip` | 1 个测试函数通过，加初始化和清理共 3 项，无跳过。含 LAS 颜色、缺测及保护既有目标检查 |
| 主程序内部 LAS 导入事务 | 两种格式各预置取消一次，退出 2 且未留下工作 PLY 或原件副本。各用新事务重试退出 0，三点、强度范围及文件摘要匹配。此项覆盖内部工作进程，未操作界面 |

主程序 ELF SHA-256 为 `5b9747569ec2bb375a8e63fa0d2899a433dd90a14d2e4549fa6cb2a1f7b838cd`。原生树为 `6771e119fc5f3de233898f3eeb094e506450cff9`。本次未重新跑整组 CTest，未验证 Windows、可见界面、GPU、训练、真实测量或安装。字节等价结论限于上述构建。

## 复核方式

在相同 CMake 配置下，用 `gsw_native_tests` 中 `WorkspaceDocumentTests.cpp` 的编译命令单独编译相邻的同名 `.cpp` 探针，使用独立输出文件。复制该目标的链接命令，仅替换测试主对象并另存可执行文件和链接依赖清单。运行探针，成功时分别输出 LAS、LAZ 目标及工作 PLY 的 SHA-256。原 Qt 测试和内部事务可在已配置的隔离环境中按下列方式复测。Python 使用已有 laspy 2.6.1、lazrs 0.7.0 与 NumPy。

```sh
"$BUILD/gsw_native_tests" mixedE57StationRoundTrip
"$PYTHON" -I -B docs/validation/rc173-control-flow-warning-audit-2026-12-29.py "$BUILD/Gaussian Scene Workbench"
```

**日本語**　LAS/LAZ の診断文を設定する条件と、処理結果を返す位置を明示しました。点数が合わない場合は常に受け入れを拒否します。合成データによる Linux の確認で、再リンクした実行ファイルは RC172 と同一でした。

**English** · The two LAS/LAZ edits make the return paths explicit. A count mismatch always refuses adoption. Export always propagates the visitor result. The relinked Linux application matched RC172 byte for byte. The other 34 locations received static review only.
