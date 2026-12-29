# RC137　多视图初始化检查的 CPU 实测

**现有工程继续使用 [RC135](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/77aae604ef0775f693f412e0b8f481edef70dbf5)。** 大样本的完整检查中位用时从 2.00 秒降到 0.71 秒，但直接替换共享投影函数会改变锁定任务的源码身份。这个分支只交付[可逆实验补丁](rc137-init-cpu-performance-2026-12-29/coverage.patch)、复验代码和[完整实测数据](rc137-init-cpu-performance-2026-12-29.json)。产品运行源码、18 个锁定文件和旧任务均保持原样。没有发版或安装。

## 为什么保持独立

[批次计划](../../native/backend/training_batch_plan.py)和[完整恢复身份](../../native/worker/training_checkpoint.py)都包含 [initialization.py](../../native/backend/initialization.py) 的内容。实测实验副本的 18 个来源中有 1 个变化。原版和实验版各创建了一份合成计划，两次同源加载通过，跨版本双向加载均按原规则拒绝并返回 `batch_source_fingerprint_changed`，计划文件未变。固定相机完整恢复身份也改变了。未启动训练或尝试真实检查点恢复。

所以只在隔离副本验证检查性能。旧任务应保留对应版本的程序与原始材料，不能改写旧指纹、解除锁定或用本补丁覆盖在用环境。若将来采用该实现，需先明确新版本的任务边界并另行验收。

## 完整 CLI 结果

每个测量进程都实际运行 [初始化 worker](../../native/worker/initialization.py) 的 `--operation inspect`。耗时含解释器启动、资料身份核验、点集生成与变换、全部训练视图投影、报告编码、落盘和退出。时间和进程峰值 RSS 都取六轮中位数，箭头左为 RC135，右为实验副本。降幅按两边中位数计算。

| 合成输入，点数 × 训练视图 | 经过时间 ms | 降幅 | CPU ms | 峰值 RSS KiB | 耗时改善轮数 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 4,096 × 5，混合 | 211.74 → 193.54 | 8.6% | 205.55 → 192.00 | 33,312 → 33,374 | 5/6 |
| 65,537 × 17，混合 | 443.53 → 308.47 | 30.5% | 442.30 → 299.23 | 49,500 → 42,568 | 6/6 |
| 262,147 × 32，混合 | 1,998.30 → 707.78 | 64.6% | 1,977.75 → 696.70 | 100,248 → 73,354 | 6/6 |
| 131,071 × 13，全在前方 | 608.16 → 390.79 | 35.7% | 606.76 → 387.41 | 63,342 → 52,776 | 6/6 |
| 131,071 × 13，全在后方 | 443.14 → 286.42 | 35.4% | 438.64 → 281.74 | 63,340 → 52,774 | 6/6 |

- Linux x86-64，Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0。三个常用线程数变量均为 1。每组另有一台保留测试相机。采用固定相机位姿、偏心主点和种子 1977 的新合成数据，包含 3DGS 和 2DGS。每个场景每版预热一次，再轮换先后次序，每次使用新进程，保留所有观测。[预先设定的判据](rc137-init-cpu-performance-2026-12-29/criteria.txt)全部满足。
- 共享 CPU 有波动。大样本原版范围 1,656–2,384 ms，实验版 579–833 ms。小样本有一轮更慢，峰值 RSS 中位数增加 62 KiB。全后方组仍为 `invalid`，并集为零。不能将合成检查提速外推到整套应用、真实照片、稀疏点文件解析或训练。
- 单独对同一 CLI 做 cProfile，不纳入配对。大样本原版 `_coverage` 累计 1,568 / 1,941 ms，实验版 320 / 748 ms。每个版本均只计算一次覆盖。原版每个训练视图都把全部局部坐标转成 float32，构造 N × 3 × 3 乘积，再多次对整列图像坐标做布尔索引赋值。补丁把转换放到首个训练视图，复用局部坐标缓冲，按轴保留 3 × N 的乘积，将已过近裁剪的行集中投影后按原点索引写回。所有点、相机及原有取消轮询均保留。没有跨任务缓存。

## 正确性与失败记录

- 30/30 对报告与各自原版参考逐字节相同，包含请求、点集摘要、变换、逐视图计数、比例、极值、原因、预览及可见并集。大样本并集 181,309 / 262,147。两版 float32 乘加顺序和除法保持一致，内参与深度误差余量继续使用原有双精度运算，门槛仍为训练坐标系中严格大于 0.2 且排除舍入不确定带。只判断点中心，不推断表面、真实渲染、掩码或训练就绪。
- [边界验证](rc137-init-cpu-performance-2026-12-29/controls.py)使用 25 个显式 COLMAP 文本点，含重复坐标、零与负深度、近裁剪面上下 1、12、13 个 float32 间距以及四条图像边界内外相邻值。基准视图的正深度、可靠越过近面、不确定、图内分别为 23、16、5、10。重复视图仍为 10，平移视图 3，六个训练视图的去重并集为 12，测试视图不计入。两个后端完整报告均与原版一致。另有 78/78 组含旋转、验证组及不同分辨率的投影结果逐字节相同。
- 首次手算把平移视图预测为 2，原版实测 3，测试先退出 1。原因是 `(1 − 2⁻²⁴) − 2` 在 float32 中按中点舍入到 −1，正好落入左边界。补上独立舍入断言并严格检查其余视图，没有改产品代码或 12 点并集预期。
- 两版分别在大样本进程启动约 350 ms 后通过标准输入取消，均退出 130，无报告或残留。同名重试退出 0，内容与基线相同，已占用目标均拒绝并退出 2。未假设发送时一定处于投影阶段，另测第七次投影轮询能取消。两种后端各一次正常创建的报告逐字节相同，每个版本目录各 11 个文件的相对名及 SHA-256 相同。95 个基准材料和 9 个边界材料摘要均未变。
- [原测试选测](rc137-init-cpu-performance-2026-12-29/suites.py)首轮退出 1，62 项中 59 通过、2 个 Windows 专项跳过、1 个 PLY 用例因缺少 plyfile 报错，另有 2 个 PLY 用例当时未选。复用已核验的 [RC132 官方 wheel 记录](rc132-init-diagnostics-2026-12-29.json)中的 plyfile 1.0.3，仅复核这三项，3/3 通过。合计 62 个不同用例通过，2 个平台跳过。包括缺失范围与未知原因、错误身份、准备拒绝、创建回滚及跨版本归档回放。没有将复测并作首轮全过。
- 未测试 Windows、完整界面、GPU、真实训练或扫描数据，未复用任何外部项目。其他 NumPy 版本和最大允许点数的表现仍待核验。

## 在新的隔离目录复跑

需要 Linux、Git、同一可信 Python 及上述依赖。下例从含本页和 RC135 历史的源码根目录开始，要求 `WORK` 指向新建的空工作目录。只将合成验收所需文件导出到副本。不得把实验补丁应用于已有工作目录或任务。

```sh
set -eu
: "${WORK:?select a new empty absolute directory}"
case "$WORK" in /*) ;; *) exit 1 ;; esac
test -d "$WORK" && test -z "$(ls -A "$WORK")" || exit 1
PROBE="$PWD/docs/validation/rc137-init-cpu-performance-2026-12-29"
BASE=77aae604ef0775f693f412e0b8f481edef70dbf5
mkdir "$WORK"/source "$WORK"/logs "$WORK"/fixtures "$WORK"/tmp "$WORK"/home
git archive "$BASE" native/backend native/worker gaussian-splatting/train.py \
  scripts/test_check_training_initialization.py scripts/test_initialization_view_report.py \
  scripts/check_training_initialization.py | tar -x -C "$WORK/source"
cd "$WORK"
export HOME="$PWD/home" TMPDIR="$PWD/tmp" PYTHONNOUSERSITE=1 PYTHONDONTWRITEBYTECODE=1
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1
unset PYTHONPATH PYTHONHOME
python3 -B "$PROBE/bench.py" baseline
cp -R source candidate
(cd candidate && git apply --no-index --check "$PROBE/coverage.patch" && git apply --no-index "$PROBE/coverage.patch")
sha256sum source/native/backend/initialization.py candidate/native/backend/initialization.py
python3 -B "$PROBE/bench.py" compare
python3 -B "$PROBE/controls.py"
(cd candidate && git apply --no-index -R --check "$PROBE/coverage.patch")
```

如需复核既有定向用例，请使用本身已含可信 plyfile 1.0.3 的测试解释器，在上面生成的 `candidate` 目录运行下列命令。这里列出包含三项 PLY 测试的整组选测方式。本次首轮与单独复测的实际分组见原始记录。

```sh
python3 -B -m unittest -v scripts.test_check_training_initialization scripts.test_initialization_view_report \
  native.backend.tests.test_initialization native.worker.test_initialization native.worker.test_canonical_training
```

实验副本中的 `native/backend/initialization.py` 应为 SHA-256 `bb6a450bbd7e74b370fc23be37dc268c242dda175d1b429a30fb65563fce4506`。补丁已在另一个临时副本验证正向应用及反向还原，结果都与对应输入逐字节相同。完整轮次与首次失败说明见[原始记录](rc137-init-cpu-performance-2026-12-29.json)。
