# RC162 · PLY · 2026-12-29

[RC160 · 73e0c09676758a3ab08aed0dba08dbb512f18e21](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/73e0c09676758a3ab08aed0dba08dbb512f18e21) · [Loader](../../native/src/PlyPointCloudLoader.cpp) · [Qt tests](../../native/tests/WorkspaceDocumentTests.cpp) · [Probe](rc162-resident-preview-2026-12-29-control.cpp) · [Results and hashes](rc162-resident-preview-2026-12-29.json)

**中文**　常驻内存的普通点云、2DGS 和 3DGS 若所有预定行都缺测，旧版会把仍有有效位置的 PLY 误报为“没有有限顶点”。在此候选中可直接重开保留的原件。每个有有效位置的采样区间取第一条有效记录，空区间留空。只要常规抽样命中一次，原有抽样结果完全保留。预览上限、原始行号和删点位不变。默认编译计时有增加，不能据此宣称提速。仅验证 Linux CPU，无实机画面、拾取或精度结论。

**日本語**　メモリ上の点群、2DGS、3DGS で抽出予定の位置がすべて欠測の場合、旧版は有効な点が残っていても読み込みに失敗しました。この候補で元の PLY を開き直せます。各区間の最初の有効な行を使い、空の区間は飛ばします。通常の抽出が 1 点でも成功すればその結果を維持します。上限、元の行番号、削除マスクは変わりません。既定のビルドでは時間が増えたため高速化は主張しません。Linux CPU のみで、実画面、ピッキング、実測精度は未検証です。

**English**　Reopen the original resident point, 2DGS or 3DGS PLY with this candidate if every scheduled row was missing. Each nonempty sample interval supplies its first usable row only when the original preview would have been empty. Any ordinary hit keeps the original sample exactly. The cap, source rows and edit masks are unchanged. Default-build times increased in this test. Linux CPU only. No rendering, picking, field accuracy or throughput claim.

## 原因和适用范围

- `NativeViewport` 的加载任务调用 `PlyPointCloudLoader::load`。常驻读取器按原始行号选取 `floor(j × N / K)`，其中 K 为受上限约束的行数。遇到不能映射到有限局部坐标的记录时，完整位置数组保留缺测占位。旧版在读取坐标之前已经消耗该采样位置，最后把空预览和全无有效坐标归为同一错误。
- 12 行样本只有 1、2、4、8、10、11 有效，行号从 0 开始。上限 4 时常规目标为 0、3、6、9。修复后依次得到 1、4、8、10。上限 3 时目标 0、4、8 中已有两个命中，结果仍为 4、8。1 和 4 坐标相同，删掉 1 后 CPU 源点选择仍包含 4，撤销后恢复 1。
- 在既有预览缓冲区内，每个左闭右开的区间至多暂存一行。第一个常规命中会清除全部暂存点和对应 SH。暂存行的非有限 SH 不会禁用随后命中的正常 SH。最终样本中若有无效 SH，仍按原规则退回基础颜色。单遍读取，无额外点数组、输入重读或坐标推断。较晚命中可能多解码一些临时属性。
- 未改 1,500,000 默认上限、分页、网格、取消或资源准入、工程和导出格式、RC153 评价器、可选工具及 18 项训练来源。仅验证合成数据，未构建完整桌面程序，未运行 GUI、GL、Windows、GPU、真实训练、安装或发布。缩小上限检验同一读取分支，未运行百万点场景。

## 实际回归

| 项目 | 结果 |
|---|---|
| 相同 Qt 测试对象与不同加载器 | RC160 10 通过、10 失败，退出 10。RC162 对应 20/20 通过。失败消息均为 `The PLY file contains no finite vertices.` |
| 新增区间检查 | 7 行的 128 种缺测组合 × 7 个上限。769 个常规命中、120 个补选、7 个全缺测拒绝全部符合手算边界。另验零上限和含暂存行的截断文件拒绝。 |
| 最终测试计数 | 新增 21/21，既有 18 个方法的 19/19 数据行。均退出 0，0 跳过。896 个组合包含在一个新方法中。计数排除 Qt 初始化和清理。 |
| 属性和原件 | ASCII、小端和大端二进制，重复请求，源索引、RGB、强度显示码、旋转、尺度、透明度、SH 排列以及屏幕范围内的 CPU 源点选择。源文件逐字节核对。 |

## 有限开销对照

固定一个 65,536 行小端样本，偶数行 X 缺测，奇数行有效。每组 6 对，交替先后，保留全部结果。下表为每版加载墙钟时间中位数，单位 ms，左为 RC160，右为最终候选。仅加载器和探针单元另外使用项目 Release 标志，其他对象沿用原配置。JSON 保留中间版本、各次耗时、配对差值和优化单元的进程 CPU 时间。

| 上限 | 默认编译 | 单元 `-O3 -DNDEBUG` | 结果 |
|---|---:|---:|---|
| 默认 | 64.13 → 84.60 | 10.25 → 10.30 | 32,768 点字节相同 |
| 21,845 | 54.51 → 59.93 | 10.31 → 9.65 | 10,922 点字节相同 |
| 32,767 | 55.12 → 69.03 | 10.14 → 10.87 | 16,383 点字节相同，首个命中较晚 |
| 32,768 | 46.55 → 71.05 | 10.07 → 9.70 | 旧版失败，新版保留全部 32,768 个有效点。两种结果不作速度比较。 |

## Replay · Linux

Use an isolated build with the [RC160 dependencies](rc160-cpu-regression-2026-12-29.md) and fresh temporary storage. Run the following from the repository root. The JSON lists the original methods under `qt.existing_methods`.

```sh
cmake -S native -B build-preview -G Ninja -DBUILD_TESTING=ON
cmake --build build-preview --target gsw_native_tests --parallel 4
build-preview/gsw_native_tests residentPreviewKeepsFiniteSourceRows residentPreviewChecksSparseIntervals
build-preview/gsw_native_tests loadsAsciiPointColorsAndSamplesDeterministically loadsOversizedBinaryPointCloudAtFullResolution diagnosticPointPagingIsOptIn diagnosticPagingDoesNotReplaceGaussianOrSurfelAttributes loadsOversizedAsciiPointCloudIntoDiskCache preservesGlobalCoordinatesWhilePagingLocalDisplayData loadsAsciiPolygonMeshAndTriangulates loadsBinaryBigEndianMesh loadsBinaryGaussianSphericalHarmonicColors rejectsTruncatedBinarySplatsWithoutRetainingPreviewBuffers shortBinaryPlyKeepsActiveSceneAndTransform incompletePlyKeepsSceneOnAppendAndReplace retainsFullSphericalHarmonics activatesGaussianScaleRotationAndOpacity loadsTwoScaleSurfelsWithoutChangingSource tracksSelectionDeletionUndoAndRedo exportsFilteredAsciiPlyWithOriginalFields exportsFilteredBinaryPlyWithoutReencoding
```

For the baseline use the same Qt test object with the RC160 loader object and run only `residentPreviewKeepsFiniteSourceRows`. For the separate control, compile the linked probe with the loader's C++20 include paths and definitions. In the test link command substitute that object for `WorkspaceDocumentTests.cpp.o`, use each revision's loader object and a fresh executable name. Pass `rc160` or `rc162` respectively. The tag selects the expected outcome only. Run in a private temporary directory without forced paging. A nonzero probe exit flags an unexpected result. The probe prints the tag, cap (0 indicates the default overload), elapsed ns, preview count, input and preview SHA-256 and process CPU microseconds.

JSON SHA-256 `c8cf4c22c634db87f43105c3116f5deb1fa04b344b9f8f2ef543c0e76bab260a`
