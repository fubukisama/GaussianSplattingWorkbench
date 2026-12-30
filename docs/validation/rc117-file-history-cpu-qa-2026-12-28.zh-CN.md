# RC117 · 文件历史测试的执行条件与首轮结果核对

**本轮静态审查 5 项，符合纯 CPU 无窗口条件的有 0 项。** 没有构建、启动程序或运行 CTest，故无本轮执行退出码。五项均保留为未选。没有改变产品、注册参数、断言或设置。

[RC116 固定来源](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/55146d088748923cfedd51ab3c6e9e8a141290be) · [42 项逐名结果、148 项余项及源码定位](rc117-file-history-cpu-qa-2026-12-28.json)

## 五项为何仍需桌面验收

[原注册](../../native/CMakeLists.txt#L1144-L1173)都调用主应用，指定 `QT_QPA_PLATFORM=windows`，已有配置的 `QT_OPENGL=desktop`。各自拥有独立参数和[分派函数](../../native/src/main.cpp#L772-L801)，共用 [QApplication](../../native/src/main.cpp#L231)、[主窗口](../../native/src/main.cpp#L597)与[显示调用](../../native/src/main.cpp#L713)。隔离设置目录无法替代可见控件的检查。

| 已注册的检查 | 由源码确认的验收行为，尚未运行 |
|---|---|
| [历史列](../../native/src/FileDialogHistorySmokeTest.cpp#L96-L178) | 用第一个文件对话框打开文件，在第二个对话框验证可见目录和文件可导航。 |
| [跨进程持久化](../../native/src/FileDialogHistorySmokeTest.cpp#L179-L299) | 父进程同步隔离设置，另起应用进程打开对话框，检查可见历史。 |
| [排序](../../native/src/FileDialogHistorySmokeTest.cpp#L300-L386) | 按使用频次、同频时按最近使用先后核对可见顺序 A、B、C。 |
| [过滤](../../native/src/FileDialogHistorySmokeTest.cpp#L387-L499) | 使用实际取消按钮，切换 PLY、GLB 过滤条件，检查历史列与失效文件。 |
| [守卫](../../native/src/FileDialogHistoryGuardSmokeTest.cpp#L154-L247) | 点击两个不同 Unicode 名称，检查满容量后新条目仍可到达。 |

## 原版证据与计数

核对既有构建目录的 190 个注册名、五轮冻结名单与首轮 JUnit。42 个名称互不重复，41 通过、1 环境失败、0 整组跳过，148 项未整组选测。没有重新执行旧测试。

| 回合 | 首轮 CTest | 覆盖 |
|---|---:|---|
| [RC110](rc110-expanded-cpu-regression-2026-12-28.zh-CN.md) | 25/25 | 原生与交换等定向测试，内部 QtTest 跳过 7 行 |
| [RC111](rc111-pure-cpu-regression-2026-12-28.zh-CN.md) | 4/5 | 照片导入子进程缺 plyfile，CTest 退出 8。虚拟环境只复测模块 2/2 |
| [RC114](rc114-native-cpu-qa-2026-12-28.zh-CN.md) | 4/4 | 工程恢复、外链备份、成果摘要及训练请求设置 |
| [RC115](rc115-render-math-cpu-qa-2026-12-28.zh-CN.md) | 5/5 | 针孔投影、相机与导航数学 |
| [RC116](rc116-task-cpu-qa-2026-12-28.zh-CN.md) | 3/3 | 合成子进程回执、暂停请求与恢复、预览控制字节 |

RC113 至 RC116 仅增加 9 份验收文件。本轮另附本页和 JSON。核对 [RC107 Linux 程序](rc107-cumulative-2026-12-28.zh-CN.md)的既有 ELF 摘要和原生树。未验证 Windows、真实桌面文件历史、GPU、训练、实景精度或安装。保留 [RC94 离屏多模型导出失败](rc98-rc94-ui-smoke-2026-12-28.zh-CN.md)及[原有交接限制](rc113-cumulative-verification-2026-12-28.zh-CN.md)。
