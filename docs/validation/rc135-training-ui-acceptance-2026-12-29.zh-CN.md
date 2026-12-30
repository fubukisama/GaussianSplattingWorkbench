# RC135 · 初始化诊断与报告另存验收

**建议用本提交作为下一轮桌面验收源码。** RC130 仍可作为对照。此次在独立 Linux 环境从固定 RC133 完整构建，随后修复一个实测的报告另存问题，重新链接主程序并复验。未发布、未安装。[核对清单和原始数值](./rc135-training-ui-acceptance-2026-12-29.json)

[RC130 工程与数据](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/337cddf2795a4b793a6f5712634675c8078d00fc) → [RC132 只读诊断](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fe82c350212505cc58e0d82ee6dfb4ab9f05a8be) → [RC133 逐图检查](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e619ee9598d8e9f87f8a03d0f8c4782487a12e1e) → 本提交。沿用原生数据处理和工程改动。未合入 RC121、RC126、RC128。另附 [RC129](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e65105226a76844651dcc46625a7e075adbda75b/docs/validation/rc129-pump-2026-12-29.zh-CN.md) 和 [RC131](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/45259bd6aef301fe5e427a099ccd848e8efdecf1/docs/validation/rc131-pump-a/README.zh-CN.md) 只读链接，两项均不计入本轮测试。

## 给使用者

在初始化窗口选择 3DGS 或 2DGS，点击“检查范围与可见性”。按相对图名、点中心投影说明和原始计数定位失败视图。检查动作成功只说明报告已生成。只有几何状态为 `ready` 且符合现有界面条件时才启用创建版本。相机 Z 的 0.2 门槛使用训练坐标单位，并保留 float32 舍入余量。未确认真实表面、掩码、颜色来源或训练就绪。详见[逐图说明](rc133-initialization-ui-report-2026-12-29.zh-CN.md)和[只读 CLI](rc132-init-diagnostics-2026-12-29.zh-CN.md)。

另存时请选择新文件。报告可能含训练图像相对路径，分享前请核对。接近 16 MiB 时，worker 可按原约定省略可选图名和说明，所有逐视图统计仍保留。若 Qt 缩进后太大，现会尝试以紧凑 JSON 保存相同内容。原有文件仍受保护。

## 复现与修复

六个合成初始点，两个训练视图、一个保留测试视图。只改变合法来源记录的长度，使 worker 输出接近 16,777,216 字节。实际载入请求、点击检查、启动原 worker，使用[对话框另存函数](../../native/src/InitializationDialog.cpp#L400)尝试已有和全新路径。未改动原始输入、点摘要、投影或准入标准。

| 输入 | worker 报告字节 | Qt 缩进字节 | RC132 对话框 | RC133 对话框 | RC135 另存字节 |
| --- | ---: | ---: | --- | --- | ---: |
| 常规 | 10,506 | 14,655 | 成功 | 成功 | 14,655 |
| 带逐图说明 | 16,777,215 | 16,929,739 | 失败 | 成功 | 16,607,450 |
| 为守住上限省略 255 字节说明 | 16,777,215 | 16,929,695 | 失败 | **失败** | **16,607,511** |
| 核心内容 16,777,218 字节 | 无输出 | — | 拒绝 | 拒绝 | 无输出 |

三版均使用同一 RC133 worker。按“已接收且可压到上限内的完整报告应能另存，超限应拒绝”的固定标准，依次为 2/4、3/4、4/4，脚本退出 1、1、0。失败项的对话框已启用保存，调用却返回 false，探针退出 4。超限项 worker 退出 2，不发布报告，创建和保存均禁用。每项均检查已有目标原字节不变。成功后回读 JSON 与 worker 结果比较，并再次尝试同名保存，未覆盖。

唯一生产改动是移除尝试紧凑编码时对 `training_view_diagnostics` 存在性的要求。仍先试缩进格式，`writeNew` 仍检查实际大小和新文件条件。worker、原始计数、报告版本、版本归档、18 个锁定来源和训练逻辑均未修改。

## 构建与回归

| 核对项 | 固定 RC133 | RC135 |
| --- | --- | --- |
| native 树 | `66bf85818fa6f5de1922eb6f31af9a3573f31768` | `557fc1fc7e0853ac6d0792a35f87f3ec2597efa9` |
| Linux 主程序 SHA-256 | `4912cab4bfc8503f1cc5a4a25e25ee820ce7df8203cf2c98fa87d51aac58ec7a` | `39f07764bfdf2e0050b650889da5ff8bfcadde25e23821997869cc619c8d0482` |
| CMake / Ninja | 全新目录，主程序和 7 个测试目标，236 秒，247 条警告 | 两个目标的对话框对象、翻译资源和重链，12 秒 |
| 正式 CTest | 7/7 | 同一选择 7/7 |
| 新旧组件交叉验证 | RC132/133 两版界面 × 两版 worker × 2 后端 × 通过与拒绝两组，16/16 | 仅重测新界面与两版 worker，8/8 |
| 主程序裁剪及原生导出 | 裁剪 20/20，导出 13/13 及关联 15/15，三种编码串联 3/3 | 相同结果，裁剪和串联回执逐字节相同 |

- 重新计算 1,050 个原生文件的 Git 树并验证 26 个辅助文件。21 个 Debian 包逐个比对 RC96 存档 SHA-256，其中 3 个来自已有副本。另核对 28 项 SDK 记录。按 RC86 固定 SHA-512 验证官方 libE57Format 3.5.0 源包，本次静态库 SHA-256 与以前的构建不同，其余 12 项头文件及 CMake 配置摘要相同。E57 合成字段测试通过。未宣称构建可逐字节复现。构建用时只记录过程。
- 190 项注册中选取翻译目录、初始化对话框、E57 字段、工作区文档、历史、场景格式、便携工程共 7 项，183 项未整组选测。两轮各有 66 条初始化对话框通过记录。工程相关四组每轮扣除初始化和清理后 163 项通过，缺真实网格和坐标样本各跳过 1 项。三语检查含 2,987 条界面消息和 3,125 项目录。
- 真实 worker 与 CLI 的 9 项 Python 测试通过。两版 worker 在 3DGS 和 2DGS 上均保留旧报告字段，四份检查报告移除新增说明并按原格式编码后字节一致。四次无效版本创建均拒绝、无输出。两后端各自的正常版本目录 12/12 文件与对应旧版相同。Python 源码未再改动。三语切换没有重启检查，缺范围、取消、同配置重试通过，原有 25 和 19 个文件的摘要均未改变。
- 使用真实主程序 `--crop-point-cloud`，与 [RC130](rc130-cumulative-2026-12-29.zh-CN.md) 对比 20 个退出码及三种编码的点 ID、字段、几何和文件摘要。沿用未修改裁剪 worker 的本轮两次取消、失败及重试结果。RC130 联合样例的 5 → 4 点输入和驱动摘要一致，未再运行整段主窗口卸载或撤销操作。
- 通过 Qt 离屏组件、真实进程及导出接口复验，未驱动系统原生文件选择器或完整主窗口。未验证 Windows、硬件 GPU、真实照片、训练、扫描仪、断电或磁盘故障。保留 RC130 记录中的历史失败和跳过，特别是 RC119 多模型导出 0/3、RC34 20/23、符号链接路径保存 0/2、未优化网格超时和图形上下文未验。实际部署前沿用 RC130 的双机备份、独立构建、应用身份及回滚清单，另验两个近上限报告、旧文件保护和三语显示。

## 复验入口

使用隔离的临时 HOME 和已有可信依赖。按 [RC96](rc96-rc94-build-and-cli-2026-12-28.json) 的 CMake 配置，以本提交为源，启用 BUILD_TESTING 和 CMAKE_EXPORT_COMPILE_COMMANDS。目标、依赖摘要与选测名称见[机器记录](./rc135-training-ui-acceptance-2026-12-29.json)。只使用合成输入。

[边界探针](rc135-report-limits-2026-12-29.cpp) 单独构建。在 `compile_commands.json` 中沿用 `gsw_initialization_dialog_ui_tests` 的 `InitializationDialogUiTests.cpp` 编译参数，把输入换成探针，输出改为独立对象。在 `ninja -t commands gsw_initialization_dialog_ui_tests` 对应链接命令里，仅用新对象替换测试入口对象，另存程序并去掉原目标专用的链接依赖记录参数。保留所有生产对象、moc 和翻译资源。以 PROBE 指向该程序，在源码根运行[合成驱动](rc135-report-limits-2026-12-29.py)。

```sh
QT_QPA_PLATFORM=offscreen python3 -I -B docs/validation/rc135-report-limits-2026-12-29.py "$PROBE"
python3 -B -m unittest -v scripts.test_initialization_view_report scripts.test_check_training_initialization
```

跨版本复验沿用 RC133 的合成输入、三语探针及判据。边界探针在三次对照中使用同一测试对象，旧版对话框对象来自已验的 RC132 离屏构建。
