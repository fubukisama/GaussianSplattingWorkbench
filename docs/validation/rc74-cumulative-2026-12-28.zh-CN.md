# RC74 累计验收 · 文本点云首行与可移植工程

[RC73 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a152d5694d41158ebc40a57c733e99a17559c215) · [扫描修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e572b64d771b528d64066c403a382e76a6e00b8a) · [独立验证](rc74-scan-2026-12-28.zh-CN.md) · [本轮结果和 SHA-256](rc74-cumulative-2026-12-28.json)

**对无表头的 XYZ、CSV，先核对预览中的第一条记录与原文件行号。** 首条记录全部由缺测标记或非有限值组成时，RC74 会保留该行并检查坐标，阻止只导入后半部分。确有列名才应手选首行为表头。旧工程若可能曾跳过记录，请先保留原工程和原始文件，核对点数、列顺序与来源，再用核实过的独立副本重新导入并另存。程序不会猜测缺测坐标、删除输入行或自动修补旧工程。

第一父为累计 RC73，第二父为扫描修复，公共祖先为 [RC73 独立路径修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/cca89717b54bf2693ab81a1df336cbc373be7c25)。相对第一父，产品改动只有 [TextPointImport.cpp](../../native/src/TextPointImport.cpp)，另合入[测试](../../native/tests/TextPointImportTests.cpp)、验证材料和三语日志。保留 [RC73 相机旁文件保护](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.zh-CN.md)，未引入其他并行候选。

## 自动表头与纠正副本

对两版分别重编文本实现及测试。原测试链接原实现通过。新增测试链接 RC73 时在首行检查退出 2，链接 RC74 后通过。另用[无窗口程序](rc74-cumulative-2026-12-28.cpp)逐项比较相同三个记录的输入，后两条均合法且包含原点。

| 无表头首行 | RC73 | RC74 | 新文件名的合法对照 |
|---|---|---|---|
| 三列 NaN 的 XYZ | 跳过首行，生成 2 点 | 第 1 行拒绝 | 2 点 |
| 四列空 CSV | 同上 | 第 1 行拒绝 | 2 点 |
| 七列 NaN 的 CSV | 同上 | 第 1 行拒绝 | 2 点 |
| 制表符分隔 NaN、NA、-、N/A | 同上 | 第 1 行拒绝 | 2 点 |
| inf、-inf、+inf | 同上 | 第 1 行拒绝 | 2 点 |

5/5 均无部分工作文件、未修改输入。结果 JSON 中的 0 表示没有发布点云。合成对照已知两条有效记录，重试 5/5，原点保留。普通自定义列名仍可自动识别，显式选定真实表头的厘米样例亦通过。未扩展任意文字、混合标签的判断。[格式说明](../TEXT_POINT_IMPORT.md)中的列映射与单位规则不变。

## 工程与米制输出

- [旧式工程脚本](rc74-scan-2026-12-28.py)在同一组 CSV、PTX 上分别写出 RC73 与 RC74 的 JSON 工程，由 RC74 重开 2/2，工作 PLY 2/2 逐字节一致。执行两次米制导出，脚本输出和[独立记录](rc74-scan-2026-12-28.json)完全相同。
- [单文件工程复核](rc74-cumulative-2026-12-28.py)通过真实 `inspect → convert → adoptTextPointCloud` 和 `readCyclone → adoptPtxStations` 建立四图层工程。用两版各保存一个新 `.gsw`，复制到中文、日文和空格目录，再用 RC74 新进程打开 2/2。各工程的图层 ID、点数、元数据、强度显示选择与工作 PLY 摘要均对应保存前。原工程、迁移副本和输入字节未变。两版对应的 4 份 PLY 全部字节相同。
- 从候选包按重开后得到的摘要取出四份工作 PLY，以 `native/worker/scale_constraints.py --model` 的 `inspect` 与 `create-version` 实际生成米制副本。XYZ 均为双精度，按明确给定的合成基准核对。4/4 源 PLY 归档完全一致，非 XYZ 字段逐项字节相等。

| 合成图层 | 点数 | 明确给定的 1 m 对应源数值 | 非 XYZ 字段 | 核对重点 |
|---|---:|---:|---:|---|
| 毫米 CSV | 3 | 1000 | 10 | 0、黑色、缺色及缺强度 |
| Cyclone ASCII PTX | 2 | 1 | 14 | 缺测格、格号、局部坐标、变换一次与站姿注释 |
| 六列 XYZ | 2 | 2 | 7 | 无表头，保留原点和 RGB。输入单位未知，比例由合成约束指定 |
| 显式厘米表头 CSV | 3 | 100 | 3 | Z、X、Y 重排，0、缺强度及有效标志 |

PTX 原测试通过，含 44 个异常样例和 5 次取消。另将新文本单元链接到 CSV 与 Full Mip 双图层探针，保存、迁移、重开通过，取消保存时两份已有归档不变。该探针首次链接缺缓存和预算对象，补入既有 MeshCache、PointCloudCache 与资源预算库后通过，未改产品代码。

## 兼容回归与边界

- RC62 至 RC68、RC70、RC72 的已存合成计划及新建 RC73 合成计划，共 10 份。原位 10/10、整组搬移 10/10 严格重开，每份 18 项来源指纹、计划摘要、4 个待执行任务保持不变，尝试次数 0。异源求解器、错误派生和照片变化 3/3 拒绝。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)保持独立，旧成对标签仍需复核，不得改写指纹及检查点。
- 普通 2DGS 和 3DGS 旧交付 6/6 复用，8/8 错配拒绝后在副本中整组备份并重试通过，新交付及二次复用各 14/14。搬移后的两种普通归档均可重导出，578 个原合成文件不变。Full Mip 选择 7/7，错迭代拒绝 7/7，缺失或错配拒绝 26/26，522 个文件不变。仅模型定尺度仍不支持 Full Mip 重绑。
- 旁文件与[几何评价](rc72-cumulative-2026-12-28.zh-CN.md)选测 7/7，无失败或跳过。相机保留路径拒绝写入后无窗口工程可重开，另目录同名报告仍可用。覆盖分批读网格、搜索、取消和同目标重试，未重测内存峰值。桌面手动另存仍应避开保留名。

## 复跑

Linux x86-64，GCC 14.2，Qt 6.8.2，Python 3.12.16，NumPy 2.3.5，plyfile 1.0.3。实际核对 142 份选用文件与两份旧版源单元。编译采用 `-std=c++20 -O2 -fPIC -ffunction-sections -fdata-sections`。旧版、候选分别编译各自的 TextPointImport.cpp，另编译 PtxImport.cpp、原生测试及两套探针。探针分别链接对应文本对象和 PTX、WorkspaceDocument 及其 moc、CameraDatasetInfo、工程包与 ZIP 静态库、Qt Gui 与 Core，使用 QCoreApplication。未链接旧文本库替代新对象。

在源码根目录运行。第一行的两个程序来自[旧式探针](rc74-scan-2026-12-28.cpp)，第二行的两个来自[单文件探针](rc74-cumulative-2026-12-28.cpp)。每行依次传入链接 RC73、RC74 导入单元的程序。

```sh
python3 -B docs/validation/rc74-scan-2026-12-28.py ./scan-before ./scan-after native/worker/scale_constraints.py
python3 -B docs/validation/rc74-cumulative-2026-12-28.py ./portable-before ./portable-after
```

复用[先前核验的无窗口组件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)。当前环境仍缺 CMake、CTest、E57Format 和部分 Qt 开发组件。未做完整构建、E57 读取、真实扫描、Windows、GUI、GPU、训练、安装或发布。合成结果不能证明现场精度。
