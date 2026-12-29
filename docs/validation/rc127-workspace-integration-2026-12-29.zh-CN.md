# RC127 · 卸载与版本恢复连续失败时保留当前工程

**对使用单文件工程的影响**　如果要保留的图层缺少删点记录，卸载会明确报错。若恢复快照时工作清单无法提交，当前编辑与版本历史保持原样。请保全工程包和恢复目录，核实缺失记录并从完整备份恢复后再试。成功恢复会替换当前编辑，请先把想保留的修改另存到新文件。此修复不会补造删点记录或找回此前丢失的编辑。

[RC123 卸载失败对照](rc123-project-workflow-2026-12-29.zh-CN.md) · [RC125 清单写入失败对照](rc125-workspace-transaction-2026-12-29.zh-CN.md) · [本次编译、测试和摘要](rc127-workspace-integration-2026-12-29.json)

## 合并与校验

从 [RC117](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3c22499babd10c51853d40f00e11687f2e135590) 的两个直接后继合并，依次为 [RC123](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/369ca1c57b7b1ecd62be0f7d3f679918e77ecf3a)、[RC125](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b0916a0cec413f2c8859f6dc845ec7d1a808ad20)。原生子树为 `99a5f5b76c6520a6f2196a034b10d8ecc4afd266`。RC121、RC124 和 RC126 均未引入。

- [文档](../../native/src/WorkspaceDocument.cpp)在 `removeSceneObjects` 内核验全部保留图层。失败即传回错误，原集合、修改标记和信号保持不变。[主窗口](../../native/src/MainWindow.cpp)仅在成功后才记入卸载成功日志。
- `restorePackageSnapshot` 沿用工作区、PLY、快照身份、删点、站点与格式检查。暂存文档共享现有会话锁，清单写入成功后才接收准备好的状态。失败和成功重试后都实测了同一会话的第二次加锁，均收到“正在另一个窗口中使用”的明确拒绝。
- 对照基线逐个核对 1,047 个原生文件与 25 个配套输入。最终原生差异只有四个产品及内置测试文件、两个测试源。原两项产品修复原样组合，新增部分只在[测试入口](../../native/tests/ProjectPortabilityUiTests.cpp)。

## 本次实测

Linux x86-64、Debian 13、Qt 6.8.2、GCC 14.2。首次配置找不到中文 Qt 翻译文件，显式指定已有中日文资源后通过。全新构建目录完成主程序和 4 个测试目标的编译链接。Ninja 新旧依赖表均列出 47 个依赖 `WorkspaceDocument.h` 的对象，桌面程序 35 个，四个测试目标各 3 个。本轮编译日志逐个确认 47/47，包括 [SourceCropSmoke.cpp](../../native/src/SourceCropSmoke.cpp) 和自动生成的 moc 调用方。构建用时 317 秒，记录 246 条编译警告，以缺省成员初始化和缩进警告为主。主程序 SHA-256 为 `fb1321ed3cafb594b1ace581cc690f4186b1f06352ca03494c1942d1a0d42a74`。

| 验收入口 | 实际结果 |
| --- | --- |
| 新主程序，工程树卸载，中文、英文、日文 | 3/3。缺记录时每次 1 个错误、0 次变更，无卸载成功日志。恢复记录后正常卸载、另存和重开 |
| Qt 操作测试，原快照场景与连续场景 | 2/2。实际打开、卸载确认、选择快照、错误对话框和另存动作，最后经文档接口重开 |
| CTest，4/190 个注册目标 | 4/4。排除初始化、清理后，工程文档 89 通过、2 跳过，生成历史 37、场景格式 10、工程包 27 通过。合计 163 通过、0 失败、2 跳过，未提供真实网格和实测坐标样本 |
| 三语静态检查 | 2,978 条界面消息、3,116 项翻译目录，完整 |

**连续场景**　在移动过的四点合成工程内保留首层删点位 1，加入未保存的第二层并平移至 `(7,-2,4)`。暂移首层删点记录后，请求卸载第二层，核对错误指向首层。归还原记录，在同一窗口验证取消、工作 PLY 暂缺和清单路径被空目录占用。三次拒绝及取消后，活动层、两层场景、未保存标记、上次保存目录、原包和输入均保持，历史 3 → 3，文档、网格和修改标记变更信号各 0。还原工作清单后重试，文档及网格各通知 1 次。另存并重开后首层 ID、原 PLY、删点位和记录字节全部一致。

## 复跑要点

以下命令适用于已具备项目依赖、已配置 Qt 库与插件的隔离 Linux 测试目录。配置时使用 Ninja、`BUILD_TESTING=ON` 和已有 SDK。专用测试构建另加 `-DCMAKE_PROJECT_GaussianSceneWorkbenchNative_INCLUDE="$PWD/native/tests/ProjectPortabilityUi.cmake"`。本次按该配置编译测试入口，核对编译参数和链接清单后复用新主程序的其余 144 个对象。工程文档测试用独立子进程搜索路径提供已核对的 plyfile 1.0.3。

```sh
cmake --build build --parallel 5 --target GaussianSceneWorkbench gsw_native_tests gsw_project_package_tests gsw_generation_history_tests gsw_workspace_scene_format_tests
ctest --test-dir build -V -j1 --timeout 130 -R '^(workspace_document|native_portable_project|workspace_scene_format|generation_history)$'
export QT_QPA_PLATFORM=offscreen QT_OPENGL=desktop LIBGL_ALWAYS_SOFTWARE=1
for lang in zh_CN en_US ja_JP
do
  "build/Gaussian Scene Workbench" --smoke-test-project-tree-selection --language "$lang" --theme light
done
probe-plan/gsw_project_portability_probe --snapshot-transaction
probe-plan/gsw_project_portability_probe --workspace-sequence
```

主程序中文参数取自注册项 107，切换两次语言直接执行，均使用 Qt 离屏插件，单列于 CTest 之外。每轮主程序有 11 条上下文创建失败记录，专用测试也明确报告不支持 QOpenGLWidget。连续场景中可选择模型、移动和撤销均不可用，编辑栈为空，游标 0 → 0。未制造渲染就绪状态，非空撤销栈仍待有效图形环境验证。未验证 Windows、真实 GPU、完整可见界面、真实数据或训练，未发布、安装。
