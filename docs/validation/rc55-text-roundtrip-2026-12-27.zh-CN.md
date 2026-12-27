# RC55 文本点云工作 PLY 复读

[合成测试](rc55-text-roundtrip-2026-12-27.cpp) · [逐文件结果与 SHA-256](rc55-text-roundtrip-2026-12-27.json) · [导入约定](../TEXT_POINT_IMPORT.md)

**5/5 个文件、15/15 个点通过。** 在 [RC55](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/f2bda1d66a29f0eddc2a57b50bdceaa9e4c98c09) 上调用 [inspect、mappingError、convert](../../native/src/TextPointImport.cpp)，再将实际生成的 `points.ply` 交给 [PlyPointCloudLoader](../../native/src/PlyPointCloudLoader.cpp) 的 `load` 和 `visitSourceGeometry`。后者开启 `includeSourceScalars`。仅新增验证材料。

| 合成输入，每份三点 | 复读单位 | RGB 原始范围 | 强度有效数 |
|---|---|---:|---:|
| 三轴均标 mm 的 CSV | mm | 0–255 | 2/3 |
| 三轴标 mm、cm、mm 的 CSV | 未知 | 0–255 | 2/3 |
| 三轴均标 cm 的 CSV，显式选择 16 位颜色 | cm | 0–65535 | 2/3 |
| 无表头七列 XYZ，确认建议映射 | 未知 | 0–255 | 2/3 |
| 标准六列 XYZ | 未知 | 0–255 | 无该列 |

- 核对每点的源索引、双精度 XYZ、显示顶点映回的坐标、RGB 与颜色有效标志。坐标使用可精确表示的小数，未换算单位。例如 16 位绿色原值 32768 在 `text_green` 中保持，8 位显示分量为 128。
- 强度 0、缺测 `NA`、12.5 复读为 0、NaN、12.5，有效标志为 1、0、1，显示编码为 1、0、255。六列 XYZ 不含这三个强度字段。读取显示编码不能替代读取原始值与有效标志。
- 两次读取后逐字节检查原文和工作 PLY，核对转换返回的文件名、原文 SHA-256、列映射和有效计数。混合单位 CSV 与七列 XYZ 的原文摘要不同，但工作 PLY 摘要相同（`598a4e86…`）。请保留原文和映射记录。仅凭工作副本无法还原原始表头、来源身份或未声明的坐标系。涉及实际距离时，需从采集记录确认单位和坐标系。

此前的 [文本映射](rc49-text-cloud-2026-12-27.zh-CN.md)、[编码](rc52-text-encoding-2026-12-27.zh-CN.md)及[数字解析](rc53-text-numeric-2026-12-27.zh-CN.md)主要检查工作副本的内容。[原生 PLY 测试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8193f7f88f30e4fef3d78cd3183aa1c1ea061e9f/docs/validation/rc50-native-ply-2026-12-27.zh-CN.md)用独立构造的 PLY。本次串联转换和复读，不套用 E57 测站元数据约定。

## 复跑

在仓库根目录使用现有 Linux 开发环境和空的可写临时目录 `OUT`。本次使用 G++ 14.2、Qt 6.8.2。QtGui 提供数据类型，入口仅创建 QCoreApplication。测试不接收外部模型。

```bash
: "${OUT:?Set OUT to an empty absolute scratch directory}"
probe=docs/validation/rc55-text-roundtrip-2026-12-27
g++ -std=c++20 -Os -s -pipe -fPIC -ffunction-sections -fdata-sections -Inative/src \
  $(pkg-config --cflags Qt6Core Qt6Gui) "$probe.cpp" \
  native/src/{TextPointImport,PlyPointCloudLoader,QualityMipModelContract,MeshCache,PointCloudCache,ResourceBudget,SceneCoordinates}.cpp \
  -Wl,--gc-sections $(pkg-config --libs Qt6Core Qt6Gui) -o "$OUT/reader" &&
TMPDIR="$OUT" "$OUT/reader"
```

范围限 Linux CPU 合成文件。未验证工程保存重开、GUI、分页、渲染、Windows、GPU、实际测量精度或训练。未修改原生程序、训练来源或锁定检查点。
