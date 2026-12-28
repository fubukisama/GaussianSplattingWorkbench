# RC75 累计验收 · 文本强度、裁剪与工程另存

[RC74 累计基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d274724b77a26f085cb5f64110825bc2537efe14) · [强度列建议修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d262be577947c213bf35866affe49b2318d93046) · [三语使用说明](../TEXT_POINT_IMPORT.md) · [实测与 SHA-256](rc75-cumulative-2026-12-28.json)

**有独立有效标志时，RC75 会把强度建议留空。手选强度列不会自动套用另一列的标志。** 请保存原表，按来源给出的标志定义，在独立副本中仅将确实无效的读数标为 `NA`。保留有效的 0，再通过“文件 → 导入文本点云（自选列）”选择原始测量列。如果旧工程曾把辅助列当成测量，或漏选了原始列，请对照原件重新导入并另存，勿覆盖旧工程。没有原始测量列时，无法由显示码还原强度。

合并第一父为累计 RC74，第二父是独立强度修复，公共祖先为 [RC74 扫描候选](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e572b64d771b528d64066c403a382e76a6e00b8a)。相对累计 RC74，产品代码只改 [TextPointImport.cpp](../../native/src/TextPointImport.cpp)。[自选列窗口](../../native/src/TextPointWindow.cpp#L134-L157)使用相同的预览、建议、转换和图层接收函数。验证覆盖这些数据入口，未运行图形界面。

## 首次导入与旧工程

分别重编两版实现和原生测试。原版测试链接 RC74 通过。新增测试链接 RC74 时在辅助列断言退出 2，链接 RC75 后通过。沿用[独立样例](rc75-scan-attributes-2026-12-28.zh-CN.md)重新实跑 10 组输入 × 两版，输出与[原对照记录](rc75-scan-attributes-2026-12-28.json)逐字节一致。

| 同一组三点中的有效强度数 | RC74 | RC75 |
|---|---:|---:|
| 仅有四种已知标志或显示码之一，4 组 | 每组错误计入 3 | 每组 0 |
| 唯一原始强度与显示码，正反两种顺序 | 每组漏选，0 | 每组 2 |
| 原始强度及有效性标志，默认选择 | 0 | 0 |
| 手选已标明缺测的原始强度，或普通强度列 | 每组 2 | 每组 2 |
| 仅坐标和 RGB | 0 | 0 |

只针对 `intensity_valid`、`e57_intensity_valid`、`gsw_point_intensity_code`、`gsw_e57_intensity_code` 的已知语义，保留手选。未检查任意厂商别名。重复列映射拒绝 20/20，提交前取消 20/20 无残留，换名重试 20/20，旧式 JSON 工程 20/20 按原选择重开。[原生 PLY 裁剪](../../native/src/SourceCropPly.cpp)保留的两行与前三点中的前两行逐字节相同，20/20 通过。一个裁剪样例经实际定尺度 CLI 按 1000 个源单位对应 1 m 生成米制版本，10 个非 XYZ 字段与归档原件保持不变。

## 独立核对另存与坐标导出

[附加样例](rc75-cumulative-2026-12-28.py)故意使用与重算显示码不同的普通显示值 34、0、152。新导入选择唯一测量列，保存 0、缺测、42，有效位 1、0、1，工作 PLY 的显示码为 1、0、255。交换列位置同样通过。裁剪后剩余的唯一有效强度是 0，最小值和最大值均为 0。

另有明确的合成标志 1、0、1，测量列为 0、73、42。默认不选强度。直接手选时，73 仍是一条有限读数，计入 3 条，裁剪后计入 2 条。用已核实的独立对照副本将中间值写成 `NA`，手选后计入 2 条，裁剪后计入 1 条。两份旧版误选或漏选工程也保持原有内容，没有自动纠正。

- 8 份合成工程通过 [WorkspaceDocument](../../native/src/WorkspaceDocument.cpp) 另存为新单文件 `.gsw`，复制到含中文、日文和空格的目录后由独立进程重开 8/8。图层 ID、强度显示状态、元数据、工作 PLY 摘要一致。原始 CSV、旧工程文件与被复制的包均未改变。
- 直接使用 [PLY 导出入口](../../native/src/PlyPointCloudLoader.cpp#L3272-L3279)，对应[模型导出器的 PLY 路径](../../native/src/ModelExport.cpp#L697-L705)。重开后 8/8 源坐标导出和 8/8 裁剪后毫米转米导出通过。核对单位、双精度坐标、字段类型和所有非 XYZ 字段字节。未执行整个裁剪 CLI 或桌面导出对话框。
- 普通 XYZ、CSV、显式厘米表头、Cyclone ASCII PTX 四图层工程，两版各写一份，搬移后重开 2/2，每份 10 点，4 份工作 PLY 逐字节一致。RC74 缺测首行五例在两版均拒绝。另有两份普通 CSV 与 PTX 旧式工程重开、两份米制导出均通过。PTX 原测试通过，含 44 个异常样例及 5 次取消。

## 兼容性与复核

- RC62 至 RC68、RC70、RC72 至 RC74 的合成锁定计划及迁移副本分别 11/11 严格重开，18 项来源指纹、计划摘要和每份 4 个待执行项不变。异源、错误派生与照片变动均拒绝，训练尝试为 0。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)继续独立，旧成对标签需按原件复核，保留旧指纹和检查点。
- 普通 2DGS、3DGS 历史合法交付复用 6/6，错配拒绝后在副本中整组备份重试 8/8，搬移后重导 2/2。完整 Full Mip 选择 7/7，错迭代 7/7 和缺件错配 26/26 拒绝。CSV 与 Full Mip 混合工程另存、搬移、重开和取消保护通过。仅模型定尺度仍不能重绑 Full Mip。
- [RC73 旁文件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.zh-CN.md)和 [RC72 几何及取消](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.zh-CN.md)选测 7/7，无失败、无跳过。桌面手动另存仍应避开保留文件名。未重测网格峰值内存。

Linux x86-64 CPU 合成数据，GCC 14.2、Qt 6.8.2、Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。核对 154 个选用文件及两份基线单元。两版导入模块与测试均以相同的 C++20、`-O2 -fPIC -ffunction-sections -fdata-sections` 编译。按[独立说明](rc75-scan-attributes-2026-12-28.zh-CN.md#复跑与限制)分别链接两版强度探针。另将[另存探针](rc75-cumulative-2026-12-28.cpp)与 ModelInteraction、PlyPointCloudLoader、ModelExport、坐标及相机、缓存及预算、质量契约、WorkspaceDocument 及其 moc、工程包、ZIP 和 Qt Core / Gui 组件一起链接。复用[先前核验的无窗口组件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)，不打开窗口。

从源码根目录执行，两个强度探针依次链接 RC74 和 RC75 版本。

```sh
python3 -B docs/validation/rc75-scan-attributes-2026-12-28.py ./scan-before ./scan-after native/worker/scale_constraints.py
python3 -B docs/validation/rc75-cumulative-2026-12-28.py ./scan-before ./scan-after ./resave
```

E57 字样仅用于文本列名。环境缺 CMake、CTest、E57Format 和部分 Qt 开发组件。未验证完整桌面构建、E57 读取、Windows、GUI、GPU、真实扫描或训练，未安装或发布。
