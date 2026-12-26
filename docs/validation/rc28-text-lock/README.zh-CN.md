# RC28 文本导入退出时的锁文件警告 · 2026-12-26

**警告来自文本测试过早清理临时目录。** 在本轮覆盖的普通桌面操作中，未发现工程锁失效。两个窗口可以同时打开同一工程。一个窗口保存后，另一个仍基于旧版本的窗口尝试保存会收到提示。此时应另存为新文件，保留两份编辑，无需手动删除任何锁。

[原始 RC28](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729) · [上次警告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2f50a919f90c437021a94e64fd96d4ab4a892e6a/docs/validation/rc28-regression/README.zh-CN.md) · [本次脱敏观察数据](observations.json) · [仅供对照的测试补丁](fixture-only.patch)

## 复现与定位

使用原已构建的 Linux 程序，Debian 13.6、Qt 6.8.2、Xvfb、XCB、Mesa llvmpipe。应用程序 SHA-256 在复验前后均为 `451986540e95c352c5cbe14cab99eb6c5dbb217a746e744e6d0543e21f4dac8a`。

| 文本窗口测试 | 常驻 | 强制分页 |
| --- | --- | --- |
| 原始程序 | 退出 0，锁警告 1 次 | 退出 0，锁警告 1 次 |
| 只延长合成测试目录的生命周期 | 退出 0，锁警告 0 次 | 退出 0，锁警告 0 次 |

四次均保留原有映射、取消、错误行和迁移重开断言。按加载模式分别比较，结果 JSON 和映射 PLY 均逐字节一致。每次退出后均未发现遗留锁。

1. [文本测试](../../../native/src/TextPointSmokeTest.cpp#L92) 在函数内创建 QTemporaryDir，将会话目录指向其子目录。测试结束前重新打开移动后的包，工作区仍由调用者传入的窗口持有。
2. [程序入口](../../../native/src/main.cpp#L1003) 在函数返回后才退出事件循环。[窗口](../../../native/src/main.cpp#L595) 的工作文档仍持有 [mPackageLease](../../../native/src/WorkspaceDocument.cpp#L726)。本地临时目录先析构，清理了这个仍在使用的会话锁。
3. 对常驻测试主线程跟踪 unlink、unlinkat 和 rmdir。原程序第 145 行成功删除重开后的会话锁，第 146 行删除 sessions 目录，第 167 行再次删除**同一路径**并得到 ENOENT。警告中的路径与该锁相同。保存锁删除成功。没有观察到访问权限错误。行号来自这次跟踪记录，目录和会话名已匿名化。
4. 对照只编译一份 TextPointSmokeTest.cpp 并独立重链。将测试数据放到 [main 持有的隔离目录](../../../native/src/SmokeTestSettings.h) 的新子目录，随窗口销毁后清理。第 110 行成功释放该会话锁，第 147 行清理 sessions，未再删除同一把锁。没有屏蔽日志、干预 QLockFile 或放宽测试断言。编译提示四处既有的缩进警告。

最初一次跟踪包含子进程，外层命令在 38 秒超时，返回 124。该次排除在表格外。随后只跟踪常驻模式的应用主线程。分页模式核对进程退出、日志和文件结果，未跟踪系统调用。

## 普通桌面复验

使用原程序、空白配置、隔离的同一个会话目录和 X11 键鼠事件，分别设置 `GSW_FORCE_POINT_PAGING=0` 和 `1`。每个模式启动五个进程，均通过 Ctrl+Q 和退出确认正常结束。10 次退出无同类警告。未测定极小 CSV 实际使用的渲染缓存类型。

1. 生成三份各含三个点的 CSV，表头为 `x,y,z,red,green,blue`。从「文件 → 导入模型」打开 seed.csv，按 Ctrl+Shift+S 另存为 survey.gsw 并退出。工程哈希不变，会话锁从一把变为零。
2. A 和 B 用 `--project` 各自打开 survey.gsw。观察到两个不同的工作区及各自的 .in-use.lock。A 追加 first.csv，B 追加 other.csv。A 按 Ctrl+S，包内版本变更。
3. B 按 Ctrl+S。实际提示为 “The project is being saved or has changed in another session. Use Save As to avoid overwriting those changes.” 点击确定后，A 的工程哈希、B 的实时场景和修改标记、两个锁的路径及 inode 均保留，没有残留 .saving.lock。
4. B 另存为 second.gsw 并退出，只剩 A 的原锁。A 退出后锁为零。再用两个新进程分别打开两份工程，各自的图层 ID 和输入名称与预期相符。原始 CSV、重开前后的两份工程摘要均保持一致。

[会话锁](../../../native/src/RecoveryStore.cpp#L498) 保护单个恢复工作区。[保存操作](../../../native/src/PortableProject.cpp#L653) 另用 .saving.lock，在写入前和提交前检查版本。本轮验证了交错保存导致的旧版本拒绝，未制造两个进程在同一时刻持有写锁的竞争，也未手动创建、改写或删除锁。

## 复验入口

在可信的既有 Qt 构建环境中指定程序绝对路径 APP 和新的空目录 OUT。原版和对照程序分别使用新的 OUT。以下命令使用 Bash。未安装 strace 时可省去跟踪，仅比较测试结果、退出日志和清理情况。

```bash
set -eu
for i in 0 1; do
  d="$OUT/mode-$i"
  mkdir -p "$d"/{home,config,cache,data,tmp,sessions}
  mkdir -m 700 "$d/runtime"
  trace=()
  if test "$i" = 0; then
    trace=(strace -qq -s 320 -o "$d/cleanup.log" -e trace=unlink,unlinkat,rmdir)
  fi
  HOME="$d/home" XDG_CONFIG_HOME="$d/config" XDG_CACHE_HOME="$d/cache" XDG_DATA_HOME="$d/data" \
    XDG_RUNTIME_DIR="$d/runtime" TMPDIR="$d/tmp" GSW_UNTITLED_ROOT="$d/sessions" \
    QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe \
    GSW_USE_NON_NATIVE_DIALOGS=1 GSW_FORCE_POINT_PAGING="$i" GSW_TEXT_POINT_EVIDENCE="$d/evidence" \
    xvfb-run -a -s '-screen 0 1920x1080x24 -nolisten tcp' "${trace[@]}" "$APP" \
    --smoke-test-text-points --language en_US --theme dark > "$d/output.log" 2>&1
  grep -c 'Could not remove our own lock file' "$d/output.log" || true
  find "$d" -name '*.lock' -print
done
```

对照补丁仅作为复验证据，未应用到本分支的程序或测试源码。可在独立 RC28 源码副本中执行 `git apply --check` 和 `git apply`，传入补丁绝对路径，使用对应的独立构建目录增量编译 GaussianSceneWorkbench。本轮直接复用 Ninja 的编译和链接参数，在单独目录生成测试对象与可执行文件。已验证补丁还原的源文件与实测文件逐字节一致。

仅使用合成数据。未验证 Windows、网络盘、异常中断、强制退出、多机写入或真实用户项目。没有改变交互程序、原始测试、工程格式或并发保护。
