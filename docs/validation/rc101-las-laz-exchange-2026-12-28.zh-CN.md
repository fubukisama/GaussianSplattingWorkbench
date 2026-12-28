# RC101 · LAS / LAZ 交换与单文件工程复核

**原生 LAS 交换 CTest 通过 1/1，独立解析器复核 25 份输出。** 另用三个五点图层保存单文件工程，移开合成原件和旧工作目录后，重开原版和删点版。6 份导出的原始记录、点序和坐标均符合预期。没有复现需要修改产品代码的问题。

[逐项数据、输入 SHA 与依赖锁定](./rc101-las-laz-exchange-2026-12-28.json) · [工程探针](./rc101-las-laz-exchange-2026-12-28.cpp) · [独立读回](./rc101-las-laz-exchange-2026-12-28.py) · [Linux 复跑脚本](./rc101-las-laz-exchange-2026-12-28.sh) · [已有功能边界](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/docs/LAS_POINT_CLOUDS.md)

## 用什么验证

- [RC99](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/fb49803ccaa398c8973b14f4b6255e36bac439d2) 和 RC94 的 `native` 子树均为 `9ed17db1a4f10236122407cbef4b2d24047bb999`。复用 [RC96](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cd12c6999077617c285fa74663460c3959662b8b/docs/validation/rc96-rc94-build-and-cli-2026-12-28.zh-CN.md) 构建的 Linux x86-64 主程序，前后 SHA-256 均为 `4d5c99de81698455f9a263b1f224f1e8153e63a982d07451216556e6ab194284`。本轮只增量构建项目已有的编解码测试目标，另行编译无窗口探针。
- 本地核对的 96 个源码与测试文件均匹配 RC99。按[仓库说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/native/third_party/laszip/README.gsw.md)逐个比较 [LASzip 官方 3.5.0 标签](https://github.com/LASzip/LASzip/tree/fa089bd8b2b4ca5631e199d257374c32a125f73f) 中选用的 80 个文件，Git 对象全部一致。链接已构建的静态库调用 `laszip_get_version` 得到 `3.5.0 build 251017`。上游与项目的 `laszip_api_version.h` 都列出 API 宏 3.5.1。版本查询辅助程序首次缺少头文件搜索路径，加入项目的 `include/laszip` 后通过。
- 独立读回使用[项目指定的测试版本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/native/tests/las/requirements.txt)，通过 PyPI 元数据锁定 [laspy 2.6.1](https://pypi.org/project/laspy/2.6.1/) 和 [lazrs 0.7.0](https://pypi.org/project/lazrs/0.7.0/) 的 wheel。lazrs 首次连接超时，重取同一官方文件后，两个包均先核对长度与 SHA-256，再在临时目录解包，核对 50 项 RECORD 摘要。沿用 NumPy 2.3.5。未安装系统依赖。

## 三条实际路径

| 路径 | 观察 |
|---|---|
| [原生编解码测试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/native/tests/LasCodecProbe.cpp) | LAS 1.2–1.4 的格式 0、1、2、3、6、7、8 和投影 EVLR 对照，8 组各做 LAS→LAZ、LAZ→LAS、再开 LAZ 写 LAS，加 1 份删点导出，合计 25 份、123 条记录。独立读取的原始记录字节、坐标、比例偏移、回波统计、投影记录一致，坐标最大差 0 |
| [原主程序命令](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/native/src/main.cpp#L160-L171) | `--crop-point-cloud` 对 1 个 LAS、2 个 LAZ 分别保留前 4 点并分成 3+1，两格的颜色和强度有效数及强度范围正确。6 个分块共 12 条记录与指定源索引逐字节相符。另用程序内部的无窗口事务入口导入格式 8 LAZ 并暂存 LAS，独立复核 5 条记录 |
| [工程接纳](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/native/src/WorkspaceDocument.cpp#L1797-L1808) 与 [导出](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/native/src/ModelExport.cpp#L655-L673) | 独立 QCoreApplication 探针复用 RC96 目标文件。导入及源记录导出走真实子进程和 `workerMain`。移动单文件工程并另起进程重开后，活动图层、图层 ID、强度显示选择和原始摘要一致。第二版仅删除第三层索引 1、3，保留 0、2、4。6 份导出共 28 条记录，最大坐标差 0 |

三层包括全零强度、无 RGB 的 LAS 1.2 格式 0，带 GeoTIFF 记录的 LAS 1.4 格式 3 LAZ，以及带 WKT 和近红外的格式 8 LAZ。合成偏移为 `[650000.125, 4500000.25, -120.5]`，三个比例为 `[0.001, 0.002, 0.00025]`。包含真黑、非 257 倍数的 16 位 RGB、零强度、分类 205、多回波、GPS、扫描角、标志和用户数据。在工作 PLY 中分别核对双精度 XYZ、原强度、分类、回波、点源 ID、源格式已有的 GPS、RGB16、近红外及显示码。其余标准字段按归档测量副本和导出记录核对。

**单位需要单独确认。** 三层加载后的坐标单位枚举均为 Unknown，未声明长度单位。元数据分别为空、`EPSG:32654` 和包含 metre 的本地 WKT。投影记录原样交换，不据此声称完成单位标定、重投影或物理精度验证。两个单文件工程包内的 6 个测量副本均与对应原件逐字节相同，6 个 PLY 匹配工作摘要。两版版本号不同，删点记录数分别为 0 和 1。原始 LAS/LAZ 往返允许重建压缩结构和文件头。

## 新点云的量化与拒绝行为

从普通双精度标量 PLY 经模型导出接口写出 LAS 1.4 的 LAZ 格式 6、7、8，各 3 点。无测量字段时按既有约定填充零强度、零分类、单回波，8 位 RGB 乘 257，16 位 RGB 和近红外原值保留。三个样例各轴最大绝对误差如下，单位为输入坐标单位。

| 轴 | 实际最大误差 | 输出比例的一半 |
|---|---:|---:|
| X | 8.49832 × 10⁻⁹ | 1.55269 × 10⁻⁷ |
| Y | 9.14559 × 10⁻⁷ | 1.22243 × 10⁻⁶ |
| Z | 1.83147 × 10⁻⁹ | 1.43723 × 10⁻⁸ |

- 既有 CTest 拒绝短 LAS、短 LAZ、损坏分块表、额外字段、波形、未知 VLR、COPC 标记和非法比例。另验导入取消、延迟到写出阶段取消和测量副本变化。没有新增以上格式支持。
- 原主程序裁剪短输入退出 2，未发布结果。随后在同一目标用完整 LAZ 成功，已存在目录再次退出 2，原结果摘要不变。内部导入预置取消标志退出 2，未出现两份工作文件。完整新事务退出 0。
- 工程探针在接纳前请求取消，未追加图层或遗留暂存目录。两个版本各在最终提交前取消导出、要求烘焙变换、误配另一层元数据，均保留既有测试目标，恢复正确请求后原目标成功。显式无效强度和未映射标量也都拒绝覆盖。4 份合成外部输入、5 份标量 PLY 的前后 SHA-256 一致。
- 复跑脚本在新目录重复了补充测试，新增直接读取两份 ZIP 工程包的核对，共同观测项与初次相同。分母按一次统计。

## 复跑条件

使用可信的完整源码与同版 RC96 Linux Ninja 构建目录。在该布局中，`SRC` 指含本报告的源码根目录，`BUILD` 指已构建主程序的目录，`SDK` 指隔离 Qt SDK 的 usr 目录，`E57_A` 是既有链接依赖 libE57Format.a，`SITE` 是上文的隔离 Python 测试依赖。使用全新可写临时目录和匹配的 Qt 库。已有测试还依赖 `.github/qa/las-points`，本轮为原先只含部分仓库文件的构建副本补齐经核验的两个夹具模块。

```bash
cmake --build "$BUILD" --target gsw_las_codec_probe --parallel 2
GSW_LAS_QA_SITE="$SITE" ctest --test-dir "$BUILD" -R '^las_point_exchange$' --no-tests=error --output-on-failure
bash "$SRC/docs/validation/rc101-las-laz-exchange-2026-12-28.sh" "$SRC" "$BUILD" "$SDK" "$E57_A" "$SITE"
```

仅覆盖 Linux CPU 小型合成数据。未选择 Windows GUI 用例 `native_las_points_resident` 和 `native_las_points_paged`，未验证拖放、菜单、图形显示、硬件 GPU、真实扫描仪或大型 LAZ 的性能。未跑完整测试套件，未安装或发布。
