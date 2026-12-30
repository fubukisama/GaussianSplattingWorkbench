# RC77 · 区分真实黑色与无效占位色

[RC76 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e653ce479772048efec2840bd8c0d10b9ce066db) · [三语操作说明](../TEXT_POINT_IMPORT.md) · [实测结果](rc77-color-validity-2026-12-28.json)

## 两点对照

```csv
X,Y,Z,R,G,B,text_color_valid
0,0,0,0,0,0,1
1,2,3,0,0,0,0
```

使用“导入文本点云（自选列）”。如果来源明确规定 1 有效、0 无效，选择 R、G、B 三列，将第七列选为“颜色标志”。无表头时若第七列已被建议为强度，先解除该选择。**标志默认关闭，列名不会自动启用它。**

| 实测工作 PLY | 有效颜色数 | 两点的有效位 | 两点的 8 位显示色 |
|---|---:|---|---|
| RC76 | 2 | 1、1 | 黑、黑 |
| RC77 默认 | 2 | 1、1 | 黑、黑 |
| RC77 选取颜色标志 | 1 | 1、0 | 黑、中性灰 (160, 160, 160) |

[原生导入器](../../native/src/TextPointImport.cpp)对预览和完整转换使用相同的检查。去除首尾空白后，标志只接受 `0` 或 `1`。标为有效必须有完整、有限且符合所选编码的 RGB。标为无效仍会检查数值范围，允许已有的缺测标记，保留原始分量。原始颜色和显示色沿用[现有 PLY 字段](../../native/src/TextPointRecord.h)。普通 XYZ/CSV 导出只保留显示色，交换有效位应使用保留源属性的 PLY 或工程。

[映射](../../native/src/TextPointImport.h)不改变原七列和已有强度标志。仅选用时在工程的 `textCloud` 中增加 `colorValidityColumnZeroBased` 和 `colorValidValue`。旧工程不会被重新解释。若以前的工作文件已将两点都标为黑色，需对照原始表重新导入。未改变 PTX 的颜色约定。

## 验收记录

- [原生文本模块测试](../../native/tests/TextPointImportTests.cpp)通过。含 8 位、16 位和归一化颜色、列重排、无表头 XYZ、独立的强度标志。拒绝 13 组错误标志或通道、7 组重复或越界列、无 RGB 与部分 RGB，以及预览后的第 25 行非法标志。未生成部分工作文件。
- [合成对照](rc77-color-validity-2026-12-28.py)中 10/10 次均检查重复选列被拒、提交前取消、换名重试、原始输入和工程文件字节、独立进程重开、[原生裁剪数据层](../../native/src/SourceCropPly.cpp)与源 SHA。比较旧式 JSON `.gsw` 的图层 ID、字段映射、强度设置和原始 PLY。两种未启用颜色标志的对照与 RC76 工作 PLY 逐字节相同，RC76 探针也能读回双标志工程。
- 三点样本同时启用两个标志时，裁剪保留前两点，有效颜色由 2 个变为 1 个，强度 0 和 17 都有效。所有裁剪记录与保留源行逐字节相同。全无效颜色的计数为 0，点和原始分量保留。
- 对双标志裁剪结果实际运行一次定尺度 CLI 的 `inspect` 与 `create-version`。给定 1000 个源单位对应 1 m，两个点的换算符合预期，其他 10 个字段及原模型归档逐字节一致。这是合成基准对照，不代表实测精度。

## 复跑和限制

在 Linux CPU 上使用 GCC 14.2、Qt 6.8.2、Python 3.12.16、NumPy 2.3.5 和 plyfile 1.0.3。将 [RC76 探针](rc76-intensity-validity-2026-12-28.cpp)及 [RC77 探针](rc77-color-validity-2026-12-28.cpp)分别与对应版本的文本导入器链接，复用[已核对的工程与裁剪组件](rc75-scan-attributes-2026-12-28.zh-CN.md)。在仓库根目录执行以下命令。

```sh
python3 -B docs/validation/rc77-color-validity-2026-12-28.py ./probe-rc76 ./probe-rc77 native/worker/scale_constraints.py
```

[选列对话框类](../../native/src/TextPointWindow.cpp)通过独立语法检查。仓库 `scripts/native_i18n.py` 校验了完整目录的 3107 条翻译与本次源码子集中的 63 条消息。显示色指工作 PLY 里的颜色字节。未启动 GUI，未测试屏幕渲染、完整主窗口构建、全源码翻译扫描、完整裁剪 CLI、压缩工程、E57、Windows、GPU、真实扫描或训练。仅交付源码候选，未发布或安装。
