# RC96 · 直接用 RC94 主程序复核 PLY 分页缓存和原件裁剪

[固定的 RC94 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cef743e28c0ca408654946ca0a9c42d3ec1fafd6) · [三语使用说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/PLY_CACHE_REFRESH.md) · [本轮构建与测试记录](./rc96-rc94-build-and-cli-2026-12-28.json) · [可独立复跑的属性检查](./rc96-rc94-build-and-cli-2026-12-28.py)

在 Linux 上通过项目正式 CMake 入口链接 `Gaussian Scene Workbench`，实际执行 [main.cpp](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/native/src/main.cpp#L161) 分派的两个无窗口命令。**独立点云只改颜色和强度显示码时，重建前后成功回执可完全一样，缓存内的点记录仍应更新。** 本轮直接读取叶节点核对了这个区别。RC96 只增加文档、回执和测试脚本。

| 核对对象 | 标识 |
|---|---|
| RC94 提交 | `cef743e28c0ca408654946ca0a9c42d3ec1fafd6` |
| Git 树 | `efd2d000aecdb160608acb689057b9b72bb20d0a` |
| native 子树 | `9ed17db1a4f10236122407cbef4b2d24047bb999` |
| 本次 Linux x86-64 ELF | 31,543,248 字节，SHA-256 `4d5c99de81698455f9a263b1f224f1e8153e63a982d07451216556e6ab194284` |

## 用户入口实测

### 显式重建

使用新临时目录下的合成 PLY，调用 `--rebuild-point-cache`。两组测试均在程序外保留原件，测试前后检查摘要。有关范围和恢复建议见 [RC94 兼容报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc94-cumulative-2026-12-28.zh-CN.md)。

| 测试 | 结果 |
|---|---|
| 原路径、长度和毫秒时间相同的替换 | 250 字节 ASCII 从红点 X=1 换为蓝点 X=8。508,968 字节二进制从米制 X=650000.125 换为毫米制 X=650000125。重建后 2/2 与新路径的参考载荷、坐标框架一致，重开命中新索引 |
| 拒绝与保全 | 缺参数、缺文件退出 2。网格、高斯退出 1。短读两例退出 1，保留旧索引，复位后成功。预先存在信号文件退出 3 |
| 较大样本 | 普通、文本工作、E57 工作 PLY 各 262,147 点。重建后 3/3 与参考载荷一致，原始材料和工作文件共 10 份 SHA-256 保持 |
| 实际进程取消 | 见[协作取消脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc92-ply-cache-refresh-2026-12-28-cancel.py)。观察到建库目录后才写入信号。262,147 点进程退出 3，旧索引和数据文件均未改变。保留信号，换路径重试，载荷与首次相同 |

以上使用 [RC92 驱动](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc92-ply-cache-refresh-2026-12-28-checks.inc)对应的 RC94 测试程序，以新链接的主程序作为 QProcess 的实际命令目标。普通打开、读取结果、旧删点/观察快照/资源租约拒绝、提交前再次换版以及阶段内取消由原生 API 复核。程序回执与 API 检查合成的两份记录，分别与 RC94 的重建、进程取消记录逐字节一致。没有将内部回调测试算成外部进程取消。

### 只改属性时为什么要核对缓存

新脚本生成两点 ASCII（248 字节）与小端二进制（289 字节），每组前后 XYZ、单位、大小、修改时间和点数均相同。第一点从红色、强度码 0 变为黑色、强度码 1，第二点从黑色、码 1 变为蓝色、码 0。码 0 表示无有效强度，码 1 是可用于有效零值的显示码，不能反推原始读数。通过 [当前 v3 索引和 16 字节预览点布局](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/native/src/PointCloudCache.h)解出全部叶节点，按 X 对照两点。

两组退出序列均为 0、3、1、0，依次为成功、预先取消、短读失败、恢复重试。取消及失败后缓存目录清单和摘要与初次成功时相同。最后索引指向新载荷，先前载荷未改变。两种编码的新版载荷 SHA-256 同为 `e549016eb1d920d2538b2023829bbfc2fa1367cf621e83aee7b382c553f5efe6`。

### 原件裁剪

复用 [RC93 裁剪脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1785c2781fe57a99bac70b6f74c210b18295b8e1/docs/validation/rc93-native-build-verification-2026-12-28.py)，直接运行 `--crop-point-cloud`。包含中日文和空格的路径下，6 行保留 4 行，两块各 2 行。核对共享边界、原行号、单位注释、RGB、强度、有效位、零值与占位内容。首次写出、同目录拒绝、换名重试依次退出 0、2、0，已有目标与原文件均保持。两份 PLY 和 crop.json 的三项 SHA-256 与 RC93 相同。

## 构建与复跑

本轮重用 [RC93 的隔离构建依赖](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1785c2781fe57a99bac70b6f74c210b18295b8e1/docs/validation/rc93-native-build-verification-2026-12-28.zh-CN.md)和其中已备好的无 pip 解释器。复核 Debian 三份签名、Packages.xz 摘要和长度、24 份 deb 的元数据及 SHA-256、41 项 SDK 与编解码器文件、libE57Format 3.5.0 原归档 SHA-512 与静态库摘要。没有重下依赖、安装软件或更改系统。

用 RC94 Git 对象核对完整 native 子树 1,047 个普通文件及另外 11 份构建、说明和脚本文件，共 18,532,139 字节。使用新的构建目录，未复用 RC91 应用目标文件。GCC 14.2、CMake 3.31.6、Ninja 1.12.1、Qt 6.8.2、Xerces-C 3.2.4，默认空构建类型，`BUILD_TESTING=ON`。与 RC93 相比，统一替换 SDK、编解码器、源码及构建目录前缀后，570 条编译命令一致，登记的 190 个 CTest 名称一致。三语各生成 3,112 条完成翻译。

主程序目标本轮先构建，耗时 211 秒。编译器输出 246 条警告，其中 193 条字段初始化缺省、38 条缩进歧义。和 RC93 先构建首批测试再构建主程序的两段日志合计相符。没有压制诊断。用时只描述本次构建，不用于推断运行速度。

最初两条验收包装命令遗漏了日志函数，分别因脚本变量未定义和命令名错误退出 1、127。当时尚未启动 CLI 和 CTest。补齐包装函数后沿用同一二进制和原测试条件。RC93 首次导出失败与解释器缺少 plyfile 有关，本轮一开始即使用可导入 plyfile 1.0.3 的已核验解释器，保留项目对子进程环境的原处理。

### CTest 结果

构建 19 个测试目标用时 105 秒。另有 2 条编译警告，分别涉及弃用接口和忽略返回值。20 项选测在第一次实际执行中全部通过，CTest 耗时 19.77 秒。未选 170 项。再次用 CMake 检查主程序和 19 个目标时，Ninja 返回无待构建项。源码、依赖和二进制摘要复核通过。

| 分组 | 实际结果 |
|---|---|
| RC93 原 13 项 | 13/13。含点云文本、PTX、E57、可移植工程、工程文档、生成历史、模型导出、Full Mip PLY、预算、场景格式、CPU 深度排序、翻译和测试设置 |
| 追加 7 项 | 7/7。几何产品识别、模型定尺度坐标、场景显示映射、尺度约束报告、相机轨迹、模型交互、上传队列预算 |
| 13 个 QtTest 汇总 | 356 行通过、0 行失败、7 行跳过，含初始化和清理。行数与 CTest 项数分开计 |

工程文档套件实际通过了大点云常驻和分页、局部显示与全局坐标、八叉树建立及失效、混合 E57 站点重开等检查。模型导出套件 60 行通过、3 行跳过，包含真实 Python 子进程处理的合成导出。7 个跳过项分别需要真实网格、坐标、Gaussian 烘焙、SPZ、GPU 训练模型、Full Mip 训练产物和外部生成的相机包。本轮没有指定这些材料。LAS 交换测试所需的 laspy 在当前解释器中不可用，未安装，列为未选。Windows 专属裁剪测试未在 Linux 注册。

启动时使用与 RC93 相同的 SDK、编解码器及隔离环境前缀。新构建的配置、目标、筛选命令和测试名均见 JSON。给 `GSW_CAMERA_SCALE_EXPORT_ROOT` 指定源码根目录，`GSW_CAMERA_SCALE_EXPORT_PYTHON` 指向上述已备解释器。所有测试材料均为合成副本。复跑实际 CLI 可使用以下四条命令，输出目录须为新目录。

```bash
python3 -B smoke.py "build/Gaussian Scene Workbench" smoke-evidence
python3 -B docs/validation/rc96-rc94-build-and-cli-2026-12-28.py "build/Gaussian Scene Workbench" cache-attributes
"$VERIFY" "$FIXTURES" "$PWD/build/Gaussian Scene Workbench"
python3 -B "$RC92_CANCEL" "build/Gaussian Scene Workbench" "$FIXTURES/262147/text.ply"
```

其中 `smoke.py` 为上文链接的 RC93 脚本。`VERIFY` 为按 [RC92 构建说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc92-ply-cache-refresh-2026-12-28.zh-CN.md)以 RC94 源码和 `RC92_CHECKS` 编译的核心检查程序，`RC92_CANCEL` 指向上文协作取消脚本，`FIXTURES` 为 [RC90 生成器](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc90-native-ply-loader-2026-12-28-fixtures.cpp)的合成输出目录。新增的属性脚本仅依赖 Python 3.11+ 标准库和主程序，按小端 Linux 布局核对缓存。

## 仍需另验

普通重开仍按路径、大小和修改时间快速判断。原路径被等长同时间版本替换时，普通重开仍可能读到旧点。仅对确认独立、写入已结束、视图已关闭的普通 PLY 请求重建。旧工程需要旧原件时保留原版，给新文件另起名称并单独核对。重建不检查所有工程引用，不自动重绑删点记录、历史版本或训练来源。没有排除最终核对后的并发写入或迟到取消。

已链接和运行 Linux 主程序的指定无窗口入口，未运行图形界面、OpenGL 渲染、实际 GPU、扫描仪、训练、Windows、完整全部目标或全部 CTest。未生成安装包、发布或安装。本报告不改变既有历史失败、跳过和独立实验的结论。
