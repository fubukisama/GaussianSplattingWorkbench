# RC80 · XYZ 和 CSV 原生导入复核

[RC79 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/699eff294146ea3c17283343ad5deabf8bcb3962) · [桌面调用](../../native/src/TextPointWindow.cpp) · [原生读取器](../../native/src/TextPointImport.cpp) · [逐轮数据与哈希](rc80-scan-import-performance-2026-12-28.json) · [QtCore 驱动](rc80-scan-import-performance-2026-12-28.cpp) · [合成输入与核验](rc80-scan-import-performance-2026-12-28.py)

在本次 Linux CPU 合成测试中，**同一进程第二次导入 98,304 点**的中位耗时，六列 XYZ 由 385.4 降至 302.3 ms，双标志 CSV 由 460.4 降至 348.0 ms。12 对中 11 对更快，XYZ 有 1 对从 373.2 增至 388.2 ms。峰值常驻内存无稳定下降。

## 从哪里省时

- 用桌面 `MainWindow::importTextPointFile` 调用的 `textpoints::inspect` 和 `convert`，覆盖预览、所选列校验、两遍读取与工作 PLY 暂存提交。未计入文件选择、用户交互、线程调度到工作入口前的等待、图层接收、视口、工程保存或测试结果核验。
- 在 RC79 副本单独插桩，98,304 点每类 3 次。仅 `QFile::readLine` 占各次总时长的 45.9%–53.1%，分列占 8.6%–10.8%，数值与标志解析占 8.9%–14.1%。读行总时间含散列和解码，与原始读行计时重叠，不能相加。插桩本身也有开销，正式对照不带插桩。
- 首轮只复用行缓冲区。尽管新进程的 36 对都更快，进程内第二次 CSV 中位耗时却从 414.5 增至 431.1 ms（+4.0%）。这组探索数据单列为 `discarded_buffer_only`。最终版同时减少无引号行的逐字段字符串分配，各轮均与本轮 RC79 比较。
- 每次预览和转换分别使用一个 **256 KiB + 2 字节** 的缓冲区。多出的空间容纳一个超限字节和 Qt 结尾符。仅将实际读取的原始字节交给 SHA-256 和后续解码。两遍转换共享这块空间，逐行处理，不缓存点集。无引号行借用当前文本，最多保留 256 个字段视图，宽度核对后立即按现有映射解析。空白分隔仍先简化空白，其余分隔方式保留空字段。含引号行继续使用原有解析器。保留两遍全文 SHA 核对、有限值检查、源状态复核、取消轮询和提交顺序。

## 实测

Linux、QtCore 6.8.2、GCC 14.2.0、C++20、`-O2 -DNDEBUG`。XYZ 为无表头空格分隔的默认 XYZ RGB，单位未知。CSV 为带 BOM 和 CRLF 的毫米坐标、16 位 RGB、强度、显式颜色标志和强度标志，含有效黑色、零、缺测及有限占位。输入 460,286–6,908,681 字节。各组先各跑一次核对输出，再交替顺序配对 6 轮，不删除慢样本。

| 进程和输入 | 点数 | RC79 毫秒 [范围] | RC80 毫秒 [范围] | 中位耗时下降 | 更快 | CPU 毫秒 | 峰值 RSS KiB |
|---|---:|---:|---:|---:|---:|---:|---:|
| 首次 XYZ | 8192 | 178.5 [126.6–373.2] | 24.3 [20.9–25.9] | 86.4% | 6/6 | 173.1 → 22.7 | 6016 → 6016 |
| 首次 XYZ | 32768 | 457.0 [371.7–576.9] | 89.2 [82.0–105.9] | 80.5% | 6/6 | 445.4 → 87.8 | 7222 → 7100 |
| 首次 XYZ | 98304 | 1694.3 [1293.0–1862.4] | 470.0 [303.9–632.9] | 72.3% | 6/6 | 1677.1 → 455.3 | 7224 → 7100 |
| 首次 CSV | 8192 | 259.7 [195.8–450.2] | 45.2 [40.0–61.4] | 82.6% | 6/6 | 248.8 → 40.8 | 6528 → 6528 |
| 首次 CSV | 32768 | 563.9 [461.6–1049.5] | 142.4 [111.5–185.2] | 74.7% | 6/6 | 546.3 → 134.3 | 7184 → 7176 |
| 首次 CSV | 98304 | 2055.0 [1763.8–2421.5] | 450.2 [410.6–659.4] | 78.1% | 6/6 | 1847.2 → 444.7 | 7084 → 7052 |
| 再次 XYZ | 98304 | 385.4 [366.6–412.0] | 302.3 [264.4–388.2] | 21.6% | 5/6 | 378.5 → 296.5 | 7352 → 7376 |
| 再次 CSV | 98304 | 460.4 [420.6–527.2] | 348.0 [310.3–417.9] | 24.4% | 6/6 | 447.0 → 343.4 | 7292 → 7314 |

首次为每个独立进程的第一次导入。再次为同一进程先导入一遍、释放暂存后再导入，耗时只计第二遍操作。表中耗时、进程 CPU 时间和峰值 RSS 均取中位数。降幅按两组中位数计算。Linux `VmHWM`、系统态时间和次缺页计数是进程累计值，再次导入也包括首轮占用。避免直接使用可能带入父进程峰值的 `ru_maxrss`。

首次 98,304 点 XYZ、CSV 的次缺页中位数分别从约 221,490、217,865 降至 4,659、4,260。文件生成和 SHA 核对会预热文件缓存。共享 CPU、调度和分配器状态有波动，首次与再次差异明显。不能把首次数据外推到连续操作、冷盘读取或完整桌面软件。

## 输出、错误与停止

- 正式对照 36 对首次、12 对再次，均核对原文件 SHA-256、完整工作 PLY 的 SHA-256、元数据、列、标准模式、进度序列和返回状态。每组输出与 RC79 一致。校验阶段另跑的[原生回归](../../native/tests/TextPointImportTests.cpp)分别链接基线及候选，均打印 `TEXT_POINT_FIELDS_PASS`。
- **15/15 合法、18/18 拒绝**。覆盖第 1 和第 24 物理行的 256 KiB 上限及超一字节、LF、CRLF、无末尾换行、长短行、引号、四种分隔方式、Unicode 空白、尾部空单元格和第 256 列。少列、多列、缺坐标、非有限值、错误标志、无效文本等与原诊断和物理行号一致。未产出部分结果。
- 两类 32,768 点输入分别在 0、25、50、80、100% 回调要求停止。**10/10 取消**，均无暂存残留、路径或成功元数据。100% 回调位于最终提交前。候选从回调请求到返回约为 0.060–0.558 ms。轮询仍为每 256 个物理行及阶段边界。首次 98,304 点 XYZ 有一轮的最大轮询间隔达 51.81 ms，高于该组基线的最大值 30.71 ms。回调清理时间不包含等到下次轮询的时间，不能保证按钮响应上限。
- **2/2 正常重试**。另用 Python 解码两个工作 PLY 共 65,536 个点，按输入顺序逐点核对双精度 XYZ、原始 RGB、显示色、强度、有效标志和显示码，核对单位、映射、有效计数和强度范围。未改写原文件。
- 本次仅覆盖合成数据的 QtCore 入口。没有执行完整桌面构建、窗口操作、Windows、PTX、E57、GPU 或真实扫描验证。未发布或安装，未改变训练、评估或工程格式。

## 复跑

在有 RC79 Git 对象的候选源码根目录，用已具备的 Linux Qt 6.8 头文件与匹配的 Core 动态库。将 `QT_HEADERS` 指向内含 `QtCore` 的目录。脚本只在临时目录生成合成文件。以下命令保留验证程序和结果以供核对。

```bash
set -eu
d=docs/validation/rc80-scan-import-performance-2026-12-28
base=699eff294146ea3c17283343ad5deabf8bcb3962
work=$(mktemp -d "$PWD/rc80-check-XXXXXXXX")
export TMPDIR="$work"
flags=(-std=c++20 -O2 -DNDEBUG -fPIC -I"${QT_HEADERS:?}" -I"$QT_HEADERS/QtCore")
mkdir -p "$work/old/src" "$work/old/third_party/cloudcompare-ascii"
for f in src/TextPointImport.{h,cpp} src/TextPointRecord.h third_party/cloudcompare-ascii/AsciiColumns.h
do
  git show "$base:native/$f" > "$work/old/$f"
done
for v in old new
do
  inc=native/src
  if [ "$v" = old ]; then inc="$work/old/src"; fi
  g++ "${flags[@]}" -I"$inc" -c "$inc/TextPointImport.cpp" -o "$work/$v.o"
  g++ "${flags[@]}" -I"$inc" "$d.cpp" "$work/$v.o" -l:libQt6Core.so.6 -o "$work/$v"
  g++ "${flags[@]}" -DREPEAT_TEXT_IMPORT -I"$inc" "$d.cpp" "$work/$v.o" -l:libQt6Core.so.6 -o "$work/repeat-$v"
  g++ "${flags[@]}" -I"$inc" native/tests/TextPointImportTests.cpp "$work/$v.o" -l:libQt6Core.so.6 -o "$work/check-$v"
  "$work/check-$v"
done
python3 "$d.py" instrument "$work/old/src/TextPointImport.cpp" > "$work/profile.cpp"
g++ "${flags[@]}" -I"$work/old/src" "$d.cpp" "$work/profile.cpp" -l:libQt6Core.so.6 -o "$work/profile"
python3 "$d.py" baseline "$work/old" "$work/profile"
python3 "$d.py" validate "$work/old" "$work/new" > "$work/validation.json"
python3 "$d.py" compare "$work/old" "$work/new" > "$work/fresh.json"
python3 "$d.py" warm "$work/repeat-old" "$work/repeat-new" > "$work/repeat.json"
```
