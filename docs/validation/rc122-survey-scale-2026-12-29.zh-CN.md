# RC122 · 普通点云带单独的 scale_0 时可写出场景变换

[RC117 固定来源](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/3c22499babd10c51853d40f00e11687f2e135590) · [修改位置](../../native/src/PlyPointCloudLoader.cpp#L3436-L3462) · [新增 QtTest](../../native/tests/ModelExportTests.cpp#L461-L569) · [逐项结果与 SHA-256](rc122-survey-scale-2026-12-29.json)

**原始问题**　一个普通测量点云已能载入，按原坐标保存也成功。只要将场景变换写入 PLY，旧版本就因单独一列 `scale_0` 要求提供完整的高斯尺度、四元数和球谐字段。仅把列名改成 `survey_size` 即能写出。三种 PLY 编码都能复现。

## 使用范围

[原生几何读取器](../../native/src/PlyPointCloudLoader.cpp#L3174-L3185)依据字段组合识别高斯属性。[已有裁剪检查](../../.github/qa/cloud-crop/grid_files.py)也明确允许一列普通标量 `scale_0`。旧的 [RC110 回归](rc110-expanded-cpu-regression-2026-12-28.zh-CN.md)覆盖已有导出用例，未检验这种属性在写入场景变换时的行为。[RC63](rc63-ply-normal-rotation-2026-12-28.zh-CN.md)与 [RC64](rc64-ply-position-fields-2026-12-28.zh-CN.md)分别涉及法线和坐标。本次直接基于 RC117，未带入其他分支的分块裁剪或窗口修改。

仅在类型为 `auto` 或 `point_cloud`、没有非空的其他元素、没有启用质量交付合同、`scale_0` 是独立标量时保留该列原值。仍对其他 `scale_`、`rot_`、`f_dc_`、`f_rest_`、`filter_3d`、`filter_width` 前缀及 `opacity` 保持原严格检查。显式高斯模型、网格和绑定相机记录的原有约束保留。无法通过字段名判断测量者赋予自定义列的物理含义，本次不换算该列，不修改原件或历史版本。

## 验收

[导出对话框](../../native/src/ModelExportDialog.cpp#L23-L27)将普通点云标记为 `point_cloud`。[主窗口](../../native/src/MainWindow.cpp#L3302-L3304)把单模型交给 [exportModelFile](../../native/src/ModelExport.cpp#L655-L705)。测试调用同一原生导出函数和原生重读接口，走普通 PLY 的写入、取消和提交逻辑。

| 实际测试 | 基线 | 候选 |
|---|---|---|
| 初次定位，仅默认类型 | 4/7，退出 3 | 7/7，退出 0 |
| 最终配对，默认和桌面显式类型 | 7/13，退出 6 | 13/13，退出 0 |
| 原有相关回归 | 本轮不重复基线整组 | 15/15，退出 0 |

各轮单列，均无跳过。上表去掉 Qt 初始化及清理行。最终配对含 12 个数据行与一个拒绝测试，后者内含 11 组输入。原始 Qt 总计和具体失败信息见 JSON。初测与最终结果不相加。

- ASCII、小端和大端各测两种类型与两个属性名。真实故障 6/6 复现，修复后 6/6 成功。原有对照 6/6 的输入与输出摘要前后相同。每个成功用例均逐字节核对源坐标副本和变换后的整份 PLY，再用原生读取器核对点数、米单位、横坐标范围及普通点云类型。用 Python 标准库独立按列打包复算，12 对输入和输出摘要逐一匹配。
- 四点先以 (650000.125, 4500000.25, 0) 为中心放大两倍，再平移 (0.5, −0.25, 1)。原始 ID 44 和 13 的坐标相同，只删除 ID 44。输出按原顺序保留 91、13、4000000123。三行的 `scale_0` 分别为 0.125、0.75、1.25。有效零强度、有效黑色、标为无效的 999 与颜色占位、16 位 RGB 及有效标记均原样保留。
- 各成功用例均在进度 99 请求取消，目标旧字节仍在，原目标重试成功。11 组拒绝涵盖重复尺度、其他高斯字段、滤波字段和显式高斯类型，拒绝时原件及既有目标不变。另有 15 项覆盖 2DGS、3DGS、法线、E57 属性、投影旁文件、坐标记录保护、来源变化和取消。

## 复跑与边界

Linux x86-64 CPU，Qt 6.8.2，GCC 14.2.0。已核对原生树 1,047 份源文件。复用已有 CMake 的模型导出测试对象和原链接参数，在隔离目录增量构建。最终两份程序使用同一个新增测试对象，仅切换 `PlyPointCloudLoader.cpp.o`。三语校验通过，覆盖 2,978 条界面消息及 3,116 个词条。沿用既有提示。

| 对象 | 标识 |
|---|---|
| 原生树，基线 | `a9182867429d0c96402eb1be4a063a16bec19dd2` |
| 原生树，候选 | `e652f98da14098e08791320d70a6e0aaef5a8080` |
| 导出源码 SHA-256 | `c86c03751b9762c5bce7035e5588a73f24c4ad5cff844213666dfeade1d17ebe` |
| 基线带新测试 ELF SHA-256 | `1c7bb673bb2d842893de3c159126bb23159765596a20037689b59ca57459c3be` |
| 候选带新测试 ELF SHA-256 | `a88a61f885612e5586da00459ce07b5afc62b6e6d65ee09a46d58b4b9e0978cf` |

在现有匹配的原生构建目录中复跑。对照时为基线的独立测试副本仅带入本次 `ModelExportTests.cpp`，保留原产品实现。用隔离的临时目录和用户设置目录运行。下方为单配置 Linux 命令，`BUILD` 指向对应的 CMake 构建目录。

```sh
cmake --build "$BUILD" --target gsw_model_export_tests
"$BUILD/gsw_model_export_tests" bakesSurveyScalar rejectsNonIsolatedSurveyScale
"$BUILD/gsw_model_export_tests" preservesPlyAndCroppedGaussianAttributes \
  bakesCroppedAscii3dGaussianTransformAndPreservesAttributes \
  bakesBinary2dGaussianNonUniformTransformWithoutInventingThickness \
  recordedCameraMetadataCannotBeBypassedByPlainGaussianBake \
  gaussianTranslationPreservesDoublePrecisionNormalValues \
  nonUniformGaussianBakeRejectsOnlyRetainedDirectionalHarmonics \
  gaussianBakeRejectsDuplicateScaleAndRotationProperties \
  gaussianBakeCancellationKeepsDestinationAndBothSourceKinds \
  transformsBinaryEndianPly \
  exportsEditedStationMeasurements \
  ordinaryGlbKeepsCustomScaleAndRotationMetadataOutOfSplatRouting \
  scenePlyDoesNotPublishSourceCrs \
  protectsExistingProjectionSidecars \
  rejectsSourceChangesBeforeCommit \
  keepsExistingFilesOnCancellationAndFailure
```

仅执行定向 QtTest，无新增 CTest 整组计数。未重链桌面主程序，未验证实际对话框、Windows、GPU、真实仪器数据、训练、完整构建或安装。没有性能或实际测绘精度结论。
