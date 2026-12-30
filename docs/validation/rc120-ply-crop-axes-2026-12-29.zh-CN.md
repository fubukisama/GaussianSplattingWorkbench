# RC120 · 原始 PLY 分块裁剪的坐标列核对

在 [RC117 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/3c22499babd10c51853d40f00e11687f2e135590) 上，普通读取器可读 `X/y/Z`，但原始点云裁剪会拒绝它。若同时存在 `X=25` 与 `x=10`，同一行其余坐标为 0，旧裁剪命令在 X 范围 [10, 12] 内按小写列保留该点并返回成功。普通读取器会拒绝这样的歧义。带有 `SCALE_0` 和 `ROT_0` 的输入也曾被裁剪当作普通点云。

**修复后**，每个坐标轴可用大写或小写，且只能有一列。出现大小写重名时会指出坐标轴并建议在副本中核对。沿用已有高斯字段组合的排除条件，比较时忽略大小写。单独的 `scale_0` 仍可作为普通标量。原始列名、`Tag/tag` 等自定义属性、行内容和顺序保持不变。旧裁剪结果不会自动更新。若旧输入含冲突坐标，请查明各列含义，再用核对过的副本裁剪到新目录。

[实际改动](../../native/src/SourceCropPly.cpp#L56-L89) · [原读取约定](../../native/src/PlyPointCloudLoader.cpp#L501-L516) · [裁剪说明](../SOURCE_CLOUD_CROP.md) · [逐例退出、文件摘要及三语回执](rc120-ply-crop-axes-2026-12-29.json)

## 走主程序的结果

[20 例脚本](../../native/tests/crop/ply_axes.py) 用同一组微型 PLY 调用 `--crop-point-cloud`，经应用启动的真实裁剪子进程写出。基线脚本退出 1，9/20 符合预期。候选脚本退出 0，20/20 符合预期。下表的成功与拒绝分别要求 CLI 退出 0 与 2，并核对 JSON、文件内容和结果目录。

| 场景 | 原有结果 | 候选结果 |
|---|---|---|
| 混合大小写分块 3 例及保留框外 1 例 | 4 次误拒 | 4 次保留指定行 |
| X、Y、Z 分别重名，大写列在前或在后 | 6 次误收，均按小写列裁剪 | 6 次拒绝，无输出 |
| 小写轴与 `scale_0/ROT_0` | 误收 | 拒绝 |
| 普通三种编码及拒绝后原目标重试 | 4 次成功 | 4 次成功，20 个文件 SHA-256 全同 |
| 缺轴、完全同名、已占目标、其余两组高斯字段 | 5 次拒绝 | 5 次拒绝，已有结果未改动 |

每份输入 6 行，坐标列顺序为 Z、X、Y，含共享面下方一个双精度间隔、边界点、同坐标不同属性的两行及框外点。两个分块应分别保留原行序号 [0, 2] 和 [1, 3, 4]，框外为 [5]。用独立手工行号比对整份 PLY 和投影旁文件，包含 ASCII 制表符与 CRLF、小端和大端字节、16 位颜色、有效黑色、零强度、两个独立有效标志及无效占位。分块计数、有效属性数量、强度范围、回执和 `crop.json` 一并核对。每次复查输入和原始投影文件字节。

- 同一组单点普通、混合、重名及缺轴文件在基线和候选的 `--rebuild-point-cache` 上均为两次成功、两次拒绝。候选三语重复轴 CLI 回执 3/3 与现有词库替换占位符后相同。词库验证通过，覆盖 2,978 条界面消息与 3,116 个词条。
- 独立调用既有 [grid_files.edges](../../.github/qa/cloud-crop/grid_files.py) 通过。12 次 CLI 调用包括三种编码共 15 个分块、空选区、错误范围、超限网格、截断、坏数值、2DGS、3DGS、网格拒绝和单独测量标量保留。只复用了该子检查，未运行 Windows 整组。
- [QtCore 探针](../../native/tests/crop/PlyCropCancelProbe.cpp) 调用同一 `runWorker`。在回调值 59 和 78 发出取消，两次都没有成功清单。删除掩码对应的源摘要不符时拒绝。同一目标改用正确摘要重试，保留 ID 9 和 8，删除同坐标的 ID 7，框外 ID 11 排除。源文件和掩码逐字节未变，探针退出 0。公开 CLI 无取消参数，此项只验证核心回调及调用者的提交条件，未测试窗口取消。

## 来源与复跑

[RC117 测试台账](rc117-file-history-cpu-qa-2026-12-28.json) 已覆盖 E57、PTX、LAS 编解码、文本属性交换、模型导出及资源预算等路径。[文件裁剪组](../../native/CMakeLists.txt#L1564-L1571) 仅在 Windows 注册。此前的普通加载与几何访问者检查没有覆盖独立裁剪解析器。本轮接入该组的 files 分支，实际在 Linux 单跑新脚本和既有子检查，新增整组 CTest 运行数为 0。没有重跑解释器、文件对话框或多模型导出。

在隔离的 Linux x86-64 CPU、Qt 6.8.2、GCC 14.2.0、Python 3.12.16 上复用 [RC107 构建](rc107-cumulative-2026-12-28.json)。1,047 个原生文件重算得到 RC117 原生树。按 CMake 生成的编译命令重编一个源文件，在静态库副本中只替换该成员，其余五个成员摘要不变。按原 Ninja 链接参数重链一份主程序。未改原构建或系统设置。

| 对象 | 标识 |
|---|---|
| 原生树，基线 | `a9182867429d0c96402eb1be4a063a16bec19dd2` |
| 原生树，含新增测试 | `86867d6c78e00fcc8d45fe93fa83d6e1fe8f6ec0` |
| 基线 Linux ELF SHA-256 | `ce6cfc56c5837018e53050c4f9841b836c800544c028cc3de9ecd5184a6d45c7` |
| 候选 Linux ELF SHA-256 | `2f3ca35cec230918035d8f1aad8544f263ad11017a71fb9947cc15827913f6ee` |
| 候选 SourceCropPly.cpp SHA-256 | `986e87fdb7f1eca81c150144ddc3571bafbdd513b2b1607e1d0e12d4a37fbb87` |

在源码根目录、已有匹配依赖的隔离环境中，令 `APP` 指向对应版本的应用，`BUILD` 指向其已构建的原生目录，`QA` 指向新的测试目录。测试脚本对两个程序使用同一版本。探针复跑需匹配的 Qt6Core 开发文件和该版本的两个静态库。

```sh
python3 -B native/tests/crop/ply_axes.py "$APP"
python3 -B scripts/native_i18n.py
c++ -std=c++20 -Inative/src $(pkg-config --cflags Qt6Core) \
  native/tests/crop/PlyCropCancelProbe.cpp "$BUILD/libgsw_las_points.a" \
  "$BUILD/libgsw_laszip.a" $(pkg-config --libs Qt6Core) -o "$QA/worker-probe"
"$QA/worker-probe"
```

既有网格检查需要仓库原有 QA 依赖。此次复用了已核验的 laspy 2.6.1 和 lazrs 0.7.0，检查了其 RECORD 中 45 和 5 个带摘要的文件。网格检查本身只构造 PLY。

```sh
python3 -B - "$APP" "$QA" <<'PY'
from pathlib import Path
import sys
sys.path.insert(0, ".github/qa/cloud-crop")
from grid_files import edges
root = Path(sys.argv[2]) / "edges"
root.mkdir()
edges(Path(sys.argv[1]).resolve(), root)
PY
```

仅验合成数据和增量重链的 Linux 应用。没有测量速度、实景精度或全量兼容性。未做全新构建、完整 GUI、Windows、硬件 GPU、训练、真实扫描、安装或发布。未更改训练、历史工程、输入指纹、默认单位或工作流配置。
