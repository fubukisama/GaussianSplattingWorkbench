# RC26 原生 Linux 独立复建预检

> 本文记录最初的依赖预检。随后已在独立目录补齐依赖并完成主程序构建，见[复建与窗口验证结果](rc26-linux-build-2026-12-26.md)。

2026-12-26 UTC，**配置前阻塞**。本轮确认了源码身份和工具链缺口。CMake 配置、编译、链接、原生测试均未启动，无法判定 RC26 能否从干净环境复建。

## 输入与隔离

- 对照仓库为 `fubukisama/GaussianSplattingWorkbench`。远端 `cloud/gsw-rc26-20261226` 与本地初始 HEAD 均指向 `a31f9bbcc05b48abb639d8768d6861ca0ab2be2f`，本地 Git 树为 `f174a35d047768472ec3904de62644315e132967`。
- 使用本次启动的独立云实例。保存的环境中已有其他目录，未使用其他检出的构建产物。目标检出无改动、无忽略文件，未发现 CMakeCache.txt、.o 或 .obj。没有复用增量构建，也未能创建新的编译产物。
- Debian 13 x86_64，CPU 配额相当于 4 核，内存上限 16 GiB，工作盘预检时可用 31,904,456,704 字节（约 29.7 GiB）。磁盘有余量，实际构建峰值未知。

## 依赖证据

依据 [native/CMakeLists.txt](../../native/CMakeLists.txt) 第 1、34–36、112–116、1262 行，结合命令查找、Debian 包查询、pkg-config 和 CMake 配置文件查找记录。

| 检查项 | 实测 |
| --- | --- |
| C/C++ 与解释器 | G++ 14.2.0、GNU Make 4.4.1、Python 3.12.14 可用 |
| CMake ≥ 3.24 | PATH 中无 cmake、ctest，未安装 cmake 包。Ninja 也缺失，可选用 Make |
| Qt ≥ 6.8 | 有 Qt Core 6.8.2 运行库。缺 Qt 开发包，找不到 Qt6Config.cmake，pkg-config 无 Qt6Core、Qt6Widgets、Qt6OpenGL 和 Qt6OpenGLWidgets |
| Qt 组件 | 工程需要 Concurrent、Core、Gui、Widgets、OpenGL、OpenGLWidgets、Svg、LinguistTools。启用测试还需 Test |
| 编解码依赖 | zlib 开发包 1.3.1、zstd 开发包 1.5.7 及 zstdConfig.cmake 可见。未找到 E57Format ≥ 3.2 的 CMake 配置或对应开发包 |
| 显示与渲染 | 有 Mesa DRI 25.0.7，缺 libgl-dev、Xvfb 和 xdotool。未创建 OpenGL 上下文，无法判断窗口或渲染是否可用 |

## 复核方法

在原始 RC26 的仓库根目录执行下列只读检查。每条独立使用，缺失项会返回非零状态。

```sh
git ls-remote origin refs/heads/cloud/gsw-rc26-20261226
git log -1 --format='%H %T'
git status --porcelain --untracked-files=all
git ls-files -o -i --exclude-standard
find . \( -name CMakeCache.txt -o -name '*.o' -o -name '*.obj' \) -print
df -B1 .
cat /sys/fs/cgroup/cpu.max /sys/fs/cgroup/memory.max
command -v cmake ctest g++ make ninja xvfb-run xdotool
pkg-config --modversion Qt6Core Qt6Widgets Qt6OpenGL Qt6OpenGLWidgets
dpkg-query -W cmake qt6-base-dev qt6-svg-dev qt6-tools-dev libqt6opengl6-dev libgl-dev libe57format-dev zlib1g-dev libzstd-dev
```

以下仅是依赖齐全后、在原始提交上使用全新目录的建议命令，本轮未执行。须先确保所选 SDK 与 E57Format 安装前缀可由 CMake 发现。

```sh
test "$(git rev-parse HEAD)" = a31f9bbcc05b48abb639d8768d6861ca0ab2be2f &&
test -z "$(git status --porcelain)" &&
build_dir="$(mktemp -d ../rc26-linux.XXXXXXXX)" &&
cmake -S native -B "$build_dir" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON &&
cmake --build "$build_dir" --target GaussianSceneWorkbench --parallel 2
```

## 验收边界

未运行 Qt smoke、历史拒绝、单位、扫描和几何测试。仅在 [MainWindowUi.cpp](../../native/src/MainWindowUi.cpp#L1338) 核对 Ctrl+E 绑定至导出模型操作，未触发快捷键或验证导出文件。照片审查未运行，原始断言及独立测试修订均未复测，未应用补丁。未执行训练、GPU 测试或 Windows 验收。没有安装依赖、改动产品、发起 CI 或发布软件。
