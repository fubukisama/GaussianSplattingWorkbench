# RC77 累计验收 · 颜色与强度独立选列

[累计 RC76](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b1eed945d33bc2bab7ec0b7475f4de411605f197) · [独立颜色标志](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/26fb80b8a838f0d750eae0672dad1af99986adc2) · [中英日操作说明](../TEXT_POINT_IMPORT.md) · [逐例结果和 SHA-256](rc77-cumulative-2026-12-28.json)

**先确认来源规定 `1` 有效、`0` 无效，再用“文件 → 导入文本点云（自选列）”。** 颜色需选齐 R、G、B，强度需选原始测量列。两个标志均默认关闭。按需分别指定，不能把同一列分配给两个角色。无表头第七列若为颜色标志，请先取消该列的强度建议。编码不明时先核查来源。旧工程沿用保存时的解释，若当初把占位黑色当成了有效颜色，请保留旧工程，从原始表另导新工程。

工作 PLY 中，有效黑色的显示色为 0、0、0。无效黑色的显示色为 160、160、160，三个原始分量仍为 0。**保留原始分量和有效位请使用工程文件或保留源属性的 PLY。** 按[当前文本导出实现](../../native/src/ModelExport.cpp#L773-L799)，普通 XYZ 和 CSV 仅输出坐标及 8 位显示色，不带原始通道、强度或标志。这一项查阅了源码，未执行文本导出，也未加入新的文本保全模式。

## 一份文件，四种选择

[无窗口探针](rc77-cumulative-2026-12-28.cpp)经 [inspect、mappingError 和 convert](../../native/src/TextPointImport.cpp) 读入[同一份九列 CSV](rc77-cumulative-2026-12-28.py)。下表四组都选了七个原始字段，仅改变两项标志。每次先让两个标志重复使用同一列并确认拒绝，再在写入完成前取消，确认无工作文件后以原路径重试。

| 选择 | 有效颜色位 | 有效强度位 | 强度范围 | 裁剪前两点后的有效颜色数 / 强度数 |
|---|---|---|---|---|
| 均关闭 | 1111 | 1111 | −9999 至 17 | 2 / 2 |
| 仅颜色 | 1010 | 1111 | −9999 至 17 | 1 / 2 |
| 仅强度 | 1111 | 1001 | 0 至 17 | 2 / 1 |
| 两者都选 | 1010 | 1001 | 0 至 17 | 1 / 1 |

- 前两点都是黑色。第三点颜色有效，强度无效。第四点颜色无效，保留原始分量 17、89、203，强度 17 仍有效。双标志裁剪后唯一有效强度是 0，最小和最大值均为 0。
- 四次成对逐字段对照均通过。切换颜色标志仅改变三项显示色及 `text_color_valid`。切换强度标志仅改变 `intensity_valid` 和 `gsw_point_intensity_code`。原始强度 0、−9999、−73、17 和源 RGB 保持不变。
- 另用 RC76 写出关闭两标志和仅启用强度的两份对照。两版的工作 PLY、保留前两行的裁剪 PLY、毫米转米裁剪 PLY 三类文件各自逐字节相同。相同输入 SHA-256 为 `3c57c40bfad6909f74cd60d66cf589b1990838abb43e2292c848bd604004723e`。

## 保存、迁移和导出

6 份工程通过 [WorkspaceDocument](../../native/src/WorkspaceDocument.cpp) 保存清单、另存单文件、复制到含中日文和空格的目录并再次另存。迁移包及新版分别由新进程重开，12/12 通过。核对图层 ID、显示状态、完整 `textCloud`、原七列映射、仅启用才出现的标志元数据和包内 PLY。原件及各代工程均保留。

[原生 PLY 裁剪](../../native/src/SourceCropPly.cpp) 6/6 保留的记录与对应源行逐字节一致。[源属性 PLY 导出](../../native/src/PlyPointCloudLoader.cpp)的源坐标输出 12/12，裁剪后米制输出 6/6。核对单位、坐标、字段类型和全部 10 项非坐标属性。双标志完整四点及另一份两点裁剪样例均经 `scale_constraints.py` 实际执行 `inspect` 和 `create-version`，1000 个源单位对应 1 m，归档的原始 PLY 完整。

首次附加测试在裁剪前采集快照，核对新增文件时触发 `KeyError`。改为裁剪后立即记录该文件，再验证导出前后字节。上述六组均在新目录重新运行，产品和预期值未调整。

## 相关回归与限制

- 重编[原生文本测试](../../native/tests/TextPointImportTests.cpp)和 PTX 测试并通过。覆盖无表头 XYZ、8 位、16 位和归一化 RGB。13 组错误标志或通道、7 组重复分配或越界列、无 RGB 和部分 RGB、预览后的第 25 行异常均拒绝。声明有效却缺分量拒绝，声明无效仍须保证现有数值符合选定范围。
- 复跑[颜色对照](rc77-color-validity-2026-12-28.py) 10/10 和[强度对照](rc76-intensity-validity-2026-12-28.py) 14/14，输出与各自记录一致。另以 [RC75 旧样例](rc75-scan-attributes-2026-12-28.py)比较两版关闭标志的输出，10/10 对工作 PLY 一致。部分输入重叠，不汇总为独立用例总数。首行缺测五例两版均拒绝，普通 XYZ、CSV、带厘米表头文本、PTX 四层工程搬移后重开 2/2，每份 10 点，4 对工作 PLY 相同。
- RC62 至 RC68、RC70、RC72 至 RC76 合成锁定计划及迁移副本各 13/13 严格重开。18 项来源指纹、计划摘要和每份 4 个待执行项不变。异源、错误派生与照片变动均拒绝，未训练。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)继续独立，旧成对标签须从原始资料复核。
- [RC73 旁文件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.zh-CN.md)和 [RC72 评价与取消](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.zh-CN.md)选测 7/7，无失败、错误或跳过。普通历史交付复用 6/6，拒绝冲突后整组备份重试 8/8，迁移重导 2/2。Full Mip 自动选用 7/7，错迭代及缺件错配拒绝 33/33，混合工程取消保护通过。仅模型定尺度仍不能重新绑定 Full Mip。

Linux x86-64 CPU 合成输入，GCC 14.2、Qt 6.8.2、Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。验证前后核对 168 个选用文件。累计目录增加五条译文，仓库脚本校验 3108 项中英日翻译及所选源码的 474 条消息。[选列对话框类](../../native/src/TextPointWindow.cpp)仅执行 C++ 语法检查。沿用[原生构建范围](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)，缺 CMake、CTest、E57Format 和部分 Qt 开发组件。未验证整套构建、完整源码语言扫描、完整裁剪 CLI、GUI、屏幕渲染、Windows、GPU、E57 读取、真实扫描或训练。未安装或发布。

## 复跑

按 [RC76 链接说明](rc76-cumulative-2026-12-28.zh-CN.md)使用 C++20 和 `-O2 -fPIC -ffunction-sections -fdata-sections`，分别编译 [RC76 读取探针](rc76-intensity-validity-2026-12-28.cpp)与 [RC77 读取探针](rc77-color-validity-2026-12-28.cpp)，各自匹配对应的导入器和头文件。另编译[工程另存探针](rc75-cumulative-2026-12-28.cpp)。四种映射探针与 RC77 导入器、WorkspaceDocument 及其 moc、CameraDatasetInfo、工程包与 ZIP 静态库、Qt Core 和 Gui 链接。均使用 QCoreApplication。从源码根目录运行以下命令。

```sh
python3 -B docs/validation/rc77-color-validity-2026-12-28.py ./scan-rc76 ./scan-rc77 native/worker/scale_constraints.py
python3 -B docs/validation/rc76-intensity-validity-2026-12-28.py ./scan-rc76 ./scan-rc77 native/worker/scale_constraints.py
python3 -B docs/validation/rc77-cumulative-2026-12-28.py ./scan-rc76 ./scan-rc77 ./mapping ./resave
```
