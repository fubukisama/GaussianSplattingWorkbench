# RC148 · LAS / LAZ 测量坐标的文件保真与显示边界

**这组 1 mm 间距的点在显示中可能重合。** 请保留原始 LAS / LAZ，核对细小间距时用整数记录乘各轴比例再加偏移，或读取工作 PLY 的双精度 XYZ。只凭屏幕上可分辨的位置数无法判断丢点。不要为了触发显示平移而重排原件，记录顺序还对应属性和编辑索引。

本次从 [RC147](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/d37e006cf3e21a9da3b644de8574669731dfff77) 测试原生入口，未改程序、工程格式、坐标规则、可选工具或训练文件。[RC101](rc101-las-laz-exchange-2026-12-28.zh-CN.md) 已覆盖常规格式互换和工程重开。本次针对首点顺序、正负大整数与偏移抵消、等坐标异编码，使用自造的米制局部坐标。坐标数量级参考日本平面测量场景，不指定真实测区、EPSG 或高程基准。

## 同六条记录，只改变首点

[加载器](../../native/src/PlyPointCloudLoader.cpp#L893) 将双精度坐标交给 [SceneCoordinateTracker](../../native/src/SceneCoordinates.cpp#L816)。首个有限点的三轴绝对值最大值达到 [100,000 个源单位](../../native/src/SceneCoordinates.h#L97) 时，以该点为显示原点，后续点不再选择原点。局部位置转为 float32，此处显示比例为 1。表中误差是每轴从局部浮点值反算到全局值与文件解码值之间的最大绝对差。

| 首点 X，合成米 | 自动平移 | 工作 PLY 不同位置 | 本地浮点缓冲不同位置 | 最大差，合成米 |
|---:|:---:|---:|---:|---:|
| 99,999.999 | 否 | 6 | 2 | 约 0.002 |
| 100,000.000 | 是 | 6 | 6 | 2.4011 × 10⁻¹⁰ |
| 100,000.001 | 是 | 6 | 6 | 2.4011 × 10⁻¹⁰ |

三组将原始记录按字节排序后 SHA-256 相同。五个相邻点的 Y、Z 相等，X 覆盖 99,999.998 至 100,000.002。在 X 约 100,000 处，未平移 float32 的步距是 0.0078125，五点舍入到一个位置。两种编码下六个源索引都在，六条原测量记录可重导。这符合现有[场景显示约定](../SCENE_COORDINATES.md)的有限精度。没有证据支持修改 LAS 导入或全局显示阈值。

## 本轮实测

- 8 组 × 2 种编码，**16/16** 份成功。每份 6 条 LAS 1.4 格式 8 记录，共 96 条，含原点、负阈值、每轴不同比例、接近 ±18 亿的有符号原始值。另有一对局部测区用二进制可精确表示的步长，将步长减半、调整偏移和整数。两组 LAS / LAZ 共四份来源摘要不同，工作 PLY 全文件相同，SHA-256 为 `de9e4bc02c7a01312656591282c958e4bb508892690ce35b15e9c9c9928062e5`。仅凭工作文件摘要不能识别原始整数编码。
- 在 [桌面导入所调入口](../../native/src/LasPointWindow.cpp#L40) 运行 `importIsolated → workerMain → importCloud`，用 `PlyPointCloudLoader::load` 重新读工作 PLY，再由 `exportIsolatedSnapshot` 从测量副本重导普通 LAS。以 Python 标准库独立写 LAS、解析头和 38 字节点记录，按 binary64 的整数乘比例加偏移核对工作 PLY。逐字节检查 51 字节行，包括强度有效零、真实黑色、16 位 RGB 和 NIR、显示 RGB 和强度码、分类、回波、点源、GPS。另逐点核对本地位置、源索引、双精度范围和反算值。WKT 原文保留，未把工作文件的未知长度单位自动标成米。
- 每个测量副本与输入逐字节一致，源文件内容和修改时间不变。每份重导的所有点记录、比例、偏移、范围、WKT 载荷和回波统计与对应 LAS 一致。文件头生成器、封装和压缩可变化，详见 [LAS 交换合同](../LAS_POINT_CLOUDS.md)。
- **5/5** 拒绝符合预期。LAS 和 LAZ 各有截断、零步长两项，另有格式合法但当前不支持的自定义 Extra Bytes LAS。没有发布结果或遗留事务目录。在两份大整数输入上另查导入取消、两个摘要分别失配、导出提交前取消、目标等于工作 PLY 或原始副本。失败保留已有测试目标，换新目标正常导出。未测试允许覆盖时的交互确认。

## 复跑与边界

使用 Linux x86-64、GCC 14.2.0、C++20 -O2、Qt 6.8.2 和 Python 3.12.16。按 [项目构建清单](../../native/LasCodec.cmake) 使用现有 `gsw_laszip` 静态库，[内置 LASzip](../../native/third_party/laszip/README.gsw.md) 为 3.5.0 build 251017。用于生成 LAZ 的直接编解码器调用独立于产品导出器，双方共用 LASzip。原始 LAS 的布局和数值核对独立于该库。隔离源文件 112 份 Git blob 与 RC147 一致，含 72 份 LASzip 文件。脚本重编 8 个原生单元和无窗口探针，不重建桌面程序。

在源码根目录设置 `QT_USR` 为对应 Debian Qt 开发前缀，`LASZIP_ARCHIVE` 为由同一套源码构建的 `libgsw_laszip.a`。在有空间的临时目录执行以下命令。脚本只读这些依赖，生成新临时构建目录并报告其位置，标准输出为 JSON。

```bash
bash docs/validation/rc148-las-survey-coordinate-2026-12-29.sh "$PWD" "$QT_USR" "$LASZIP_ARCHIVE"
```

[探针](rc148-las-survey-coordinate-2026-12-29.cpp) · [合成与独立断言](rc148-las-survey-coordinate-2026-12-29.py) · [构建脚本](rc148-las-survey-coordinate-2026-12-29.sh) · [本轮结果](rc148-las-survey-coordinate-2026-12-29.json)

| 物件 | SHA-256 |
|---|---|
| 已核验静态库 | `d904b59297722b87652e7592110127258e7bc053849088fa786092023a09df9b` |
| 脚本重编探针 | `840779c0732556f94ca0c5c51ae1ccdabc60aa931fd2c30ee30bb5ab2fdd037a` |
| 两次完整运行一致的 JSON | `d788947c3feacae00f58ce1310ede39ebc69826a97da94b69ff164e83c865788` |

只验证 Linux CPU 合成输入及原生工作进程。未运行 Windows、GUI、GPU、真实测量、训练或完整工程保存重开。没有检验场景编辑变换、实际拾取或物理精度。
