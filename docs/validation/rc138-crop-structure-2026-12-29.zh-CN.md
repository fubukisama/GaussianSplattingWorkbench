# RC138 · 新建 E57 裁剪时保留逐点来源

[使用说明](../../scripts/e57_provenance/CROP.md) · [汇总与摘要](./rc138-crop-structure-2026-12-29.json) · [原生实现](../../scripts/e57_provenance/crop.cpp) · [验收脚本](../../scripts/e57_provenance/test_crop.py) · [RC136 固定基线](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/628831594038d3842457fbcdc6b8bd34ef142720)

**旧裁剪不能补认。** 在六点合成站里，前两个顶点的坐标和全部 PLY 字段完全相同，原始回波编号不同。分别删除第一个和第二个顶点，再用相同选框和网格分别调用原生裁剪子进程。两次 `crop.json` 和全部分块 PLY 都逐字节相同，留下的回波不同。新工具对两份结果生成不同的追溯摘要，在受影响的分块保留正确的原始记录号，未受影响的分块对应表一致。

## 新建与核验

1. 启用独立构建选项 `GSW_STRUCTURE_CROP=ON`。默认关闭。为 `crop-create` 指定可信的 E57、整站 PLY 和 RC136 整站回执及其独立摘要。输入原始站号和米制选区，明确选择无删点，或指定已保存的 `GSWEDIT1` 及其可信摘要。工具调用原有[整站核验](../../scripts/e57_provenance/main.cpp)和[原生删点记录读取](../../native/src/ScenePointEdits.cpp)，检查点数及绑定的完整 PLY 摘要。不会读取工程内路径、其他外部引用或未保存的删点状态。
2. 通过原有 [runWorker](../../native/src/SourceCloudCrop.cpp) 生成原样的清单和 PLY。另一次用同一[原生分块器](../../native/src/SourceCropPartition.cpp)把完整站的每一条有效记录与对应的原始顶点字节一起分块。分配前核对完整回执和序号。分配后逐块核对文件名、单元、行数、顺序和逐行字节。无效坐标留在整站回执中，缺失结构字段保持 null。
3. 每块对应表按分块 PLY 的顶点顺序逐行保存整站回执的原数组。新 `lineage.json` 绑定来源、删点选项、清单和每块两个文件的摘要。结束前重查输入，Linux 用一次不替换已有目标的目录改名发布。**另存标准输出中的 lineageSha256 和原参数。** `crop-verify` 会重新计算整站与完整裁剪，并按新生成的文件名核对整个目录，拒绝缺件、多件或字节变化。严禁以当前待查清单临时计算的值代替独立保留的摘要。

## 验收结果

- 在隔离 Linux CPU 环境重新编译 E57、工作 PLY、裁剪、删点和验证工具。开发中首次编译因共享错误类型声明缺失而失败，声明移入共用头后重编成功。最终独立 CTest **3/3** 通过，包含原 E57 字段、RC136 整站和本次裁剪测试。原 RC136 二进制、新默认关闭构建与启用裁剪构建对旧合成站点回执的复核输出逐字节一致。
- **7/7** 组合成新建与复核。双分块无删点各 3 条，两种删点选择均为 2 和 3 条。恰在内部面上的顶点进入较高编号块，外边界包含最小值与最大值。另测规则网格含无效行、稀疏乱序、无网格球坐标、闭盒外部四组，分别保留 4、6、5、2 条。原生对照来自 [CLI 和 runIsolated 子进程](../../scripts/e57_provenance/control.cpp)，普通清单及分块字节一致。
- **21/21** 个拒绝场景符合预期。包括来源不同而整站 PLY 相同、删点记录缺失或换成同点数的其他记录、两种删点结果相同但记录不同、历史裁剪无绑定、选区或清单不符、重排顶点、换表、缺件及已存在目标。输入和旧结果未改变，空闲路径重试可复现同一摘要。
- [工作组第 5 节 Pump A V1](https://e57-3d-imgfmt.sourceforge.net/data.html)沿用 RC136 已固定的原始文件、整站 PLY 和回执摘要。从 465,603 点按 RC134 的闭盒规则保留 **4,657** 条，三个回波编号分别为 **914、1,530、2,213** 条。按原始二进制页独立解码结构列并另算闭盒选择，逐行一致。原生清单及 PLY 与普通 CLI 逐字节相同。私有目录已经生成 `crop.json` 后取消，退出 130 且无发布。同期目标抢先出现则退出 2，先到内容不变。原名字重试和复核均成功。

## 证据范围

[原样本](https://sourceforge.net/projects/e57-3d-imgfmt/files/E57Example-data/pumpARowColumnIndex3ReturnIndex.e57/download) © Copyright 2008, Carnahan-Proctor and Cross, Inc. 工作组第 17 节许可允许测试和改格式，非纯二进制副本需保留版权声明，按现状提供且无担保。额外回波由工作组生成。仓库不含扫描、图片、坐标或逐点对应表数据。

本工具验证新指定输入与选择的确定性复算，无法证明操作者、旧工程历史或字节完全相同的记录曾被调换。相同整站 PLY 的删点记录无法单独证明是哪个工程生成的。请独立留存所选来源与删点记录。投影、相机尺度或质量旁文件不在此模式的支持范围内。保留原 E57。工具不恢复厂商扩展、影像或点组。输入应在复核期间保持静止，最后一次取消检查后发布仍可能先完成。未验断电、网络盘、Windows、完整桌面、GPU、真实训练或仪器精度。未安装或发版。

按[构建说明](../../scripts/e57_provenance/CROP.md)完成构建，提供本地经核对的原件路径即可额外复跑公开样本。

```bash
python3 -I -B scripts/e57_provenance/test_crop.py --exe "$BUILD/gsw-e57-structure" \
  --fixture "$BUILD/structure_fixture" --control "$BUILD/crop_control" --pump "$PUMP"
```
