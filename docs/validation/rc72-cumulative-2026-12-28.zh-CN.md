# RC72 累计兼容性验收 · 2026-12-28

[RC70 首选源](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ebd1117dbcb4150c50a557a4e4d502e2efc693bb) · [RC71 网格内存](rc71-mesh-evaluation-2026-12-28.zh-CN.md) · [RC72 发布前取消](rc72-geometry-cancel-2026-12-28.zh-CN.md) · [逐轮数据和摘要](rc72-cumulative-2026-12-28.json) · [复算对照脚本](rc72-cumulative-2026-12-28.py)

保留 RC70 为第一父提交，第二父为 [RC72 取消修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b6e82b9039ab3bf256288a4dd7cddf630440cf19)，其直接父为 [RC71](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c5b646996dca2cf432433b9c96fb272c569b7dcf)。独立线从共同祖先 `15d491485c01c432e7e5645e94e5e3eaddf7ba3d` 分出。仅三语日志需要合并正文。相对累计 RC70 唯一产品改动是 [geometry_evaluation.py](../../native/backend/geometry_evaluation.py)，训练来源、原生代码与旧报告均保留。

## 双向几何结果与峰值内存

使用 Debian 13 x86-64、Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0、plyfile 1.0.3。在同一合成输入上交替先后顺序，直接运行两版 [worker](../../native/worker/geometry_evaluation.py)。每对均使用新进程。实测 51,200 面小端 PLY，25,921 个双精度顶点，毫米换算到米，BVH，每向 1,024 个样本，种子 71。

| 六对进程中位数 | 累计 RC70 | 合并后 RC72 |
| --- | ---: | ---: |
| 峰值 RSS（KiB） | 51,520 | 42,168 |
| 墙钟（ms） | 693.647 | 652.591 |
| CPU（ms） | 692.564 | 650.335 |

- 6/6 对峰值下降。中位数少 9,352 KiB，约 18.15%。有 1/6 对墙钟更长。仅本次输入和运行条件，不保证稳定提速，未测桌面内存或帧率。
- 六对正常进程及另外两次阶段观察得到 14 份相同的 `report.json` 和 14 份相同的 `distances.npz`，均按字节核对。阶段观察不计入中位数。输入和请求摘要保持不变。距离和采样点均为 float64。双向到平行面的距离与 0.125 m 的绝对差不超过 1e-14 m。阈值 0.1 m，参考覆盖 0/1,024，1,024 个有限超阈值距离全部留在分母。
- 另用 RC72 显式重选网格复算该 RC70 报告。旧请求中候选路径为相对路径、未显式给出摘要。新请求只更新了 `candidate.path` 和 `candidate.sha256`，报告其余字段和距离文件均相同。
- 本次几何评价模块 **39/39**，运行记录与比较器合计 **17/17**，无失败、错误或跳过。未复跑全部历史软件套件。

## 复算与比较

1. 保留上轮 RC70 的两份合成点云报告及对应运行记录。原同版两份可比较，统一改用 RC72 和已核对的原输入另建输出后也可比较，覆盖均为 1/2。两次复算各自与原报告、距离归档逐字节相同。混用两个版本的运行记录返回 4，CSV 仅表头。复核原输入、历史资料和网格对照共 56 个文件未变。
2. 另从头生成 A、B 两份报告。RC70 同版及 RC72 同版两组都返回 0，30 列 CSV 各两行数据，覆盖分别是 3/3、0/3。即使旧新版报告字节相同，提供来源记录时不同评价器源码仍返回 4。不同参考或不同阈值也返回 4。记录缺项返回 3。上述四组均无数值行。不同候选可以在一致条件下比较。
3. 复算时显式选错候选、参考或报告摘要分别退出 2，未创建结果。更正后同目标重试成功，重复写入已发布目标被拒绝。另建样例的 20 个输入与结果文件摘要未变。
4. 请保留旧报告、原始输入和运行记录。需要同源对照时，在同一环境和同一份评价器下将双方分别复算到新目录，使用 `--evaluator-records` 传入对应记录，不要改写旧记录。省略可选记录时比较器无法核实程序版本。声明一致也不能认证实际运行环境、物理精度、参考独立性或逐点配对。

## 发布前取消

用 [原进程脚本](rc72-geometry-cancel-2026-12-28.py) 对照 RC71、累计 RC72。每版各 3 次新评价、3 次按报告复算。2,048 面、720 个宽度项、每向 64 样本。完整报告 634,802 字节。只在观察到暂存报告部分写入后向标准输入发出 `cancel` 行，发送后观察到 8,193–16,386 字节。

- RC71 的 6 次仍退出 0 并发布。RC72 的 6 次均退出 **130**，返回 `geometry_evaluation_cancelled`，输出目录和暂存物均未留下。6 次同目标重试均成功，与正常对照报告和归档逐字节一致。原请求、网格、已发布报告与距离归档摘要均未改变。
- 新版每 4,096 个编码片段及关闭报告后检查取消。最后一次检查与目录重命名之间仍有竞争窗口。已经提交的结果按成功处理。没有固定毫秒级响应保证。

## 旧批次、交付与归档

- 逐项核对合并候选使用的 86 个暂存文件。新建一个 RC70 正常计划，另读已有 RC62–68 共七个正常合成计划。**8/8 原计划及 8/8 整组迁移副本**严格重开。每计划保留 18 个来源指纹和四个待执行任务，尝试次数为零。控制点独立版本来源冲突、异常成对标签、改动照片的合成副本均被拒绝。控制点重准备分支仍独立，旧记录如涉及重名或成对编号歧义，应从保留的原始资料逐对复核后另建新版本与批次。
- 核对 RC70 的 77 个原生相关文件的 Git blob，并验证[无窗口编译证据](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/86b5d18834da3ab9941bad72de68a7ea1d451496/docs/validation/rc70-native-build-2026-12-28.zh-CN.md)中两件二进制的 SHA-256，复用同一选择探针与临时工程驱动。2DGS/3DGS 旧合法交付 6/6 被复用，手动编辑冲突 8/8 拒绝并在整组保留后重试成功。14/14 新米制交付与 14/14 再复用符合预期。2/2 普通定尺度归档搬移后可以从原件重新导出，模型、坐标与相机原件均保留。578 个原样例文件未变。
- Full Mip 完整交付和迁移 7/7 正确选用，错迭代 7/7、缺件或错配 26/26 拒绝。把普通 CSV 工作点云与 Full Mip 一起保存，工程副本重开后验证两个图层与三个附件，取消保存后原包与副本未变。复核 522 个文件未改。仅对模型定尺度仍拒绝重新绑定 Full Mip，返回 `model_scale_unsupported_sidecar`，不可拆掉质量附件继续。
- 本轮未重新编译桌面程序。上轮环境缺少 CMake、CTest、E57Format 及部分 Qt 开发组件，完整构建与 CTest 仍待验收。未测训练锁定的 NumPy 1.24.4 或 1.26.4、真实数据、训练、GUI、GPU、Windows 或安装。未发布。

## 复跑评价部分

在累计 RC72 源码根目录使用已有检查依赖。相邻的 rc70、rc71 分别指向上列固定源码。取消脚本若错过写入窗口，按未能判定处理。

```bash
export OPENBLAS_NUM_THREADS=1 MKL_NUM_THREADS=1 OMP_NUM_THREADS=1
python3 -B -m unittest native.backend.tests.test_geometry_evaluation
python3 -B -m unittest scripts.test_run_geometry_with_record scripts.test_compare_geometry_reports
python3 -B docs/validation/rc72-cumulative-2026-12-28.py --baseline ../rc70 --candidate .
python3 -B docs/validation/rc72-geometry-cancel-2026-12-28.py --baseline ../rc71 --candidate .
python3 -B - <<'PY'
import runpy, tempfile
from pathlib import Path
m = runpy.run_path("docs/validation/rc71-mesh-evaluation-2026-12-28.py")
with tempfile.TemporaryDirectory() as directory:
    result, archive = m["compare"](Path(directory).resolve(),
        {"baseline": Path("../rc70").resolve(), "candidate": Path.cwd()}, 160, 1024, "bvh", 6)
    m["check_samples"](archive, 1024)
    print(result["medians"])
PY
```
