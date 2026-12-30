# RC114 · 工程恢复与数据保全

**新增 4 个 CTest，首轮 4/4 通过，失败 0、跳过 0。** 仅提供 [RC113 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/06e169745f6a8e7296033d8f8214648e221e2a78) 的验证材料。没有修改产品、测试或判据。

[冻结清单及余项](rc114-native-cpu-qa-2026-12-28-selection.json) · [逐项退出、检查名与可执行文件摘要](rc114-native-cpu-qa-2026-12-28.json) · [上次汇总](rc113-cumulative-verification-2026-12-28.zh-CN.md)

| 正式注册项 | 本轮核对 | 结果 |
|---|---|---|
| [recovery_store](../../native/tests/RecoveryStoreTests.cpp) | 未命名工作区恢复、转为受管工程、快照保留和恢复、拒绝不匹配的删除请求、旧版缺省网格状态。检查点重读后，单点 ASCII PLY 源字节、图层身份和可见性、平移、旋转及非均匀尺度保持。 | 6 个测试函数通过 |
| [external_backup_store](../../native/tests/ExternalBackupStoreTests.cpp) | 同图像、不同清单的两个快照复用对象。恢复指定版本，检查外链数据集和场景进入受管目录后的文件存在性及工程引用。 | 2 个测试函数通过 |
| [durable_artifact_store](../../native/tests/DurableArtifactStoreTests.cpp) | 写入 13 字节后校验，通过追加 6 字节验证能识别不一致。再发布 14 字节新版本，摘要变化且复核通过。 | 1 个测试函数通过 |
| [native_training_request_store](../../native/tests/TrainingRequestStoreTests.cpp) | 保存重开设置，核对跨工程、跨数据集与显式相机身份隔离，拒绝保存覆盖目标并保留上次合法值，质量计划往返一致。 | 单个 QtCore 程序的 10 条检查通过 |

三组 QtTest 共 15 行通过，包含 6 行初始化和清理。QtCore 程序单独计数。四项均由原 CMake 注册入口执行，CTest 退出 0，串行共 0.17 秒。没有重试。

## 范围与复核方法

[RC111 清单](rc111-pure-cpu-regression-2026-12-28-selection.json)中剩余 160 个注册项。原生点云和网格交互项需要桌面或图形环境。`native_general_version_adoption` 的三个函数已在 RC110 的 `workspace_document` 通过，本轮不重复运行或补计。RC110、RC111、本轮分别选了 25、5、4 项，190 项中仍有 **156 项未整组选测**。RC111 的原始导入失败和后续复测分开保留。

- Linux x86-64，Qt 6.8.2，GCC 14.2.0，CMake 与 CTest 3.31.6，Ninja 1.12.1。使用匹配的既有隔离构建目录，核对 1,047 个原生文件和 41 项依赖摘要。原生树 `a9182867429d0c96402eb1be4a063a16bec19dd2` 与 RC107 一致。
- 编译前冻结清单，SHA-256 为 `f167175c00b44c0aa5c5173abcb248a20f66725cb1d669ab1ec457dfaf2335d6`。只新增四个测试目标，编译退出 0，耗时 21.245 秒。执行前 `--show-only=json-v1` 对照四个命令，执行后复核清单、二进制与依赖。既有 RC107 Linux 主程序摘要未变，未重编或启动。
- 以下命令适用于已配置测试并具备相同可信依赖的独立 Linux 构建目录。隔离 HOME、XDG 和临时目录，不需要显示器。工作区恢复测试链接 QtGui 的数学类型，运行时使用 QCoreApplication。

```bash
set -eu
q=$(mktemp -d)
mkdir "$q/home" "$q/tmp"
export HOME="$q/home" TMPDIR="$q/tmp" TMP="$q/tmp" TEMP="$q/tmp"
export XDG_CONFIG_HOME="$HOME/config" XDG_CACHE_HOME="$HOME/cache"
export XDG_DATA_HOME="$HOME/data" XDG_STATE_HOME="$HOME/state"
unset DISPLAY WAYLAND_DISPLAY GSW_TEST_ROOT
printf '%s\n' native_training_request_store recovery_store durable_artifact_store external_backup_store > "$q/names.txt"
cmake --build build --parallel 2 --target gsw_training_request_store_tests gsw_recovery_store_tests gsw_durable_artifact_store_tests gsw_external_backup_store_tests
ctest --test-dir build --tests-from-file "$q/names.txt" --show-only=json-v1
ctest --test-dir build --tests-from-file "$q/names.txt" --output-on-failure --no-tests=error --timeout 120 -V -j 1 --output-junit "$q/selected.xml"
```

所有样本均在临时目录合成。外链恢复用的是小型占位文件，没有解析或渲染真实网格。未测完整桌面保存操作、Windows、硬件 GPU、训练、实景精度、安装和发布。
