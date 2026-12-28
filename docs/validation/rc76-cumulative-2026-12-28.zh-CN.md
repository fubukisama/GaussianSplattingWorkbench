# RC76 累计验收 · 文本点云的强度有效标志

[累计 RC75](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ae9ebb47c681bb1d2541a3887bd43298ea88886e) · [独立改动](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e653ce479772048efec2840bd8c0d10b9ce066db) · [三语使用说明](../TEXT_POINT_IMPORT.md) · [逐例结果与 SHA-256](rc76-cumulative-2026-12-28.json)

**只有来源明确规定 `1` 有效、`0` 无效时，才在“文件 → 导入文本点云（自选列）”中同时指定“强度”和“强度标志”。** 选择两个不同的列。标志默认不选，列名不决定含义。若来源采用相反或未知的编码，先核对来源说明。旧工程仅按原记录重开。若旧读数被误计，请保留旧工程和源文件，从原件重新导入并另存新工程，显示码无法还原原始强度。

## 数据与工程实测

同一份三点 CSV 的强度为 0、73、42，明确标志为 1、0、1。将前两点裁出时，启用标志的唯一有效强度是 0，最小值和最大值均为 0。73 的双精度原值仍保留，有效位和显示码均为 0。

| 合成样例 | 全部点的有效强度数 | 范围 | 裁剪后有效强度数 |
|---|---:|---|---:|
| RC75 手选强度，RC76 重开 | 3 | 0 至 73 | 2 |
| RC76 手选强度，未选标志 | 3 | 0 至 73 | 2 |
| RC76 同时选强度和标志 | 2 | 0 至 42 | 1 |
| 中间读数为 NA，标志为 0 | 2 | 0 至 42 | 1 |
| 三点均标为无效 | 0 | 无 | 0 |

[本轮脚本](rc76-cumulative-2026-12-28.py)使用真实 [WorkspaceDocument](../../native/src/WorkspaceDocument.cpp) 保存旧式清单，另存为单文件工程，复制到中日文及空格目录，再以新文件名保存一版。五组全部保留原件和各代工程。分别重开迁移副本和新版本，10/10 核对图层 ID、点数、显示状态、完整 `textCloud` 和包内 PLY 内容。原七项 `columnsZeroBased` 不变。只在启用时增加 `intensityValidityColumnZeroBased` 与 `intensityValidValue`。

- [原生裁剪](../../native/src/SourceCropPly.cpp)保留的两行与原工作 PLY 前两行逐字节相同，5/5。经 [PLY 导出入口](../../native/src/PlyPointCloudLoader.cpp) 重开后源坐标导出 10/10，裁剪后毫米转米导出 5/5。每次都核对坐标、单位、字段类型及 10 个非坐标字段的字节。首两组的工作文件、裁剪结果及米制裁剪结果各自逐字节一致。
- 显式标志三点样例及另一份两点裁剪样例经 `scale_constraints.py` 的 `inspect` 与 `create-version` 输出米制版本，原模型归档和非坐标属性均保留。工程记录保存在工程中，标准 XYZ/CSV 导出仍仅含坐标与显示色。

## 默认行为、拒绝与重试

- [导入器](../../native/src/TextPointImport.cpp)及[原生测试](../../native/tests/TextPointImportTests.cpp)重新编译并运行通过。11 组不合法标志或读数、5 组重复分配或越界列、只选标志未选强度、第 25 行才出现的错误均被拒绝。取消不发布工作文件。重复分配指同一物理列被选作多个角色。未选列不参与判断。
- [独立对照脚本](rc76-intensity-validity-2026-12-28.py)在累计树复跑 14/14，结果与[独立记录](rc76-intensity-validity-2026-12-28.json)逐字节一致。每次先拒绝列冲突、再取消、换名重试、重开并裁剪。有限占位值 −9999 不参与启用后的统计。还验证了旧读取器重开新映射的旧式清单。
- 另用 [RC75 的十组列对照](rc75-scan-attributes-2026-12-28.py)，两版均按 RC75 预期执行。关闭标志时 10/10 对工作 PLY 逐字节相同。与上述 14 次中的部分对照重叠，不累加为独立测试总数。两版对首行缺测五例均拒绝。普通 XYZ、CSV、显式厘米表头及 PTX 四图层工程各写一份，搬移重开 2/2，每份 10 点，4 对工作 PLY 一致。PTX 原生测试通过，含 44 个错误样例与 5 次取消。

## 兼容与边界

- RC62 至 RC68、RC70、RC72 至 RC75 共 12 份合成锁定计划及迁移副本各 12/12 严格重开。每份 18 项来源指纹、计划摘要与 4 个待执行项不变，训练尝试为 0。不同求解源码、派生不一致及照片变更均拒绝。[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)保持独立，旧成对标签需另行复核，不绕过指纹或覆盖旧检查点。
- 普通 2DGS、3DGS 历史交付复用 6/6，冲突拒绝并整组备份后重试 8/8，迁移重导 2/2。Full Mip 选用 7/7，拒绝错迭代 7/7、缺件或错配 26/26。混合工程另存、重开及取消保护通过。仅模型定尺度仍不支持 Full Mip 重新绑定。
- [RC73 旁文件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a152d5694d41158ebc40a57c733e99a17559c215/docs/validation/rc73-cumulative-2026-12-28.zh-CN.md)和 [RC72 评价及取消](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a4d2f8a8f92af43249aaa501fac2691571983031/docs/validation/rc72-cumulative-2026-12-28.zh-CN.md)选测 7/7，失败、错误和跳过均为 0。相机报告与目录冲突均拒绝，另选路径成功。未重测网格性能。
- Linux x86-64 合成数据。GCC 14.2、Qt 6.8.2、Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。验证前后核对 163 个选用文件。保留累计翻译目录并加 5 条。仓库脚本校验 3103 个中英日目录项及所选源码的 469 条消息。对[选列对话框](../../native/src/TextPointWindow.cpp)类执行 C++ 语法检查，未编译整个主窗口。
- 复用[无窗口构建组件](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)。环境缺 CMake、CTest、E57Format 和部分 Qt 开发组件。未运行完整构建、完整翻译源扫描、完整裁剪 CLI、GUI、Windows、GPU、E57 读取、真实扫描或训练。未安装或发布。

## 复跑

沿用 [RC75 编译说明](rc75-cumulative-2026-12-28.zh-CN.md)的 C++20、`-O2 -fPIC -ffunction-sections -fdata-sections` 与链接组件。将 [RC75 探针](rc75-scan-attributes-2026-12-28.cpp)和 [RC76 探针](rc76-intensity-validity-2026-12-28.cpp)分别与各自版本的导入器和头文件编译，另编译[另存探针](rc75-cumulative-2026-12-28.cpp)。从源码根目录执行以下两个脚本，分别产生独立对照结果和五组工程记录。

```sh
python3 -B docs/validation/rc76-intensity-validity-2026-12-28.py ./scan-rc75 ./scan-rc76 native/worker/scale_constraints.py
python3 -B docs/validation/rc76-cumulative-2026-12-28.py ./scan-rc75 ./scan-rc76 ./resave
```
