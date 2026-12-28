# RC83 · Cyclone PTX 多站导入的 CPU 用时

[RC82 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/00fb0fd7ba75110b622913657c4006be38418716) · [PTX 约定](../PTX_SCANS.md) · [QtCore 驱动](rc83-ptx-import-performance-2026-12-28.cpp) · [合成与复核脚本](rc83-ptx-import-performance-2026-12-28.py) · [逐轮数据](rc83-ptx-import-performance-2026-12-28.json)

独立源码候选。入口是[导入对话框](../../native/src/ModelImportDialog.cpp)使用的 [gsw::ptx::readCyclone](../../native/src/PtxImport.cpp)，计时到返回暂存图层。没有运行界面、将图层加入工程或绘制。仅生成 Linux CPU 合成数据，未验证实际扫描、Windows、GPU、完整应用构建或安装，未发布。

**结论**　所有六组的 CPU 用时中位数下降，120 对中 96 对更省 CPU。实际经过时间有 83 对更短。98,304 格首次和第二次的耗时中位数分别下降 9.3% 和 8.5%。**12,288 格第二次反而增加 11.1%**，这组只在 8/20 对中更快。峰值 RSS 中位数未变。保留 CPU 优化，不能据此承诺短文件、真实扫描或桌面整体提速。

## 先定位，再改动

RC82 首次单测 98,304 格耗时 119.42 ms，其中第一遍 40.11 ms，第二遍 79.31 ms。同进程第二次为 124.77 ms，其中两遍分别为 51.94 和 72.83 ms。只给基线副本加计时，每 16 格取一次，每遍 6,144 格。三轮中每个样本平均耗时的中位数如下，单位 ns，含计时开销。

|遍次|读行|更新 SHA-256|解析、变换及统计|处理有效点的回调|
|---|---:|---:|---:|---:|
|校验|52|394|127|30|
|写出|59|347|136|174|

缺测格也计入样本分母，回调只对有效点执行。分段采样不能覆盖每次写盘或站末提交。试过将原行拼入 16 KiB 缓冲批量更新摘要，6 对首次的耗时中位数增加 2.6%，6 对第二次只减少 0.7%，未采用。正式版保留逐行、两遍完整源校验。

写出遍每个有效点依次追加多个小字段。每个扫描站现在使用单独的 `QVarLengthArray<char>`，省去逐字段追加时的隐式共享处理。保留原 512 KiB 写出阈值及 128 字节预留，按完整记录成块写出，继续检查短写和 `QSaveFile::commit`。[字段写入函数](../../native/src/TextPointRecord.h)接受两类缓冲，XYZ/CSV 保持原容器。读行、矩阵计算、缺测规则、轮询和错误分支未调整。

## 两轮正式对照

Linux x86-64，GCC 14.2.0，C++20 -O2 -DNDEBUG，Qt 6.8.2，Python 3.12.16。三个扫描站各 256 列 × 16、64 或 128 行。每个规模和模式每轮 10 对，按旧新、新旧交替，合计每行 20 对。首次在新进程中调用一次，第二次在新进程内释放第一次的暂存结果后再计时。操作系统文件缓存保持正常，未测冷盘。表内均为 RC82 → 候选中位数，百分比取两中位数之比，未剔除异常值。

|总格数|调用|经过 ms|变化|更快对数|CPU ms|首遍 ms|次遍 ms|峰值 RSS KiB|
|---:|---|---:|---:|---:|---:|---:|---:|---:|
|12,288|首次|20.60 → 18.62|减少 9.6%|14/20|16.13 → 14.36|6.04 → 6.04|14.67 → 12.32|6216 → 6216|
|12,288|第二次|21.61 → 24.02|增加 11.1%|8/20|13.21 → 11.65|5.39 → 5.30|16.53 → 18.90|6248 → 6248|
|49,152|首次|76.73 → 71.50|减少 6.8%|17/20|57.04 → 49.00|21.83 → 22.11|51.17 → 49.77|6384 → 6384|
|49,152|第二次|71.32 → 69.54|减少 2.5%|16/20|53.34 → 50.53|21.89 → 21.35|48.49 → 47.42|6408 → 6408|
|98,304|首次|110.34 → 100.10|减少 9.3%|14/20|103.91 → 93.93|44.33 → 43.01|67.98 → 57.41|6380 → 6380|
|98,304|第二次|103.31 → 94.57|减少 8.5%|14/20|97.82 → 88.40|40.41 → 41.70|62.90 → 52.41|6408 → 6408|

50% 回调为分界，第二遍含重读、核验、编码与提交。各列分别取中位数。CPU 取进程时钟，峰值取进程 VmHWM，第二次包括前一次的峰值。共享主机波动明显，98,304 格首次的两轮分别为 102.04 → 97.12 和 120.13 → 124.56 ms，不能保证每一轮都加快。第二次候选在这个规模的最长轮询间隔为 49.68 ms，未证明响应时间改善。

12,288 格第二次在两轮都出现中位经过时间回退，CPU 用时却有 17/20 对下降。另给两个版本的临时副本增加文件提交计时，单独跑 20 对第二次，三站提交合计中位数为 4.77 → 4.39 ms，提交以外 14.02 → 12.03 ms，整次 18.57 → 16.47 ms。这组未复现回退，不能用它替代正式结果或断定原因。原始数据中的两项探索实验和附加计时均不并入正式统计。

## 数据与失败边界

- 三个规模共 159,744 格，独立解码三组基线的 150,345 点，9,399 个本地全零缺测格不生成点。对照双方首次、第二次的完整 PLY 字节、元数据和进度序列。计时各次还逐个核对完整 PLY 的 SHA-256、源文件前后摘要及清单。两轮换临时目录后，头注释包含的路径摘要会变化，点体摘要与原始输入摘要仍相同。
- 每站分别验证原姿态、米制双精度、本地三坐标、原始格序号、强度和显示码。世界坐标按原值、(2−y, x−1, z−3)、(650000.125+x, −4500000.25−z, 9.5+y) 独立核算，包括变换到原点的有效点。四列无 RGB，七列保留部分通道为零的颜色，按 Cyclone 约定将全零 RGB 记为缺色，显示值为灰色。含 20,048 个有效零强度点和 44,546 个有色点，另含整站恒定强度、整站缺色。
- 两种记录宽度 62、90 字节各测首次满块前一条、刚好满块、后一条，6/6 一致。第二站第 23 行的 9 组异常诊断与基线完全相同，含超长、截断、缺列、非有限值、范围错误。4,096 字节物理行的 LF、CRLF 和末行无换行 3/3 接受。
- 在 0%、22%、50%、75%、98%、100% 由回调正常取消，6/6 返回取消状态且错误文本为空，未留图层或文件。源文件不变，6/6 换新临时工作目录重试一致。回调拒绝到返回是核心清理时间，未测试桌面按钮。
- 基线和候选均通过[现有原生测试](../../native/tests/PtxImportTests.cpp)，包括 44 种异常、5 次取消、同长度同时间戳的源变化和重试。共用记录函数的[文本导入测试](../../native/tests/TextPointImportTests.cpp)通过。另用原有 [XYZ/CSV 驱动](rc80-scan-import-performance-2026-12-28.cpp)和[脚本](rc80-scan-import-performance-2026-12-28.py)，自动 XYZ、双标志 CSV 各 8,192 行，结果、元数据、进度与工作 PLY 摘要对照 RC82 一致，未重测其性能。

## 复跑主要对照

在含 RC82 历史的候选检出目录使用 Bash、现有 Qt 6.8.2 头文件与库、GCC 14 和 Python 3.12。将 `QT_HEADERS` 指向含 QtCore 的头文件根目录。下列命令把两版源和计时副本分开，所有测试都使用合成文件。运行中断或断言失败时保留错误信息，重新计时请记录两个完整序列。

```bash
set -eu
b=00fb0fd7ba75110b622913657c4006be38418716
s=docs/validation/rc83-ptx-import-performance-2026-12-28
: "${QT_HEADERS:?set to the Qt 6 include directory}"
d=$(mktemp -d)
mkdir "$d/old"
for f in PtxImport.cpp PtxImport.h TextPointRecord.h
do
    git show "$b:native/src/$f" > "$d/old/$f"
done
flags=(-std=c++20 -O2 -DNDEBUG -fPIC -I"$QT_HEADERS" -I"$QT_HEADERS/QtCore")
build() {
    g++ "${flags[@]}" -I"$1" "$2" "$s.cpp" -l:libQt6Core.so.6 -o "$d/$3"
}
build "$d/old" "$d/old/PtxImport.cpp" before
build native/src native/src/PtxImport.cpp new
python3 "$s.py" instrument "$d/old/PtxImport.cpp" > "$d/old/profile.cpp"
build "$d/old" "$d/old/profile.cpp" profile
python3 "$s.py" baseline "$d/before" "$d/profile" > "$d/profile.json"
python3 "$s.py" controls "$d/before" "$d/new" > "$d/controls.json"
python3 "$s.py" compare "$d/before" "$d/new" > "$d/series1.json"
python3 "$s.py" compare "$d/before" "$d/new" > "$d/series2.json"
python3 "$s.py" commit_probe "$d/old/PtxImport.cpp" > "$d/old/io.cpp"
python3 "$s.py" commit_probe native/src/PtxImport.cpp > "$d/io.cpp"
build "$d/old" "$d/old/io.cpp" t1
build native/src "$d/io.cpp" t2
python3 "$s.py" commits "$d/t1" "$d/t2" > "$d/commits.json"
for src in "$d/old" native/src
do
    g++ "${flags[@]}" -I"$src" "$src/PtxImport.cpp" native/tests/PtxImportTests.cpp -l:libQt6Core.so.6 -o "$d/test"
    "$d/test"
done
g++ "${flags[@]}" -Inative/src native/src/TextPointImport.cpp native/tests/TextPointImportTests.cpp -l:libQt6Core.so.6 -o "$d/text"
"$d/text"
python3 - "$d/series1.json" "$d/series2.json" <<'PY'
import json, statistics, sys
from pathlib import Path
for a, b in zip(*(json.loads(Path(p).read_text()) for p in sys.argv[1:]), strict=True):
    assert (a["source_sha256"], a["mode"]) == (b["source_sha256"], b["mode"])
    assert [i["body"] for i in a["digests"]] == [i["body"] for i in b["digests"]]
    pairs = a["samples"] + b["samples"]
    for m in ("wall_ms", "cpu_ms", "validate_ms", "write_pass_ms", "rss_KiB"):
        print(a["cells"], a["mode"], m,
              *(statistics.median(p[key][m] for p in pairs) for key in ("old", "new")),
              sum(p["new"][m] < p["old"][m] for p in pairs))
PY
printf 'Results in %s\n' "$d"
```
