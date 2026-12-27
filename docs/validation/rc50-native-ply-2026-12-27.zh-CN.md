# RC50 普通点云在三种 PLY 编码下的原生读取

[RC50 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6407bf368cade5c2311d5e8b9c0add572e98a894) · [QtCore 探针](rc50-native-ply-2026-12-27.cpp) · [合成文件及断言](rc50-native-ply-2026-12-27.py) · [实测结果](rc50-native-ply-2026-12-27.json)

**9/9 份点云在两条读取路径都通过，未发现需修改产品的差异。** 同组的 ASCII、二进制小端、二进制大端各有不同的原始 SHA-256。三者的读取结果逐字段相同。保留原文件，重编码后的文件不继承原有来源身份。

[此前验证](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8e1708ac3a7351b87d9b908eec5f5932659a33c1/docs/validation/rc47-ply-encoding-2026-12-27.zh-CN.md)覆盖 Python 几何与定尺度后端。[原生裁剪](rc37-point-sampling-2026-12-27.zh-CN.md)检查原始行与有效计数。[现有原生测试](../../native/tests/WorkspaceDocumentTests.cpp#L473)还覆盖高斯球谐等场景。本次单独对照普通点云在[桌面载入](../../native/src/NativeViewport.cpp#L5623)与[导出前读取](../../native/src/ModelExport.cpp#L634)中的表现，直接调用 [PlyPointCloudLoader](../../native/src/PlyPointCloudLoader.cpp) 的 `load` 和 `visitSourceGeometry`。未启动窗口或导出文件。

| 每组两点，三种编码 | 单位 | 载入与原始属性 | 自动显示平移 |
|---|---|---:|---|
| float XYZ、uchar RGB | `comment unit cm` | 3/3 | 否 |
| double XYZ、ushort RGB | `obj_info units mm` | 3/3 | 是 |
| double XYZ、uchar RGB | 未声明，仍未知 | 3/3 | 是 |

- 18 条点记录按源索引核对。属性交错排列，检查 RGB 原值及归一化值、双精度强度 −1.25 与 0、无符号编号 4000000001 与 7。源属性由访问器读取，不能从显示顶点推定保留了全部字段。
- 大坐标的两个 X 为 1000000.125 和 1000000.375。将局部显示坐标映回全局坐标后与原值相等。本组数值可用二进制精确表示，未测任意小数的精度或物理误差。
- 另有一份结构完整的二维 XY 标量表。[记录长度检查](../../native/src/PlyPayload.h)通过，但两个读取入口都明确要求标量 X、Y、Z，均未返回点。未自动补 Z。全部 10 份源文件逐字节未变，Python 与 Qt 所算 SHA-256 逐一相同。

## 复验

在已有 Linux 开发环境中使用仓库根目录及空的可写目录 `OUT`。本次用 G++ 14.2、Python 3.12.16、Qt 6.8.2，复用同源码的坐标对象文件。下例直接列出该源码。QtGui 提供原生类型，程序仅创建 QCoreApplication。

```bash
probe=docs/validation/rc50-native-ply-2026-12-27
g++ -std=c++20 -Os -pipe -fPIC -ffunction-sections -fdata-sections -Inative/src \
  $(pkg-config --cflags Qt6Core Qt6Gui) "$probe.cpp" \
  native/src/{PlyPointCloudLoader,QualityMipModelContract,MeshCache,PointCloudCache,ResourceBudget,SceneCoordinates}.cpp \
  -Wl,--gc-sections -s $(pkg-config --libs Qt6Core Qt6Gui) -o "$OUT/reader"
TMPDIR="$OUT" python3 -B "$probe.py" "$OUT/reader"
```

仅此小组 Linux CPU 合成验证。未执行完整原生套件、交互导入、工程重开、分页、实际模型、渲染、Windows、GPU 或训练。沿用 [RC50 历史限制](rc50-2026-12-27.zh-CN.md)。本分支仅增加验证材料，未发布、未安装。
