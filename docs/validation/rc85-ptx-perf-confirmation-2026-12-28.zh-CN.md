# RC85 · 多站 PTX 导入复核

**保留 RC82 的 PTX 实现。** 两个大站各测首次与再次导入，四组中仅一组通过预定标准。RC83 仍是独立实验，未实现预案中可选的 16,384 点切换逻辑。此分支只增加预案、复核驱动、数据和说明，无产品改动。

[测量前的预案提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/54e134966aebe88099359aaf9b37f89554a75baa) · [决策规则](rc85-ptx-perf-confirmation-2026-12-28.plan.zh-CN.md) · [C++ 驱动](rc85-ptx-perf-confirmation-2026-12-28.cpp) · [合成与逐字段核对](rc85-ptx-perf-confirmation-2026-12-28.py) · [完整 JSON Lines 记录](rc85-ptx-perf-confirmation-2026-12-28.jsonl)

[RC82 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/00fb0fd7ba75110b622913657c4006be38418716) 与 [RC83 实验](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a4fbd78537746b7061d871303e0d1ac01ffdc675) 均从固定源码重新编译。只测[桌面导入](../../native/src/ModelImportDialog.cpp)调用的 [readCyclone](../../native/src/PtxImport.cpp)，到返回各站暂存结果为止。原始文件保留完整双遍校验，遵循 [Cyclone ASCII PTX 约定](../PTX_SCANS.md)。

## 决策依据

- 262,144 格首次导入的实际耗时和 CPU 用时都仅 5/8 对更短，低于 6/8。第二次达到判据，但未修改的首遍校验耗时也出现明显波动，不能把全部差距归因于写出缓冲。
- 524,288 格首次导入的经过时间中位数 762.21 → 762.06 ms，配对降幅中位数 3.03%，仅 5/8 对更短。CPU 时间有改善，但经过时间未过关。第二次的两项时间均仅 5/8 对下降。首次调用观察到的最大进度回调间隔约 245 → 323 ms，保留这些慢样本。测试没有定位系统等待的具体原因。
- [RC83 历史记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4fbd78537746b7061d871303e0d1ac01ffdc675/docs/validation/rc83-ptx-import-performance-2026-12-28.zh-CN.md)中 12,288 格第二次的经过时间中位数从 21.61 增至 24.02 ms，增加 11.1%。本次从 18.13 降至 15.56 ms，减少 14.2%。两个原有规模的输入 SHA-256 与六个站的 PLY 点体摘要都与历史记录一致。方向相反，短任务耗时仍无稳定保证。旧轮次与本次分开统计。
- 预留的 65,536 格四列单站首次与第二次均为 5/8 对耗时下降。335,872 格混合三站的耗时与 CPU 四项均满足数值标准。这组支持继续保留实验，不改变大站未通过的结论。所有组的峰值 RSS 中位数差在 −2 至 +4 KiB 之间，未见明确内存收益。

## 完整分组

每行列出 RC82 → RC83 的中位数。降幅为每对分别计算 (旧 − 新) / 旧 后取中位数，与两列中位数之比不同。分数为 RC83 严格更短的对数。前四个场景共 80 对，最后两个独立场景共 32 对。保留全部 224 次计时，未按表现挑选轮次。不能用跨场景总胜数代替逐组判据。

|格数|调用|经过 ms|配对降幅 · 更短|CPU ms|配对降幅 · 更短|峰值 RSS KiB|
|---:|---|---:|---:|---:|---:|---:|
|12,288|首次|18.67 → 16.32|7.04% · 12/16|15.13 → 12.71|12.74% · 13/16|6212 → 6212|
|12,288|第二次|18.13 → 15.56|12.29% · 13/16|14.51 → 12.08|16.79% · 14/16|6252 → 6252|
|98,304|首次|113.34 → 102.24|11.60% · 7/8|106.50 → 96.08|11.43% · 8/8|6380 → 6380|
|98,304|第二次|109.16 → 98.65|8.55% · 8/8|102.62 → 91.55|9.80% · 8/8|6408 → 6408|
|262,144|首次|341.06 → 305.01|11.24% · 5/8|332.31 → 294.12|10.56% · 5/8|6272 → 6272|
|262,144|第二次|439.90 → 330.59|31.05% · 6/8|431.35 → 318.68|31.35% · 6/8|6356 → 6354|
|524,288|首次|762.21 → 762.06|3.03% · 5/8|706.66 → 589.95|9.85% · 6/8|6272 → 6272|
|524,288|第二次|653.77 → 598.51|12.69% · 5/8|640.58 → 588.41|12.14% · 5/8|6356 → 6356|
|65,536|首次|65.64 → 63.43|9.51% · 5/8|62.65 → 61.29|10.63% · 5/8|6272 → 6272|
|65,536|第二次|64.80 → 62.81|3.07% · 5/8|62.34 → 58.89|3.46% · 5/8|6352 → 6350|
|335,872|首次|443.24 → 349.42|20.67% · 8/8|423.28 → 335.21|19.90% · 8/8|6376 → 6380|
|335,872|第二次|427.03 → 399.54|9.32% · 6/8|413.08 → 365.99|10.81% · 7/8|6406 → 6408|

两边都使用 Linux x86-64、GCC 14.2.0、C++20、-O2 -DNDEBUG、QtCore 6.8.2 和 Python 3.12.16。首遍到第一次 50% 回调为止，次遍包括重读、核验、编码和工作文件提交。第二次调用前先在同一进程正常完成并释放第一次暂存。经过时间由 QElapsedTimer 测量，进程 CPU 由 std::clock 测量，Linux VmHWM 包含该进程前一次调用。进程创建、生成文件和外部校验在计时区间外，未清空系统缓存。共享环境中的等待和争用可能影响单次结果。

## 兼容性

- 六个文件共 12 个站、1,298,432 格，按原始行序解码 1,222,050 点，76,382 个本地 XYZ 全零的格保留为空洞。独立核对局部和变换后双精度 XYZ、扫描仪姿态、点矩阵、米单位、原始格号、有效性和显示码。235,933 点保留零强度，935,492 点有有效颜色。按 Cyclone 约定，七列的全零 RGB 表示无色，部分通道为零仍可有效。
- 每个场景先在同一路径对照全部工作 PLY 字节。每次计时核对结果、逐站元数据、进度序列和 PLY 摘要，导入前后核对原始 SHA-256。独立运行更换路径后，文件头中的路径摘要可能不同，跨目录可核对原始输入和点体摘要。
- 两版的[原生测试](../../native/tests/PtxImportTests.cpp)均通过，包括 44 组拒绝、5 次取消、两遍之间同长度同时间戳的内容变化与正常重试。脚本另核对 9 组第 23 行的拒绝文字、3 种恰好 4,096 字节的物理行，以及 0、22、50、75、98、100% 正常取消。6 次均未留下暂存或结果图层，随后重试均与正常结果一致。
- 只测合成 Cyclone ASCII PTX。实际扫描、冷盘、完整桌面构建、GUI 交互、Windows、GPU 和安装未验证。未发版。

## 复核方法

JSON Lines 第一行是异常与取消控制，随后依次记录场景、逐次计时和各组汇总。汇总数组依次给出旧中位数、新中位数、配对降幅中位数和新值更低的对数。要直接核对已有数据，可将下面最后一个 Python 区块的两个输入参数替换为本报告同名的单个 `.jsonl` 路径。复跑需要两个已固定提交的 Git 对象和候选文档检出目录。Bash 中将 `QT_HEADERS` 指向现有 Qt 6 头文件根目录。复跑结论只针对该次环境，历史记录保持不变。

```bash
set -eu
: "${QT_HEADERS:?use the Qt 6 include directory}"
base=00fb0fd7ba75110b622913657c4006be38418716
experiment=a4fbd78537746b7061d871303e0d1ac01ffdc675
s=docs/validation/rc85-ptx-perf-confirmation-2026-12-28
d=$(mktemp -d)
mkdir "$d/old" "$d/new" "$d/tmp"
export TMPDIR="$d/tmp"
flags=(-std=c++20 -O2 -DNDEBUG -fPIC -I"$QT_HEADERS" -I"$QT_HEADERS/QtCore")
for f in PtxImport.cpp PtxImport.h TextPointRecord.h
do
    git show "$base:native/src/$f" > "$d/old/$f"
    git show "$experiment:native/src/$f" > "$d/new/$f"
done
cmp "$d/old/PtxImport.h" "$d/new/PtxImport.h"
git show "$base:native/tests/PtxImportTests.cpp" > "$d/tests.cpp"
g++ "${flags[@]}" -I"$d/new" -c "$s.cpp" -o "$d/driver.o"
for v in old new
do
    g++ "${flags[@]}" -I"$d/$v" -c "$d/$v/PtxImport.cpp" -o "$d/$v.o"
    g++ "$d/driver.o" "$d/$v.o" -l:libQt6Core.so.6 -o "$d/$v-run"
    g++ "${flags[@]}" -I"$d/$v" "$d/tests.cpp" "$d/$v.o" -l:libQt6Core.so.6 -o "$d/$v-tests"
    "$d/$v-tests"
done
python3 -B "$s.py" controls "$d/old-run" "$d/new-run" > "$d/controls.json"
python3 -B "$s.py" primary "$d/old-run" "$d/new-run" > "$d/primary.jsonl"
python3 -B "$s.py" holdout "$d/old-run" "$d/new-run" > "$d/holdout.jsonl"
printf 'Results in %s\n' "$d"
python3 - "$d/primary.jsonl" "$d/holdout.jsonl" <<'PY'
import json
from pathlib import Path
from statistics import median
import sys

rows = [json.loads(s) for p in sys.argv[1:] for s in Path(p).read_text().splitlines()]
by_case = {"small":16, "previous":8, "large1":8, "large2":8, "middle":8, "mixed":8}
passed = True
for name, n in by_case.items():
    for mode in ("fresh", "repeat"):
        group = [r for r in rows if r.get("case") == name and r.get("mode") == mode]
        assert len(group) == 2*n+1
        for i, row in enumerate(group[:-1]):
            assert (row["version"], row["pair"]) == (("old","new","new","old")[i%4], i//2+1)
        values = group[-1]["summary"]
        gate = True
        for key in values:
            a, b = ([r["timing"][key] for r in group[:-1] if r["version"] == v] for v in ("old","new"))
            rates = [100*(x-y)/x for x,y in zip(a,b,strict=True)]
            gain, wins = median(rates), sum(x>0 for x in rates)
            assert values[key] == [median(a), median(b), gain, wins]
            if key in ("wall_ms","cpu_ms"):
                gate &= median(a) > median(b) and gain >= 5 and wins >= 6
            if key == "rss_KiB":
                gate &= median(b) - median(a) <= 256
        if name in ("large1", "large2"):
            print(name, mode, gate)
            passed &= gate
print("large_station_gate", passed)
PY
```
