# RC82 累计验收 · XYZ 与 CSV 导入

[累计 RC79](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/190b5ed83e183caf4886ba35b7bc91eac3ebd850) · [独立 RC80](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/7203de88d112e15267362a87a0c68ae3b468998b) · [共同祖先](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/699eff294146ea3c17283343ad5deabf8bcb3962) · [本轮逐次计时、回执及哈希](rc82-cumulative-2026-12-28.json)

相对累计 RC79，生产改动只涉及[原生文本读取器](../../native/src/TextPointImport.cpp)和[数字转换参数类型](../../native/third_party/cloudcompare-ascii/AsciiColumns.h)。复用有界读行缓冲区，普通行按字段视图解析，含引号行继续走原有解析器。预览、默认列、双精度、显式有效标志和两遍源文件核对保持原约定。三语更新日志保留双方记录。未合入 RC81。

## 本轮对照

同一 Linux CPU 环境，Qt 6.8.2，GCC 14.2，C++20。两个版本均重新编译。各组使用相同的 32,768 点合成输入，先核对一次，再按旧新、新旧交替 6 对。表中是中位数，方括号为全部 6 次范围。24 对中各组均为 6/6 新版耗时更短。

| 导入 | RC79 毫秒 | RC82 毫秒 | 耗时下降 | CPU 毫秒 | 峰值 RSS KiB |
|---|---:|---:|---:|---:|---:|
| 首次 XYZ | 422.4 [389.7–568.9] | 103.9 [85.7–122.6] | 75.4% | 412.7 → 102.3 | 7220 → 7104 |
| 首次 CSV | 417.8 [371.7–556.9] | 107.2 [98.6–110.2] | 74.3% | 407.4 → 104.0 | 7186 → 7176 |
| 再次 XYZ | 124.3 [113.7–189.6] | 90.3 [86.1–95.9] | 27.3% | 121.9 → 88.1 | 7364 → 7360 |
| 再次 CSV | 150.7 [132.3–211.0] | 115.2 [94.9–126.1] | 23.5% | 147.5 → 112.6 | 7290 → 7314 |

- 首次指新进程首次导入，再次指在同一进程完成并释放一次暂存后计时第二次导入。测量[桌面入口](../../native/src/TextPointWindow.cpp)调用的 `inspect` 与 `convert`，包括工作 PLY 提交，排除数据生成、校验、界面交互及图层接收。文件缓存已受造数与核验影响。CPU 调度和分配器状态可造成波动。Linux `VmHWM` 为进程累计峰值，RSS 没有稳定下降。
- XYZ 无表头，默认六列，保留未知单位。CSV 有 BOM、CRLF 和毫米表头，含 16 位 RGB、原始强度及两个显式有效位。两组在旧新版本首次及再次运行的工作 PLY 分别为 **1,704,228 和 2,032,021 字节**，四份输出直接逐字节一致。所有计时轮次均比较 PLY 与原文件 SHA-256、元数据、列数、返回状态及完整进度序列。两组哈希及元数据也与独立 RC80 同规模数据一致。
- [独立 RC80 报告](rc80-scan-import-performance-2026-12-28.zh-CN.md)与[原始轮次](rc80-scan-import-performance-2026-12-28.json)原样保留。其首次三档共 36/36 对更快，98,304 点再次导入为 11/12 对更快，XYZ 和 CSV 中位耗时分别下降 21.6% 与 24.4%。仅复用缓冲区的探索版本曾有再次 CSV 中位耗时增加 4.0% 的情况。上述数字与本轮分别统计。

## 正确性和恢复

- 两侧均通过[同一组原生回归](../../native/tests/TextPointImportTests.cpp)。复跑 RC80 的 15/15 组合法及 18/18 组拒绝用例，覆盖 256 KiB 物理行上限、256 列、截断行、无效坐标、颜色、强度、缺测和标志。另在第 25 行分别放入含多种分隔符的合法引号字段、换用分号、坐标内混入分号、未闭合引号或多余列。前者正常，后四项均保留原错误和物理行号，未产生部分结果。
- 两遍分别按实际字节计算 SHA-256，写出前比较点数和全文摘要。另用[源文件改动探针](rc82-cumulative-2026-12-28.cpp)在 50% 回调改写合成源表末行的一个数字，文件等长。两版均检测到变化、拒绝提交且未残留暂存，重新预览后均读取到新坐标和新摘要。该用例同时启用文件状态检查，不能单独归因于摘要比较。
- 进度 0、25、50、80、100% 时请求停止共 10/10，工作区均无残留。两组正常重试逐点解码共 65,536 点。候选从停止回调到返回为 0.057–0.316 ms，不含等待下次轮询。再次导入时，各轮最大轮询间隔的中位数 XYZ 为 2.48 → 2.64 ms，CSV 为 2.18 → 2.52 ms。轮询频率不变，不能据此承诺更快的按钮响应。
- 将新核心分别链接到[快照探针](rc79-linked-attribute-export-2026-12-28.cpp)和[单文件探针](rc78-attribute-text-export-2026-12-28.cpp)。单文件探针初次链接漏列 `ModelInteraction.o`，补入匹配对象后通过。用新转换的工作 PLY 跑[真实属性 CLI](../../scripts/export_text_point_attributes.py)，四份测试回执与累计 RC79 记录逐字节相同。可信快照保留 10 点及删点后的 8 点，25/25 项未发布，搬移后二层保留 32,768 和 32,766 点。单文件往返 8 组 56 点，普通输出 16 份不变，20/20 项未发布，另核对 4 份搬移副本。两类都验证写入中取消及重试。只有旧清单时仍不能证明历史工作 PLY 的身份。
- 原有 15 份锁定计划及新增 RC79 合成计划、各自迁移副本均严格重开（16 + 16），每份 18 项来源指纹、4 个待执行项不变，尝试次数为零。来源变更、派生结果不符、照片变更均拒绝。旁文件与评价选测 7/7，包括取消发布和重试。复用已核对源码的交付探针，Full Mip 选用 7/7、错迭代 7/7 与缺件或错配 26/26 均按预期，522 个文件摘要不变。该项只测已有选用行为。[Full Mip 留存预检](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1da32626590020faf729ab054153711ec207c8c6)和[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/59eb0ca9b26a09fc09ad15302066d16420e1a79a)仍各自独立。

## 复跑

在候选源码根目录使用 Python 3.11 以上版本和已具备的 Linux Qt 6.8 头文件、Core 库。`OLD` 指向上方累计 RC79 的独立源码根目录，`QT_HEADERS` 指向含 QtCore 的目录。使用与此次相同的[计时驱动](rc80-scan-import-performance-2026-12-28.cpp)及[累计核验脚本](rc82-cumulative-2026-12-28.py)。

```bash
set -eu
d=docs/validation/rc82-cumulative-2026-12-28
bench=docs/validation/rc80-scan-import-performance-2026-12-28.cpp
work=$(mktemp -d "$PWD/rc82-check-XXXXXXXX")
export TMPDIR="$work"
flags=(-std=c++20 -O2 -DNDEBUG -fPIC -ffunction-sections -fdata-sections -I"${QT_HEADERS:?}" -I"$QT_HEADERS/QtCore")
for v in old new
do
  inc=native/src
  if [ "$v" = old ]; then inc="${OLD:?}/native/src"; fi
  g++ "${flags[@]}" -I"$inc" -c "$inc/TextPointImport.cpp" -o "$work/$v.o"
  g++ "${flags[@]}" -I"$inc" "$bench" "$work/$v.o" -l:libQt6Core.so.6 -o "$work/$v"
  g++ "${flags[@]}" -I"$inc" -DREPEAT_TEXT_IMPORT "$bench" "$work/$v.o" -l:libQt6Core.so.6 -o "$work/repeat-$v"
  g++ "${flags[@]}" -I"$inc" native/tests/TextPointImportTests.cpp "$work/$v.o" -l:libQt6Core.so.6 -o "$work/test-$v"
  g++ "${flags[@]}" -I"$inc" "$d.cpp" "$work/$v.o" -l:libQt6Core.so.6 -o "$work/edit-$v"
  "$work/test-$v"
  "$work/edit-$v"
done
python3 -B "$d.py" "$work/old" "$work/new" "$work/repeat-old" "$work/repeat-new"
```

属性导出沿用[累计 RC79 的四组命令](rc79-cumulative-2026-12-28.zh-CN.md)，两个探针均需链接新的文本核心。锁定计划使用保留的合成样例，仓库内没有这些历史工作目录。未优化或测试 PTX。E57、实际 GUI、Windows、GPU、真实扫描、实际训练、完整构建与 CTest 均未验。未发布或安装。
