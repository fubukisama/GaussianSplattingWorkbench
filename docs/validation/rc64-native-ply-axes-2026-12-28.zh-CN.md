# PLY 顶点坐标列重名 · 原生读取独立候选

2026-12-28 · 基于 [RC64 `86c26fc0435e49e3efb08aefac1920f5e6191027`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/86c26fc0435e49e3efb08aefac1920f5e6191027)。**本改动仅在独立分支。RC64 的两个 Python 写出入口已经拒绝同轴重名，原生读取器仍会取第一列。**

## 对已有文件的影响

若看到多个顶点属性对应同一坐标轴，请保留原工程、原件、历史输出、配套记录及能打开原工程的旧程序。在上游软件中查明每列的坐标含义和单位。只对另存的副本处理，确保每个轴有唯一的坐标列，再重新导入。没有原始依据时停止。不要仅调换列顺序、删除不明属性或改写旧摘要。

这个候选会拒绝重新读取有冲突的 PLY，旧工程引用此类文件时可能无法载入相应图层。它不迁移旧工程，不改写已有文件，也不自动修复已按错误列产生的结果。工程级重新打开及保存恢复仍需独立验收。

## 复现与修复

两份合成 ASCII PLY 各有 3 个顶点。同一组 `X` 值为 1000、1100、1200，`x` 为 10、11、12。仅交换两列的表头及随列数值。RC64 的 [PlyPointCloudLoader::load 与 visitSourceGeometry](../../native/src/PlyPointCloudLoader.cpp) 都接受了两份文件。大写在前时 X 轴范围是 1000–1200，小写在前时是 10–12。对 Y、Z 逐轴重复，六份输入均随列序改变解释。

在共用表头解析处，只检查 `vertex` 中单字符的 X、Y、Z 属性，沿用原生读取器忽略大小写的匹配规则。同一轴第二次出现即停止，返回指出冲突轴的本地化提示。无需读取记录、发布裁剪文件或选择其中一列。与轴名相似的 `x_error`、独立的 `Tag/tag` 仍保留。没有改动模型算法、来源指纹或训练逻辑。

| [无窗口探针](../../native/tests/PlyCoordinateAxisProbe.cpp) | RC64 | 本独立候选 |
| --- | --- | --- |
| 三个轴分别测试两个列序，加载、遍历和裁剪均应拒绝 | 0/6 | 6/6 |
| 同轴标量和列表应拒绝 | 0/1 | 1/1 |
| 2DGS、3DGS 的冲突轴应在高斯遍历前拒绝 | 0/2 | 2/2 |
| 2DGS、3DGS 正常高斯遍历 | 2/2 | 2/2 |
| 唯一混合轴和相似字段，复用先前的裁剪目标名，读取裁剪结果 | 1/1 | 1/1 |
| 合计 | 3/12 | 12/12 |

另用 [RC64 导出对照](rc64-ply-position-fields-2026-12-28.zh-CN.md) 中的矩形构造 ASCII、小端及大端点云与网格。每组经记录坐标裁剪写出毫米文件，再从原模型另建三倍定尺度版本。RC64 和本候选各在 12/12 份结果中准确读回坐标、全局范围、单位比例、RGB、面及 UV。RC62、RC63、RC64 各五份常规输出在两版读取器中均通过，共 15/15。六份冲突样本在候选上加载和遍历均被拒绝。合成工作目录的 115 个文件 SHA-256 均保持不变。这些按文件统计的检查与上表分开。

## 复跑原生探针

Linux x86-64，GCC 14.2，Qt 6.8.2。用仓库根目录执行，`QT_HEADERS` 指向已有的 Qt 6 头文件根目录，包含 `QtCore` 和 `QtGui` 子目录。输出使用新临时目录。只创建 `QCoreApplication`，未创建窗口或图形上下文。

```bash
set -eu
out=$(mktemp -d)
g++ -std=c++20 -O0 -g0 -fPIC -ffunction-sections -fdata-sections \
  -Inative/src -isystem "$QT_HEADERS" -isystem "$QT_HEADERS/QtCore" \
  -isystem "$QT_HEADERS/QtGui" -isystem "$QT_HEADERS/QtNetwork" \
  native/tests/PlyCoordinateAxisProbe.cpp \
  native/src/{PlyPointCloudLoader,ResourceBudget,SceneCoordinates,MeshCache,PointCloudCache,QualityMipModelContract}.cpp \
  -Wl,--gc-sections -l:libQt6Gui.so.6 -l:libQt6Core.so.6 -o "$out/axis-check"
"$out/axis-check"
```

实际对照复用了相同的依赖目标文件，仅重编读取器并分别链接。使用 [native_i18n.py](../../scripts/native_i18n.py) 核对读取器提取的 95 条消息和完整目录 3098 个条目的中、英、日翻译及占位符。未进行全仓界面扫描或语言切换实测。

未验证桌面完整构建、GUI、Windows、GPU、真实数据、实际训练、渲染或物理精度。未安装或发布。
