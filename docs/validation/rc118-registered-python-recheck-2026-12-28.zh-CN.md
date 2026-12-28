# RC118 · 照片导入的正式 CTest 复测

在 [RC117 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/3c22499babd10c51853d40f00e11687f2e135590)上，通过项目原有的 `Python3_EXECUTABLE` 选项指定已验证的虚拟环境，重新生成独立 CTest 注册。**仅执行第 2 项 `native_compute_import` 一次，1/1 通过，退出 0，内部用例 2/2 通过，未跳过。** CTest 总耗时 2.37 秒。没有直接运行测试模块或改动产品。

[复测数据与摘要](rc118-registered-python-recheck-2026-12-28.json) · [RC111 原始失败](rc111-pure-cpu-regression-2026-12-28.zh-CN.md) · [RC117 首轮清单](rc117-file-history-cpu-qa-2026-12-28.json)

## 结果如何解读

- RC111 的 5 个注册项中 4 项通过，CTest 退出 8。照片导入子进程会清空 `PYTHONPATH`，原解释器找不到 plyfile。以前使用虚拟环境直接复测模块 2/2。本次用 CMake 重新注册后，正式 CTest 也通过。累计首轮仍为 42 项中 41 通过、1 环境失败，190 项中还剩 148 项未整组选测。
- 两次解释器都为 Python 3.12.16，底层可执行文件相同。指定虚拟环境自身的解释器路径才会选择相应的包目录。该环境允许读取可信基础环境中的 NumPy 2.3.5 和 Pillow 13.0.0，plyfile 1.0.3 在虚拟环境内。未启用用户包目录，外层未设置 `PYTHONPATH`。不需要新增包。
- [照片导入用例](../../native/worker/test_native_compute_package.py#L83-L131)从两张 8 × 6 合成 PNG 启动正式 worker，确认首次导入成功、同名重复导入被拒，原图与已发布图片的 SHA-256 不变。[只读任务观察](../../native/worker/test_native_compute_package.py#L15-L82)检查合成运行记录仍为未核实、不可控制，文件内容及目录条目保持。源码根无可选的打包清单，未覆盖该条件分支。

## 注册与复核

[解释器发现](../../native/CMakeLists.txt#L36)和[原始注册](../../native/CMakeLists.txt#L756-L774)保持原样。首次配置退出 1，CMake 默认提示路径未找到 `qtbase_zh_CN.qm`，尚未运行测试。核实 SDK 中原有的两份翻译摘要，明确传入旧配置的 `GSW_QTBASE_zh_CN` 和 `GSW_QTBASE_ja` 路径后配置退出 0。未修改旧构建目录。

新旧 190 个注册名及顺序一致。对比 RC111 保存的 CTest 命令，选中项只有解释器路径不同，后续参数仍为 `-B -m unittest native.worker.test_native_compute_package`，源码工作目录和 120 秒超时一致。逐项核对 1,047 个原生文件、原生树、旧缓存、原始注册文件、RC111 报告及既有 ELF 摘要。未编译或启动主程序。

在已具备同等可信依赖的 Linux 环境复跑。使用固定源码根作为 `src`、现有虚拟环境的绝对路径作为 `venv`，并预先指定已核实的 SDK、编解码器前缀和 Xerces-C 库文件。不要把虚拟环境解释器链接解析成基础解释器。先检查显示的命令，再执行最后一行。

```bash
set -eu
q=$(mktemp -d)
mkdir "$q/home" "$q/tmp"
export HOME="$q/home" TMPDIR="$q/tmp" TEMP="$q/tmp" TMP="$q/tmp"
export XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/data"
export XDG_CACHE_HOME="$HOME/cache" XDG_STATE_HOME="$HOME/state"
unset PYTHONPATH PYTHONHOME PYTHONUSERBASE VIRTUAL_ENV
export PYTHONNOUSERSITE=1 PYTHONUTF8=1 PYTHONDONTWRITEBYTECODE=1 PYTHONIOENCODING=utf-8
export GSW_PACKAGE_TEST_ROOT="$src" GS_EDITOR_WORKSPACE_ROOT="$q/tmp/workspace"
cmake -S "$src/native" -B "$q/build" -G Ninja -DBUILD_TESTING=ON \
  -DCMAKE_PREFIX_PATH="$sdk;$codec" -DXercesC_LIBRARY="$xerces" \
  -DCMAKE_INSTALL_PREFIX="$q/unused" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DGSW_QTBASE_zh_CN:FILEPATH="$sdk/share/qt6/translations/qtbase_zh_CN.qm" \
  -DGSW_QTBASE_ja:FILEPATH="$sdk/share/qt6/translations/qtbase_ja.qm" \
  -DPython3_EXECUTABLE:FILEPATH="$venv/bin/python3"
ctest --test-dir "$q/build" -R '^native_compute_import$' --show-only=json-v1
ctest --test-dir "$q/build" -R '^native_compute_import$' --no-tests=error -V -j 1 --output-on-failure --output-junit "$q/selected.xml"
```

只验证该 Linux CPU 环境中的照片导入和任务观察。Windows、真实训练、GPU、桌面和安装仍待独立验收。
