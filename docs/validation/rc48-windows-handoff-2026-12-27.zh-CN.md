# RC48 源码交接与 Windows 验收清单

2026-12-27 · 简体中文 · [日本語](rc48-windows-handoff-2026-12-27.ja.md)

**状态为待验收。** 本次仅核对公开源码、清单和既有记录。RC48 的 Windows 干净构建、运行、打包、安装与回退均未验证。本页不提供安装包。下列各阶段需分别取得正常授权，本页不授权执行、下载或更改机器。

## 1　先确认验收对象

- [ ] [固定提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bec24667a92107fa0fdb691f66d7b4a5e6656959) `bec24667a92107fa0fdb691f66d7b4a5e6656959`
- [ ] [Git 源码树](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/bec24667a92107fa0fdb691f66d7b4a5e6656959) `8d27e6a10028137226836d7f3861d12e6229c57f`

分支 `cloud/gsw-rc48-20261227` 仅作定位。RC48 相对 RC47 只改四份 README。不要把本清单的文档提交、进度索引或独立候选当成构建输入。提交或树不符时停止，重新确认验收范围。

[项目版本](../../native/CMakeLists.txt#L1-L19)为 `0.3.9`，[清单](../../native/build_manifest.json)为 `0.3.9-native-preview`，日期 `2026-10-29`。[旧预览入口](../../README.zh-CN.md)指向 `f4b5886`，[构建脚本](../../scripts/build_native.ps1#L1-L17)的默认包目录名还含 `0.3.1`。这些标签都无法唯一识别 RC48。

## 2　授权前核对依赖，批准后记录实值

- [ ] **工具链。** [工程声明](../../native/CMakeLists.txt#L1-L36)要求 CMake ≥ 3.24、C++20 和 Python 3 解释器。[Windows 工作流](../../.github/workflows/native-windows.yml#L398-L440)采用 Windows Server 2022、MSVC 2022 x64、Qt 6.8.3（`win64_msvc2022_64`）和 Python 3.12。[运行库说明](../WINDOWS_NATIVE_RUNTIME.md)记录的 3.12.14 是一个参考环境。补录实际 Windows SDK、编译器、CMake、CTest、Python 补丁版本与来源。
- [ ] **开发包。** Qt ≥ 6.8，含 Concurrent、Core、Gui、Widgets、OpenGL、OpenGLWidgets、Svg、LinguistTools、基础翻译及测试用 [Test](../../native/CMakeLists.txt#L1262)。[编解码依赖](../../native/CMakeLists.txt#L111-L117)为 zlib、zstd、libE57Format 3.x（≥ 3.2）及 Xerces-C。[Windows 配置](../../.github/workflows/native-windows.yml#L498-L525)使用 `x64-windows-static-md`。按[构建说明](../../native/README.md#local-windows-build)核对一致的 MSVC 工具集。记录 vcpkg 实际修订和端口版本，不能从 triplet 推断版本。
- [ ] **测试环境。** [检查依赖](../../scripts/requirements-native-checks.txt)中 NumPy ≥ 1.24、plyfile ≥ 1.0、Pillow ≥ 9.5、trimesh ≥ 4.0 是下限。moderngl 5.13.0、glcontext 3.1.0 固定版本。[配置检查](../../native/CMakeLists.txt#L755-L764)使用 CMake 选中的 Python 导入 NumPy 和 Pillow。另记 [LAS 对照](../../native/tests/las/requirements.txt)的 laspy 2.6.1、lazrs 0.7.0。保存解析后的版本与来源摘要。3DGS、2DGS 和外部重建环境另计，不在本轮启动。

## 3　干净构建和数据保护

- [ ] 使用经批准的隔离环境、干净源码和全新空输出目录，核对可用空间及无旧缓存、对象文件或旧包。遇到已有目录或权限问题即停。[本地脚本](../../scripts/build_native.ps1#L640-L669)可能重建缓存，且会[替换同名包目录](../../scripts/build_native.ps1#L721-L733)。它还会[调用测试](../../scripts/build_native.ps1#L695-L712)，不能作为只读预检。
- [ ] 记录生成器、架构、配置、优化标志、依赖版本和 `GSW_RELEASE_DATE`。Windows 工作流的 VS 2022 x64 [Release](../../scripts/trace_native_ci_build.ps1#L1-L9) 与本地脚本默认的 Ninja / RelWithDebInfo 分开记。保持 `BUILD_TESTING=ON`，核对[主目标](../../native/CMakeLists.txt#L161) `GaussianSceneWorkbench`。分别记录配置、编译、链接、测试发现及执行。零测试、跳过、超时或仅构建主目标均不能判为全套通过。
- [ ] 先用合成工程，试验失败不得影响现有安装。另获本机交接许可后，由使用者确认未保存编辑已妥善保存、后台写入已停止。独立备份[工程](../PORTABLE_PROJECTS.md)、设置、原始模型和照片、标定、报告、历史与检查点。旧 `.gsw.json` 和同名 `.files` 成对保留。按摘要从备份副本复核恢复，原件不作测试输出。[硬链接](../../native/README.md#photo-backups-and-test-splits)会共享内容。运行进程和本机训练环境不随工程打包。

## 4　用历史结果确定复验重点

仅有下列版本的既有证据，不能转记为 RC48 成绩。另获测试授权后，用同一候选二进制和冻结的合成输入逐项记录。

- [ ] [RC26](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) 的 [Linux 预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a/docs/validation/rc26-clean-rebuild-2026-12-26.md)先因缺 CMake、Qt 开发组件和 E57Format 受阻。[后续独立复建](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a/docs/validation/rc26-linux-build-2026-12-26.md)完成主程序编译链接，Release 实际覆盖为 `-O0 -DNDEBUG`。原版照片审查 8/12，另一个仅替换测试对象的程序为 12/12。LAS/LAZ 两轮需干预。分别保留原始与复测结论。
- [ ] [RC34](rc34-2026-12-27.zh-CN.md) 为 Linux 增量验证，14 个应用入口共 **20/23**。历史 #126 未优化组完整显示 11,216 ms，超过 [10,000 ms 门槛](../../native/CMakeLists.txt#L1676-L1683)。[完整显示](../../native/src/MeshRenderingSmokeTest.cpp#L506-L515)与 CTest 进程超时 60 秒分别记录。历史 #56 默认保存直接路径 3/3，祖先目录含符号链接时 **0/2**。用既有获准夹具核对旧工程保护、提示和退出码，缺条件记未测。
- [ ] [RC35](rc35-2026-12-27.zh-CN.md) 的 Linux 进程监督共 44 项，29 项通过、0 项失败、15 项 Windows 专用测试跳过。按 [process_supervisor](../../native/CMakeLists.txt#L2082) 核对进程树、持久身份、批任务控制。用模拟任务检查分块多字节日志、取消、末条为 `done` 后非零退出，确认无误报成功、无旧成果覆盖。用合成未保存工程另验关闭和恢复。
- [ ] **Linux CPU 合成对照。** [RC44](rc44-2026-12-27.zh-CN.md) 照片准备重读 17/17。[RC45](rc45-2026-12-27.zh-CN.md) 几何报告原字段 9/9 一致，新增分侧抽样信息另核。[RC46](rc46-2026-12-27.zh-CN.md) 正常回执 36/36、拒绝覆盖回执 12/12，CP932 仅为管道模拟。[RC47](rc47-2026-12-27.zh-CN.md) 统计对照 16/16，报告和距离归档各 6/6 一致。复核输入哈希、单位、顺序、缺测分母、三语与中日文路径。复查 18 份训练来源的指纹，保留锁定检查点约束。
- [ ] [早期 Windows 审阅](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a157012f541a52be383e1ece8f83819955c9d8c9/docs/validation/rc26-windows-review-2026-12-26.zh-CN.md)仅为静态检查。[双机计划](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cdf3aefe0e500e174692b5c2eccfb52739633c70/docs/WINDOWS_ACCEPTANCE.zh-CN.md)和[核对器](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cdf3aefe0e500e174692b5c2eccfb52739633c70/scripts/check_windows_acceptance.py)只登记 RC24–26，RC48 树中未收录该核对器。后续须另行审批 RC48 专用计划与独立工程，继承适用检查、补齐版本差异，逐机核对程序与输入摘要。旧计划的 115 项/机不能直接套用。窗口、渲染、硬件 GPU、真实训练与物理精度仍未验证。

## 5　交接记录和放行条件

- [ ] 将构建记录与包内 `bin/Gaussian Scene Workbench.exe` 的 SHA-256、[对应源码清单 `source-manifest.json`](../NATIVE_SOURCE_DISTRIBUTION.md)及[逐文件摘要](../../scripts/write_native_source_manifest.ps1#L20-L35)关联。另记整包、启动器、Setup 摘要，按适用策略核验签名与信任状态。缺少证据或摘要不符时暂停交接。
- [ ] [托管安装](../NATIVE_UPDATES.md)核对稳定启动器、`current.json`、实际 EXE 和可回退版本。[固定目录 Setup](../WINDOWS_INSTALLER.md)核对其专用目录及直达 EXE 的入口。记录各自的桌面、开始菜单及已有固定入口。安装、切换、回退和[公开发布](../NATIVE_CI.md)分别审批。公开发布须核对同一 `main` 提交的 Native Windows、Native Security、Windows Installer 和 Native Auto Update 全套结果，保留签名与完整性要求。

按设备和配置分组，逐项选择一种状态。四种状态的计数之和须等于计划总数。复验另记，保留首轮结果。内部证据只用代号引用，公开记录排除个人路径、凭据和用户数据。

```text
批次 | UTC | 授权范围 | 提交 | 树 | 设备代号与系统版本 | 工具链与依赖清单摘要 | 配置和标志
检查项 | 输入及计划摘要 | EXE 与包摘要（SHA-256） | 预期 | 实际与退出码 | 通过/失败/跳过/未测 | 证据代号
汇总 | 计划总数 | 通过 | 失败 | 跳过 | 未测 | 阻塞原因 | 备份恢复结果 | 回退版本 | 放行决定
```
