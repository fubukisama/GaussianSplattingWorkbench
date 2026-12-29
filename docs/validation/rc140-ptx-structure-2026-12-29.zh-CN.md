# RC140 · Cyclone PTX 整站格位回执

[三语使用说明](../../scripts/ptx_provenance/README.md) · [汇总结果、摘要和构建版本](./rc140-ptx-structure-2026-12-29.json) · [原有 PTX 约定](../PTX_SCANS.md)

用户可选择用 `gsw-ptx-structure export` 写出一份新的本地 JSONL，用 `verify` 从原件重新生成并逐字节核对。需要独立保存的 PTX 与整站工作 PLY 的 SHA-256、原 PTX 导入路径和明确的站号。只核对给定资料的一致性，无法认证资料的采集历史。

## 逐格核对

[RC135 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/77aae604ef0775f693f412e0b8f481edef70dbf5) 的 [readCyclone](../../native/src/PtxImport.cpp) 已在有效点上存储原始序号 `ptx_cell`。这次另读原 PTX 补齐所有缺测位置。先核对两个文件的摘要，私有暂存一份 PTX。原生读取器在调用者指定的原路径对所有站重新执行两遍读取，核对其源摘要、站号和完整工作 PLY 的每个字节。另一路从暂存副本读取前序站和目标站，逐格验证本地坐标、原始序号、强度、原色与有效位，并以行向量独立复算点矩阵。扫描仪位姿单独保留，无需再乘。数值复核允许浮点舍入，整份 PLY 比较仍要求字节完全相同。

- 站号从 1 开始。站内 `sourceRecord0` 从 0 开始且包含空格位，加 `firstRecordLine1` 可定位原文件行。有效点的 `plyVertex0` 从 0 开始。仅本地 XYZ 全零记作无回波，此时顶点号为空。变换后落在世界原点仍有效。
- 强度 0 有效。七列的全零 RGB 保留原值，按现有约定标为缺色并显示灰色，几何仍保留。四列的 `rgbZero` 为空。文件只声明网格尺寸和文件顺序，无法判定行列遍历方向。行列索引、回波编号和总次数均留空。
- PLY 头含原 PTX 的规范路径摘要。换路径的 PTX、错站、局部裁剪、改写属性、颠倒重复点或重编码均可能导致完整 PLY 不匹配。拒绝时保留原件，另核对来源。已丢失的原始路径、旧映射或扫描方向无法靠相似坐标补证。
- 不解析工程里的外部引用。用显式常规文件，输入不接受符号链接。核对结束前再验两份输入摘要。在私有本地目录运行，预留源副本、全部站 PLY 和回执空间。导出以同一文件系统硬链接一次发布，不覆盖同名目标。核验只在临时目录重算。请避免并发改动输入，最终检查与发布之间没有跨文件事务锁。信号在最后一次取消检查之后到达，文件可能已经发布。

## 实际结果

Linux x86-64 CPU，GCC 14.2.0、CMake 3.31.6、Qt Core 6.8.2、Python 3.12.16。单独构建工具、测试驱动和原生读取器，未编译整套桌面软件。独立 CTest **2/2**，失败 0、跳过 0。原测试含 44 个格式拒绝、5 次取消、源变化与重试。新增测试与可选 Pump 复跑中的相同合成案例只计一次。

- 合成 3 站共 16 格，保留 11 点、5 格无回波。包含相同观测分处空格位两侧、同一文件内两个站点的 PLY 负载相同、独立位姿、单位及非单位点矩阵、有效强度 0、全零 RGB、四列无色、中文日文空格路径、CRLF 和无末尾换行。逐站导出和复核均通过。两站的回执行摘要相同，整站身份仍能区分。
- 17 项预设失败用例均实际退出 2，涵盖目标占用、缺失或错误摘要、站号冲突、路径变化、后续站截断、重排、缩短、显示色变化、缺件和错误回执。另在 96,000 格写入过程中发送 SIGINT 得 130，未留下目标，同名重试与核验均成功。写入时另一方创建目标得 2，保留先到文件。源文件与工作 PLY 摘要、长度和修改时间不变。
- 公开 Pump.ptx 整份 **94,464,444 字节**，与 [RC129 已核验的发布摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e65105226a76844651dcc46625a7e075adbda75b/docs/validation/rc129-pump-2026-12-29.json) 一致。只为第 4 站出具并复核回执。190 × 1,358 共 **258,020 格**，有效 **118,053**，无回波 **139,967**。Python 独立逐格校对原 PTX、二进制 PLY 和 JSONL，所有有效点均可排除未应用或重复应用矩阵。单次变换逐轴最大绝对计算差为 8.88 × 10⁻¹⁶ m。该站未观察到有效零强度或全零 RGB，这两项仅有合成对照。差值仅反映数值计算，不能证明测量精度。
- 未验证 Windows、GUI、GPU、安装、其他 PTX 方言、真实设备精度或大规模资源上限。默认导入、PLY、工程、裁剪和训练路径未改动。

## 复跑

从仓库根目录执行。使用已匹配的 Qt 6 Core SDK。此次另传 `-DQT_HEADERS` 和 `-DQT_CORE` 指向隔离开发头和对应库，`-DGSW_NATIVE` 指向按固定提交核验的原生目录。最后一条命令仅在已有下述公开文件时选用，脚本不下载资料。

```sh
cmake -S scripts/ptx_provenance -B build-ptx -DCMAKE_BUILD_TYPE=Release -DGSW_PTX_TESTS=ON
cmake --build build-ptx -j 2
ctest --test-dir build-ptx -V --output-on-failure
python3 -I -B scripts/ptx_provenance/verify.py --exe build-ptx/gsw-ptx-structure \
  --fixture build-ptx/ptx_fixture --pump "$PUMP_PTX"
```

[Pump.ptx](https://sourceforge.net/projects/e57-3d-imgfmt/files/E57Example-data/pump.ptx/download) © Copyright 2008, Carnahan-Proctor and Cross, Inc. [工作组示例与许可第 7、17 节](https://e57-3d-imgfmt.sourceforge.net/data.html)。测试数据按现状提供，无担保。请在本地副本保留署名及许可。仓库只提供程序、合成测试与汇总结果，不含原始扫描、点坐标表、逐格回执或图像。工作 PLY 与回执的文件摘要会随原 PTX 路径变化，逐格行摘要单独不能识别站点。
