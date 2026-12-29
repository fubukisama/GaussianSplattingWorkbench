# RC149 · 新图层定位与扫描来源回执的兼容性

[中日英使用页](../OPT_IN_TOOLS.md) · [实测结果和 SHA-256](rc149-cumulative-placement-tools-2026-12-29.json) · [交叉复核脚本](rc149-cumulative-placement-tools-2026-12-29.py) · [合成 E57 网格](rc149-cumulative-placement-tools-2026-12-29.cpp)

RC149 将 [RC146](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/83751818e086e62d0726502e746956684ba491aa) 的桌面源码和 [RC147](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d37e006cf3e21a9da3b644de8574669731dfff77) 的独立工具放在同一候选中。两条分支共同起点为 [RC135](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/77aae604ef0775f693f412e0b8f481edef70dbf5)。仅三份更新日志重叠，保留两边条目。全部 26 个工具文件来自 RC147，原生子树逐字节沿用 RC146 的 `37afb77f24bea91b44079bbfa5ad34675d311c4f`，核对了 18 个锁定训练源文件。没有改训练、项目格式或回执格式。

## 用户要区分的两件事

1. 按源坐标裁剪并添加到工程时，桌面程序对每个新图层补偿旋转中心改变造成的位移。核对父子层的同一点。**旧工程保留原先保存的变换**。若旧分块错位，请先保留原件，在副本中从核实过的父层重新裁剪。
2. E57、PTX 命令按完整原站记录核对来源，裁剪默认关闭。即使回执匹配，仍须单独核对场景放置。普通裁剪目录无法补出独立的历史证据。两种工具都使用原生 `Partition` 的定义，RC146 调整了类布局和写入接口。应从同一版本头文件和实现重编，避免混用旧对象。

## 确认定位信息仅用于工程

[原生工作进程](../../native/src/SourceCloudCrop.cpp)仅在 `prepareLayers` 开启时返回每块的 `placementBounds`，写出公开 `crop.json` 前移除此字段。两个工具走普通裁剪模式，保留了清单摘要和分块独立重放验证。没有为通过检查放宽任何比对。

- 分别以原版和候选原生源码重编两种工具。每种格式用同一份合成原件和 6 点工作 PLY，覆盖不删点、删除第 0 行和删除第 1 行。前两行位于同一坐标。每组分别由新旧工具生成，再交由另一版本验证。6/6 组完整包逐字节一致，12/12 次跨版重放通过，12/12 次对已有目标重建均拒绝且未修改原包。默认构建只启用整站功能，两个裁剪命令都拒绝。整站回执可双向验证。
- 在同一批 6 组输入上，真实应用的新增图层工作进程给出预期首点、最小值和最大值。两块的 X 范围分别为 2 至 3、4 至 6。只有私有回执携带定位数据。各组公开的两份 PLY 和 `crop.json` 与扫描工具输出完全相同，整套来源文件无私有字段。
- 同一版本内交换两个重合点的删除选择时，E57 仍得到相同的公开点文件，但来源记录和 `lineage.json` 不同。PTX 的原始格位不同，首块 PLY 也不同。两种格式均拒绝错用另一种格式的整站回执、改变分块条件和覆盖已有目录。
- 合成 E57 的 8192 点与注册 PTX 测试的 96000 点均在私有清单生成后验证了取消和占用冲突。取消退出 130，目标被占用退出 2，已有标记保留，未发布半成品，同一路径正常重试并验证全部点。该检查使用本次生成的临时数据。

## 本轮实际运行

| 路径 | 结果 |
|---|---|
| E57 正式 CTest | 3/3，字段、整站、裁剪。裁剪用例含 21 项预期拒绝 |
| PTX 正式 CTest | 3/3，原生导入、整站、裁剪。裁剪用例含 30 项预期拒绝 |
| RC146 工程定位探针 | 4/4，未编辑、旋转平移、大坐标双精度和 ASCII float，样本最大偏差均为 0 厘米 |
| RC146 应用裁剪对照 | 4/4，与 RC135 对比 ASCII 和二进制输出、已有目录拒绝、换名重试 |
| 工程和原生取消 | 原有 10/10 项，另有 2 个生命周期钩子。取消进度 59、78，摘要错误拒绝，合法重试完成 |
| 可选只读诊断 | 3DGS 和 2DGS 各 5 个合成场景，全量与显式快速结果一致。绑定匹配仍为 `hold`，错配拒绝 |

扫描工具使用现成 Qt Core 6.8.2、libE57Format 3.5.0、Xerces-C 3.2.4、GCC 14.2 和 CMake 3.31.6，在独立目录分别构建旧版开、候选开及候选默认关。编译清单指向各自的原生源码。新构建的 E57 与 PTX 裁剪程序 SHA-256 分别为 `653e49bc16f4b11a541340d09cbf674944247ae6baae25d439942a38642016e4` 和 `9c3497d1336863549fbede4eab0298274f8012bc42c114e734f74fbdf680fdde`。

同一原生树的 RC146 Linux 应用和工程探针经校验后重新运行。应用 SHA-256 为 `58e8dad745b30fffa9309e3d116e3ed2c0b38c05be64a874d95ef6f6258c274b`，来自 RC146 增量链接。本轮没有重新构建桌面程序。只验证 Linux CPU 合成数据及无窗口入口，未运行可见界面、OpenGL、Windows、硬件 GPU、真实扫描、实际训练、安装或发布。实测字节等价限同一输入、路径和工具链，不保证另一目录下的 PTX 身份、跨平台二进制或现场精度。

## 复核方法

在两个独立源码目录中使用 [E57](../../scripts/e57_provenance/README.md) 和 [PTX](../../scripts/ptx_provenance/README.md) 说明所列的已核实依赖。以下为 [交叉复核脚本](rc149-cumulative-placement-tools-2026-12-29.py) 所需的新构建目录名。每个目录使用对应的 `-DGSW_NATIVE` 指向指定版本的 `native`。

| 目录 | 原生源码 | CMake 选项 |
|---|---|---|
| `build-e57-old`、`build-e57-on` | RC147、RC149 | `-DGSW_STRUCTURE_CROP=ON -DGSW_STRUCTURE_TESTS=ON` |
| `build-ptx-old`、`build-ptx-on` | RC147、RC149 | `-DGSW_PTX_CROP=ON -DGSW_PTX_TESTS=ON` |
| `build-e57-off`、`build-ptx-off` | RC149 | 不传各自的裁剪及测试参数 |

在候选源码根目录下执行。变量分别指向包含上述目录的工作区、匹配 Qt 的头文件和核心库、包含 E57SimpleWriter.h 的目录、E57 静态库、Xerces 动态库及已验证的桌面程序。旧版构建仅需结构工具和相应的合成夹具。

```sh
ctest --test-dir "$WORK/build-e57-on" -V --output-on-failure
ctest --test-dir "$WORK/build-ptx-on" -V --output-on-failure
c++ -std=c++20 -fPIC -I"$QT_HEADERS" -I"$QT_HEADERS/QtCore" -I"$CODEC_HEADERS" \
  docs/validation/rc149-cumulative-placement-tools-2026-12-29.cpp "$E57_ARCHIVE" "$XERCES_LIB" "$QT_CORE" -o "$WORK/grid-writer"
python3 -I -B docs/validation/rc149-cumulative-placement-tools-2026-12-29.py \
  --build-root "$WORK" --app "$APP" --writer "$WORK/grid-writer"
python3 -B -m scripts.test_training_diagnostic_handoff -v
python3 -I -B docs/validation/rc147-opt-in-tools-2026-12-29.py
```

[RC146 工程与双版本应用复核](./rc146-layer-transform-2026-12-29.zh-CN.md)列出原生探针入口。所有测试输入均为合成数据。脚本只对自己生成的夹具计算测试摘要，实际使用时应另行保管来源与回执摘要。
