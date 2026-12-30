# RC91 · 把 E57 站核对与已保存文本图层合在同一工程中验证

[累计 RC84](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6e9c9b21c10cab2964f0dabdf50f3a449c94ab52) 为第一父，[RC87 工程检查](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6e619030372542c63c9829373d8a2ed5028df13e)、[RC86 官方格式验证](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2bd0acda5b4cfb1fb7d4eb1ccc6ace12026209f5) 分别为第二、第三父。共同基线为 [RC82](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/00fb0fd7ba75110b622913657c4006be38418716)。与 RC84 相比，唯一产品代码差异在 [WorkspaceDocument.cpp](../../native/src/WorkspaceDocument.cpp)。它在载入清单、保存工程和保存清单时核对 E57 站记录、工作 PLY 布局和点数，包括隐藏站。三语变更日志各保留两项已有入口及本次修复。

[实测回执与摘要](./rc91-cumulative-2026-12-28.json) · [混合工程驱动](./rc91-cumulative-2026-12-28.cpp) · [CLI 对照](./rc91-cumulative-2026-12-28.py) · [文本图层使用说明](../TEXT_POINT_IMPORT.md)

## 遇到拒绝时

保留单文件工程、链接清单、工作文件、旧版本和原始 E57。按提示核对出错路径，从可信备份放回**该工程对应的原工作 PLY** 后重试。同名或相同点数不能证明是同一站。无法核实时，从保留的原始 E57 另建工程，单独核对删点、姿态与显示设置。已有错站包仍会拒绝，程序不搜索相邻目录、不替换或补签旧记录。已核对的正常旧单文件工程可以在没有原始 E57 时重开。

**边界**　本版没有为 E57 的工作 PLY 增加整文件摘要。相同站记录、布局和点数下的数据体替换不能靠这项检查排除。原有删点绑定校验照常执行。不要用本版回存 [RC88](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fe466a35de4ee67cb2227f4216c78dd18e86ad70/docs/validation/rc88-e57-payload-identity-2026-12-28.zh-CN.md) 或 [RC89](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/aa0de131458c32210281005b65d2190beb9ca882/docs/validation/rc89-e57-payload-performance-2026-12-28.zh-CN.md) 的实验包，旧格式另存有丢失新绑定字段的风险。请保留原包，使用对应版本核对。RC91 没有直接验收这两个实验格式。并发写入及校验后的变更也不在本次保证范围内。

## 从官方 E57 到单文件工程

Linux x86-64，GCC 14.2，C++20，`-O2 -DNDEBUG -fPIC`，Qt 6.8.2，Python 3.12.16。复用 [RC86 依赖记录](./rc86-e57-compatibility-2026-12-28.zh-CN.md)中的官方 libE57Format 3.5.0 静态库和 Xerces-C 3.2.4。重新核对 vcpkg 固定归档 SHA-512、六个 Debian 包摘要、QtCore 与 Xerces 动态库和静态库 SHA-256。重编 E57Import、字段测试、官方写入器、工程验证驱动、合并的 WorkspaceDocument 与 moc、TextPointImport，重链无窗口测试。复用未变的工程与导出等依赖对象。

- 原生字段测试通过。3 个有效输入、6 站共 36,017 条记录，4 条坐标无效，实际输出 36,013 点，逐点核验坐标、强度、颜色、有效位及顺序。覆盖同名、球坐标、旋转和平移、跨块、有效零、缺测、无传感器字段。2 次错误和 10 次取消均无残留，在相同目录重试 12/12，5 份输入摘要不变。新生成回执与 RC86 相同。
- 复用 [RC87 驱动](./rc87-e57-project-roundtrip-2026-12-28.cpp)从原生 API 新建并移动链接工程。对照程序实际链接 RC84 的工程对象，参数 `rc82` 只是驱动的旧行为分支名。候选链接 RC91 新编对象。让两版依次处理同一批数据，RC84 先生成两份正常归档及两份错站归档。另用标准库打开这 4 份 ZIP，核对 10 个图层，恰好两处站 GUID 不匹配。一处同名，另一处均为 1,617 点。

| 场景 | RC84 | RC91 |
|---|---|---|
| 缺少第一站仍打开链接工程 | 2/2 | 0/2 |
| 另一站放在第一站路径仍能打开 | 2/2 | 0/2 |
| 打开后放错文件仍能打包 | 2/2 | 0/2 |
| 旧错站归档能打开 | 2/2 | 0/2 |
| 正常旧归档可打开，找回原站可重试 | 2/2 | 2/2 |

拒绝后原有打开状态、链接清单、目标及四份旧包均保留。缺少可选 `rgbMaximum` 的旧记录仍可读。普通无站标注 PLY 可单独导入，不能代替工程记录中的站。三站样本各有 4、3、2 个点，前两站各删 1 点，取消保存未发布，重试后移动单文件包并重开。实调 `exportModelFile` 再导入，留下 3、2、2 点，有效强度各 1、2、0 个。两版三份输出逐行和 SHA-256 一致。

## 专项交叉验证

1. 载入保存过两个文本图层的单文件工程。活动层已保存删除两点。附加三站后仍选中原文本图层，第一站隐藏。未保存时无可复制的新标识。
2. 依次模拟隐藏站工作文件缺失、同名站放错和正常取消。三次均未生成目标，当前工程的图层状态不变。找回原件后在同一新目标显式保存，重开保留五层 ID、站记录、文本属性、可见性与删点。
3. 移动副本，核对包内三站的 PLY 摘要及站声明。原包、新包和移动副本的实际 `--saved-layer` 导出各为 8 行，三份 CSV 哈希相同。交叉使用旧、新标识 2/2 拒绝，无输出。原件摘要不变。

## 兼容与复跑

- [RC84 图层切换](./rc84-cumulative-2026-12-28.zh-CN.md)仍为 8、10、10 行。RC81 同层不同版本仍为 10、8 行。单文件往返 8 组、普通 XYZ/CSV 16 份不变，单文件 20 项和历史快照 25 项未发布控制通过。写入中取消后重试为 32,766 点。未采信外部历史路径。
- [文本解析回归](./rc82-cumulative-2026-12-28.zh-CN.md)合法 15/15、错误 18/18、混合列 5/5、取消 10/10、重试 2/2。两遍间等长改动仍拒绝。每组 32,768 点，相对 RC79 的 24 对元数据、进度及工作 PLY 一致，结果也与 RC84 一致。解析器未改，本轮只据此判定正确性。按 [RC85 结论](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ada300b4545717da73373a7d44fe6eb45ca8b1d6/docs/validation/rc85-ptx-perf-confirmation-2026-12-28.zh-CN.md) 保留原 PTX 读取器。
- RC62–68、70、72–79、82、84 共 18 份合成锁定计划及各自搬移副本严格重开。每份 18 项来源指纹、4 个待执行项、0 次尝试、27 个文件保持不变。来源、尺度派生和照片错配均拒绝。旁文件 5 项与评价 4 项合计 9/9。复用已核对的 Full Mip 选用探针，7/7 正常，7/7 错迭代和 26/26 其他异常拒绝，522 个文件摘要不变。单模型定尺度不能重绑融合质量，控制点重准备仍隔离。

使用 [RC86](./rc86-e57-compatibility-2026-12-28.zh-CN.md#复跑) 与 [RC87](./rc87-e57-project-roundtrip-2026-12-28.zh-CN.md#复跑) 中的编译方式，确保 RC84 对照和 RC91 候选各用配套的头文件、工程对象与 moc。新增混合工程探针替换 RC87 的驱动源码，保留同版工程、E57 和 Qt 依赖。[RC79 样本程序](./rc79-linked-attribute-export-2026-12-28.cpp)使用当前 TextPointImport 和工程单元。在仓库根目录用以下命令运行，三个程序分别为 RC79 样本生成器、本次混合探针和 RC86 的官方格式写入驱动。

```sh
python3 -B docs/validation/rc91-cumulative-2026-12-28.py ./history-probe ./mixed-probe ./e57-probe scripts/export_text_point_attributes.py
```

本次核对隔离源码子集 276 个文件和新增两份驱动。静态翻译检查覆盖 1,069 条消息、3,112 项目录。复用 RC84 主窗口和导出对话框对象，与新工程单元局部链接，确认站接纳和图层标识方法均有定义。CMake 3.31.6 配置停在第 34 行的必需组件 Qt6Svg，另有 XKB 和 Vulkan 头缺失提示。没有完整链接应用、运行 CTest、GUI、剪贴板、Windows、GPU、真实扫描仪或训练。测试仅使用合成数据，未安装或发布。
