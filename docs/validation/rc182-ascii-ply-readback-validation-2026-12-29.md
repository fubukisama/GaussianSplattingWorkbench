# RC182 · 如何定位 ASCII PLY 复制后的重读错误

原坐标导出保留选中记录的原始字节。复制成功后仍要重开副本，尤其是原件含空行、数值异常或列表属性时。请保留原件和已有工程，分别检查原件与副本。在含 `plyfile` 的可信 Python 环境中，从源码根目录运行[只读检查](../../scripts/check_ascii_ply_records.py)。

```sh
python -I -B scripts/check_ascii_ply_records.py "original.ply"
python -I -B scripts/check_ascii_ply_records.py "filtered.ply"
```

命令只读所选文件，向标准输出打印 JSON。行号 `line` 包含头部及空行，`vertex` 是当前文件中从 1 开始的非空顶点序号。筛选后两者都可能改变。优先核对 `property` 和相邻记录，用可信来源另存新副本再重开。避免在原件上改行、补零或删除问题记录。

|结果|含义|
|---|---|
|0 · `plyfile_parsed`|解析器读完声明记录。仍需原生重开核实。|
|2 · `plyfile_issue`|首个解析问题。`invalid_value` 指向格式有误的值，`short_row` 表示该属性缺值。文件已结束时 `missing_row` 保留期望序号，行号为空。|
|3 · `not_checked`|如超出范围、格式不适用或依赖缺失。不能据此判断文件损坏。|

只适用于单一 vertex 元素的 ASCII 1.0 小文件，最多 8 MiB、10 万顶点、64 个属性、其中至多一个列表，头部最多 256 行、每行含换行最多 65536 字节。支持 LF、CRLF 和末行无换行。只在内存中跳过空白数据行并保留行号映射，属性值由公开的 `PlyData.read` 读取。它与 Qt 对整数拼写、空白和多余字段的容错可能不同。工具不判定 XYZ 是否齐全、有限性、量测有效性、网格、扩展或应用可导入性。二进制请直接用原生读取器。

## 实测

基线 [RC181](rc181-ascii-row-filter-audit-2026-12-29.md) `a833f24221f7d590b514e20fb91fa21a1b941fbf`。7 份五行合成源各删除第 4 个顶点，经 `writeFiltered` 和原坐标 `exportModelFile` 生成 14 份副本，逐字节与预期相同。下表涵盖全部 9 次原生重读拒绝，两个出口的副本结果一致。

|末条记录|导入预检|原生加载器|只读检查的原件 → 副本|
|---|---|---|---|
|`5 bad`|笼统报不完整|无效数值|第 16 → 13 行，y|
|`5 bad 0`|通过|无效数值|第 16 → 13 行，y|
|`4 0 0 2 4`|笼统报不完整|列表截短|第 13 → 12 行，samples|

每项的顶点序号为 5 → 4。21 次 `inspectPly` 均能读头，`inspectPlyForImport` 通过 15 次，`load` 与 `visitSourceGeometry` 均接受 12 份合法文件，包括 ASCII 空行、合法列表、大小端二进制列表。四种 RC181 对照的源与副本 SHA-256 完全复现。加入独立检查后全部 21 份的原生结果及文件字节均保持不变。另测 7 项，包括空列表、缺整行、CRLF 和超出范围。合计 28 次命令结果全部符合预期，其中 7 次可解析、11 次报告问题、10 次明确未检查。

## 复跑

[机器记录和散列](rc182-ascii-ply-readback-validation-2026-12-29.json) · [重开探针](rc182-ascii-ply-readback-validation-2026-12-29.cpp) · [用例](rc182-ascii-ply-readback-validation-2026-12-29.py) · [导出探针](rc177-binary-row-filter-throughput-2026-12-29.cpp)

Linux CPU，Python 3.12.16，plyfile 1.0.3，NumPy 2.3.5。复用 RC180 洁净构建中与 RC181 相同的 native 树 `d2cf0fdbe39ee713d46662365ea3ac7c4975814e` 和导出探针。按 `gsw_native_tests` 编译和链接参数分别用上述两个探针替换 `WorkspaceDocumentTests.cpp` 入口，保留其余对象，生成 `filter` 和 `readback`。本次只新编译了重开探针。以下命令可省略最后一项，仅复跑原生对照。

```sh
python -I -B docs/validation/rc182-ascii-ply-readback-validation-2026-12-29.py ./filter ./readback scripts/check_ascii_ply_records.py
```

默认导入、导出、掩码和容错未变。未重建整套应用，未验证 Windows、可见界面、GPU 或实际扫描文件。未发布、未安装。
