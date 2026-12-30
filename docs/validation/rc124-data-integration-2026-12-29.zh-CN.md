# RC124 · 点云裁剪与场景导出交接

**取本页所在提交的[源码](../../native)，核对原生树 `c4579f0bbebcfdbfd15fff2e1d363475a4d92f97`。** 该候选通过 Linux CPU 合成数据验收。未发布、未安装。

[RC117 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/3c22499babd10c51853d40f00e11687f2e135590) · [第一父 RC120](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3d5d74e9107afb503f6b909cb18b8cf8d1b8d269) · [第二父 RC122](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/003c438d9a53f1bad0555b376dd21617fd721ccd) · [逐项退出、文件和程序摘要](rc124-data-integration-2026-12-29.json)

- [原始点云裁剪](rc120-ply-crop-axes-2026-12-29.zh-CN.md)接受唯一的大小写坐标轴。若同一轴有多列，先核对原件，在副本中明确选列，再裁剪到新目录。历史输出不自动重写。
- [场景变换导出](rc122-survey-scale-2026-12-29.zh-CN.md)保留普通点云上独立的 `scale_0` 原值。不推断该列的物理含义。有其他高斯字段线索时仍执行严格检查。裁剪成功本身不能证明模型适合写入变换。

## 本次实测

| 入口 | 结果 |
|---|---|
| 实际应用 `--crop-point-cloud` | 20/20，逐项回执和输出摘要与 RC120 相同。既有网格子检查另调用 12 次，三种编码共 15 个分块。核心取消两次，源摘要冲突拒绝，重试成功。 |
| 真实单模型导出函数 | RC122 定向 13/13，含 12 个数据行和一项覆盖 11 种拒绝输入的检查。既有相关回归 15/15。两组均退出 0，无跳过，已扣除初始化与清理。 |
| [裁剪、变换、重读及再裁剪](rc124-data-integration-2026-12-29.py) | ASCII、小端和大端 3/3。6 行先裁至 5 行，同坐标的 ID 44 和 13 只删除 44，重读顺序为 91、13、4000000123、42。 |

最后一行使用混合大小写坐标、逐点 `scale_0`、16 位 RGB、零强度、有效黑色与无效占位。保留的有效强度数由 4 变 3，有效颜色数由 3 变 2。输入及原投影旁文件未动。裁剪保留投影，变换后保留米单位、清除旧坐标系。目标旁文件冲突时原结果保留，进度 99 请求取消后旧文件仍在，同名重试成功。逐字段重读和完整 PLY 字节均符合手算，再裁剪字节相同。

## 构建与复跑

两父相对 RC117 只有三份更新日志重叠，每种语言各保留两项。六个原生源码及测试文件和四份原验证记录均沿用各自父提交。复核 41 项已有 SDK 记录，按 CMake 3.31.6 的编译参数与原链接行建立独立 Ninja 增量构建。重编裁剪解析器、应用与测试各自的 PLY 加载器、测试单元和取消探针。重新生成的三语资源与原件相同。首轮链接后，核对脚本因库成员临时名 `crop.o` 退出 1。恢复原名 `SourceCropPly.cpp.o` 后原检查通过，库与 RC120 字节相同，重新链接的三个程序摘要与首轮一致。

**Linux 主程序 SHA-256** `bb590866294185729cd4b6fe2128faf2d6b78e034622b918447c1766f0b9a888`

在对应的可信 Linux 构建中，`APP` 指向应用，`TEST` 指向 `gsw_model_export_tests`。另用该测试目标的编译与链接参数单独构建[探针](rc124-data-integration-2026-12-29.cpp)，把测试主单元 `ModelExportTests.cpp` 替换为探针单元，另存可执行文件为 `PROBE`，其余对象原样复用。在仓库根目录及独立临时环境执行。

```sh
python3 -B -I native/tests/crop/ply_axes.py "$APP"
"$TEST" bakesSurveyScalar rejectsNonIsolatedSurveyScale
python3 -B -I docs/validation/rc124-data-integration-2026-12-29.py "$APP" "$PROBE"
```

[RC119](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6d2a93252c45fd58a8f1c93c8431097d4e2a3d70/docs/validation/rc119-gui-acceptance-2026-12-29.zh-CN.md) 的 RC117 离屏文件历史 8/8，多模型导出 0/3，均在触发导出前退出。[RC121](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/079eeb8da492f62c691c8cbc4655ce7f42384662/docs/validation/rc121-render-readiness-2026-12-29.zh-CN.md) 的渲染生命周期修改仍单列，需验证有效图形上下文恢复。未合入 RC123。本轮未重跑界面或整组 CTest，未做全新构建、Windows、硬件 GPU、真实扫描、实际训练或物理精度验证。
