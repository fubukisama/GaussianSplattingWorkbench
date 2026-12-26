# RC28 点云导入和照片审查 · 2026-12-26

**原始 RC28 的照片审查为 8/12，退出码 2。** 分页 LAS、两种加载模式的 E57 和文本导入均通过。独立扫描窗口驱动的六项用例通过。只替换照片测试驱动的对照程序为 12/12，结果单列。

本目录仅含证据和复验步骤。[原始 RC28](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729) 的源树为 `f8c3c37128699f84707cd5cddea4a23d908e151e`。[上轮增量构建](../rc28-2026-12-26.zh-CN.md) 的程序在本轮开始和结束时 SHA-256 均为 `451986540e95c352c5cbe14cab99eb6c5dbb217a746e744e6d0543e21f4dac8a`。[结果摘要](results.json) 收录两套照片阶段、耗时、退出码、各驱动摘要和关键观察。各次资源负载不同，耗时不能用来比较性能。

## 原程序实测

云端 Debian 13.6、Qt 6.8.2、XCB、Xvfb、Mesa llvmpipe（LLVM 19.1.7），使用合成文件和独立临时目录。原程序测试使用内置的窗口入口，另用 X11 键鼠操作正常启动的分页 LAS 窗口。

| 检查 | 观察 |
| --- | --- |
| LAS / LAZ 强制分页 | 通过文件菜单打开 5 点 LAS，拖放追加 1,271 点 LAZ，核对分页视口、强度显示、取消、截断 LAS 与 LAZ 拒绝、迁移重开和导出。取消及错误均未发布部分图层。独立读取器通过 5 组检查。菜单、拖放和工程重开的三个原坐标导出样本最大坐标差均为 0。普通 PLY 转 LAZ 的 X 最大差约为 4.66×10⁻¹⁰，见摘要中的 generic 项。 |
| LAS 独立键鼠操作 | 设置 `GSW_FORCE_POINT_PAGING=1`，英文深色主题，经「文件 → 导入模型」依次选 points-3.las、truncated.las、cancel.las、truncated.las、truncated.laz、points-2.las。对 cancel.las 点击进度框的取消按钮。每个错误框出现后按 80 毫秒间隔观察 9 次，均无进度框重弹，单击确定即可继续，无需 Esc。重试后 Ctrl+E 打开导出窗口，五份输入文件哈希不变。 |
| E57 常驻和分页 | 原程序文件选择器打开两站各 1,617 点，核对位置、颜色、强度与独立显隐。窗口取消保留两站，后期取消未发布首站或临时文件。移走原件后，工程副本可恢复两站。 |
| 文本常驻和分页 | XYZ 和 CSV 导出后直接读回，外部 1,271 点文件经列映射导入。重复列被拦截，取消保留场景，错误行定位到第 32 行。另存并移开原始输入后重开通过。两次退出均提示无法删除自身锁文件，检查对应临时目录均为空，未发现遗留的 .lock。警告原因未定位。 |

复用已有测试程序运行 4 项 CTest，全部通过。LAS 编解码器独立读回 25 组，PTX 解析覆盖 44 份异常输入、5 个取消用例、变更及重试。其中 44 份异常输入为解析器层面的覆盖，桌面另测了含空末站的 PTX。

## 独立扫描窗口驱动

沿用 RC28 的产品对象，单独编译 [ScanImportUiTests.cpp](../../../native/tests/ScanImportUiTests.cpp) 替换入口对象并重新链接。该程序通过真实 Qt 菜单、拖放和进度框执行操作。

| 输入和动作 | 结果 |
| --- | --- |
| E57 英文、PTX 中文批量拖放 | 各自的第一份增加两站，第二份含空末站的文件按预期报错一次，无部分追加。另存、重开和源文件哈希检查通过。 |
| E57 日文多站拖放 | 追加 384 站，既有层和输入保留。 |
| PTX 中文菜单 | 追加 8 站，每站 32,768 个点。 |
| PTX 英文后期取消 | 追加 0 层，工作清单、现有场景和暂存目录保持原状。 |
| PTX 日文取消后重试 | 第一次取消后追加 0 层，随后成功导入两站，另存重开后的工作 PLY、通道及图层身份匹配。 |

六次均未观察到进度框重弹、取消后更新或取消后重绘。摘要中 retry 的 added 字段只描述首次取消。

## 照片审查的两套结果

| 入口 | 原始程序 | 独立的测试修订程序 |
| --- | --- | --- |
| 3dgs-whole、2dgs-whole | 两项均在选择严格模式时失败 | 两项均通过，菜单弹出，且各触发一次目标动作 |
| 3dgs-depth、2dgs-depth | 分别在平移缩放和环绕后未通过地标可见性组合断言 | 两项均通过，相应远端标记宽 11 和 17 像素 |
| 其他八项 | 8/8 | 8/8 |
| 合计 | 8/12，76.028 秒 | 12/12，36.897 秒，退出码 0 |

原始 RC28 的照片测试文件与 RC26 逐字节相同。将 [98760b70 的测试文件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/98760b703c7c58805d5b7328331f48f34a392405/native/src/ReconstructionReviewSmokeTest.cpp) 原样取到独立临时目录，仅替换该测试对象并重新链接。修订改用 Qt 窗口输入并调整合成标记的投影尺寸，要求菜单动作恰好触发一次，保留宽度大于 4 像素和 8 像素对齐限制。原程序没有输出模型标记宽度，不能把对照数据当成原始读数。对照编译有 3 处缩进警告和 1 处忽略返回值警告。未改产品源码、测试阈值或原可执行文件。

## 复验

在仓库外的全新工作目录运行。先按[构建与依赖说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a/docs/validation/rc26-linux-build/README.md) 准备可信的 Linux GCC、Qt、Ninja、Python、Xvfb、E57Format 及 LAS 独立读回环境。以下变量使用绝对路径。

- `SRC` 是干净的 RC28 源码目录，`BUILD` 是对应的 Ninja 构建目录，已有主程序和上述四个 CTest 的目标。
- `EVIDENCE` 指向本说明所在的独立目录。确保仓库中有下述两个辅助提交。它们分别来自 cloud/gsw-rc26-clean-rebuild-20261226 和 cloud/gsw-reconstruction-review-20261226。
- `E57_INCLUDE` 所在目录含 E57SimpleWriter.h，`GSW_LAS_QA_SITE` 指向已备好的 [LAS 测试依赖](../../../native/tests/las/requirements.txt)。使用可加载 Qt 插件和动态库的原构建环境。

[复验补丁](qa-runners.patch) 只用于仓库外的两个临时脚本。它固定 RC28 提交和源树，保留旧测试父提交检查，限定本轮导入范围。已核对还原后两份脚本和本轮驱动的 SHA-256。不要将补丁应用到产品源码目录。

```bash
set -eu
test "$(git -C "$SRC" rev-parse HEAD)" = aba4ad1540495ed7a01639a99a4bb69d1b725729
test -z "$(git -C "$SRC" status --porcelain)"
git -C "$SRC" cat-file -e '98760b703c7c58805d5b7328331f48f34a392405^{commit}'
old=4c7b5e4f6519a46681ad8b2492732fc0ace5f77a
mkdir qa las-temp
for f in smoke.py relink_probe.py; do
  git -C "$SRC" show "$old:docs/validation/rc26-linux-build/$f" > "qa/$f"
done
(cd qa && git apply --check "$EVIDENCE/qa-runners.patch" && git apply "$EVIDENCE/qa-runners.patch")
sha256sum qa/*.py "$BUILD/Gaussian Scene Workbench"
export GSW_LAS_QA_SITE GSW_LAS_QA_TMP="$PWD/las-temp"
QT_QPA_PLATFORM=offscreen ctest --test-dir "$BUILD" -V --timeout 25 --no-tests=error \
  -R '^(e57_station_fields|las_point_exchange|ptx_cyclone_scans|text_point_fields)$'
python3 -B qa/smoke.py "$SRC" "$BUILD" las-run las
python3 -B qa/smoke.py "$SRC" "$BUILD" import-run core
python3 -B qa/relink_probe.py scan "$SRC" "$BUILD" scan-probe --e57-include "$E57_INCLUDE"
python3 -B qa/smoke.py "$SRC" "$BUILD" scan-run scan --probe scan-probe/probe
mkdir -m 700 batch-home batch-runtime batch-temp
HOME="$PWD/batch-home" XDG_CONFIG_HOME="$PWD/batch-home/config" XDG_CACHE_HOME="$PWD/batch-home/cache" \
  XDG_DATA_HOME="$PWD/batch-home/data" XDG_RUNTIME_DIR="$PWD/batch-runtime" TMPDIR="$PWD/batch-temp" \
  QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe GSW_BACKEND_ROOT="$SRC" \
  GSW_USE_NON_NATIVE_DIALOGS=1 GSW_UNTITLED_ROOT="$PWD/batch-home/sessions" \
  timeout -k 4s 35s xvfb-run -a -s '-screen 0 1920x1080x24 -nolisten tcp' \
  "$PWD/scan-probe/probe" "$PWD/scan-run/synthetic" small ptx batch zh_CN
stock=0
python3 -B qa/smoke.py "$SRC" "$BUILD" original-run photo || stock=$?
printf 'Original launcher status %s\n' "$stock"
cat original-run/summary.json
python3 -B qa/relink_probe.py photo "$SRC" "$BUILD" photo-probe
python3 -B qa/smoke.py "$SRC" "$BUILD" revised-run photo-revised --probe photo-probe/probe
cat revised-run/summary.json
sha256sum "$BUILD/Gaussian Scene Workbench"
exit "$stock"
```

两个照片入口都使用 `--smoke-test-reconstruction-review --language zh_CN --theme light`。原程序返回码见原始 summary.json 的 exit 字段。启动脚本遇到失败会返回 1，末行保留这一失败状态。额外的 X11 键鼠顺序见上表，使用 [LAS 合成样本](../../../.github/qa/las-points/make_fixtures.py) 手动复验。

本轮未全量重建，未重跑常驻 LAS 桌面、全部扫描组合、完整桌面异常样本集、真实工程、Windows 或硬件 GPU。未开展训练、CI、发布或安装。合成坐标差不能用于推断实测精度。
