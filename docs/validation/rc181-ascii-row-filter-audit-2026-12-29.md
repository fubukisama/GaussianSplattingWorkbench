# RC181 · ASCII PLY 按源行筛选

**继续采用 [RC180](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1d5103e09b66dea51aa64968fe49aed6e242fe11)。** 本次只增加复核工具和证据，实验改动已撤回。[逐轮数据与 SHA-256](rc181-ascii-row-filter-audit-2026-12-29.json) · [配对运行器](rc181-ascii-row-filter-audit-2026-12-29.py) · [Qt 判空检查](rc181-ascii-row-filter-audit-2026-12-29.cpp)

## 实测

在同一份 5,911,179 字节、98,317 行的合成 ASCII PLY 上，每个入口交替运行旧新、新旧、旧新、新旧四对。每次启动独立进程，计时仅覆盖实际原生调用。各列为旧版 → 实验版的中位数。RSS 是各次进程内存峰值的中位数。

| 入口 | 保留行 | 经过时间 ms | CPU ms | RSS KiB | 耗时较短的对数 |
|---|---:|---:|---:|---:|---:|
| `writeFiltered` 稀疏 | 395 | 16.20 → 19.97 | 17.51 → 19.79 | 10,488 → 10,460 | 2/4 |
| `exportModelFile` 原坐标密集 | 86,027 | 28.31 → 24.44 | 25.93 → 24.25 | 11,520 → 11,508 | 3/4 |

实验前要求两个入口的经过时间和 CPU 时间各至少 3/4 对缩短，中位数各下降至少 5%，内存无明显增加，正确性对照全部一致。稀疏耗时中位数增加 23.3%，密集耗时中位数下降 13.6%。两种场景的 CPU 时间均仅 2/4 对缩短。稀疏实验版包含 35.71 ms 的慢轮，未剔除。样本不足以判定普遍回退，也不足以支持采用。

## 原路径和兼容边界

[RC80](rc80-scan-import-performance-2026-12-28.zh-CN.md) 处理 XYZ/CSV 导入，[RC126](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/afd82a6ccf7810ad7ff2ebce358fbfd116017b1d/docs/validation/rc126-crop-performance-2026-12-29.zh-CN.md)、[RC128](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c36ebc833dcd25852609042e40323c080ad8fd5c/docs/validation/rc128-ascii-parser-2026-12-29.zh-CN.md) 试验的是分块裁剪。[RC177](rc177-binary-row-filter-throughput-2026-12-29.md) 的批处理限固定宽度二进制。此次两个入口共享 [readAsciiRawRecord](../../native/src/PlyPointCloudLoader.cpp#L681)。该函数逐行追加原字节，空白物理行归到下一条非空记录，尾随数据另行复制。

- 普通原坐标筛选没有逐字段分词。旧代码为判断空行调用 `line.trimmed()`。QtCore 探针发现全部 98,317 条非空记录的裁剪结果都有单独存储。改用 `QByteArrayView(line).trimmed()` 判空，在 65,536 种双字节组合和这份输入上结果相同。单测判空较快，完整调用仍要逐行读取和提交文件。
- 每轮核对完整输出、源文件摘要和进度。22 组小对照全部一致，包括 CRLF、制表与垂直空白、行末无换行、长行、尾随空白、列表、未知类型、缺行、全删及掩码长度错误。原坐标导出在进度 41 取消后同名重试成功，进度 99 取消保留旧目标。`writeFiltered` 无取消参数。实验版原生 Qt 字段保留用例 1/1 通过。
- **原样导出成功不代表每个数值字段都有效。** 两版会拒绝不支持的标量或列表类型、缺少整条记录等情况。但已声明 XYZ 的非空行 `5 bad`、列表声明两个值却只给出一个值的非空行，在本次两个原样入口均被照抄。应保留原件，另核字段完整性。本轮未变更这些行为，未验证变换烘焙或其他读入器。

## 复跑

Linux x86-64、GCC 14.2、Qt 6.8.2。沿用 RC180 的 `gsw_native_tests` CMake/Ninja 规则，以 [RC177 探针](rc177-binary-row-filter-throughput-2026-12-29.cpp) 替代 `WorkspaceDocumentTests.cpp` 入口。探针与两份 `PlyPointCloudLoader.cpp` 编译参数末尾追加 `-O2`，其余依赖相同。实验副本仅替换上述判空表达式。以下在源码根目录执行，`S` 指向同版 SDK 的 usr 目录，`L` 指向 Qt 库目录，两个探针路径分别指向原版和实验版。

```sh
/usr/bin/c++ -O2 -std=c++20 -fPIC -I"$S/include/x86_64-linux-gnu/qt6" -I"$S/include/x86_64-linux-gnu/qt6/QtCore" docs/validation/rc181-ascii-row-filter-audit-2026-12-29.cpp -L"$L" -lQt6Core -o phase
python3 -I -B docs/validation/rc181-ascii-row-filter-audit-2026-12-29.py "$OLD_PROBE" ./phase
python3 -I -B docs/validation/rc181-ascii-row-filter-audit-2026-12-29.py "$OLD_PROBE" "$EXPERIMENT_PROBE"
```

只测 Linux CPU 合成输入。未重建主程序，未测 Windows、实体设备、图形界面或真实扫描。未发布或安装。
