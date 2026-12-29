# RC139　多视图初始化的可选只读快速检查

适合点数较多、预计多数训练视图能看到初始点中心的 **3DGS 和 2DGS** 项目。保留 [RC135](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/77aae604ef0775f693f412e0b8f481edef70dbf5) 的默认命令、桌面检查、训练准备、旧批次与检查点。独立源码候选，仅在 Linux CPU 上使用合成资料验证，未发布或安装。

## 怎么使用

在本分支源码根目录用已有的可信解释器运行[只读命令](../../scripts/check_training_initialization.py)。`DATASET` 设为要检查的已导入固定相机目录或清单的绝对路径，`IDENTITY` 设为相应导入回执中的 `dataIdentity`。沿用实际任务的后端和分辨率，示例使用 3DGS 和原分辨率。标准输出含相对图像名与数据身份，分享前应核对隐私。

```sh
python3 -I -B scripts/check_training_initialization.py \
  --dataset "$DATASET" --expected-identity "$IDENTITY" \
  --backend 3dgs --resolution 1 --language zh_CN --fast-diagnostic
```

- 支持 `2dgs`、`en_US`、`ja_JP`。移除 `--fast-diagnostic` 即走原有完整检查。小样本或大量相机失败时建议直接用原命令。
- 退出 0 且状态为 `geometry_pass_only` 表明每台训练相机均有点中心通过几何检查。仍是 `training_verified=false`。不推断表面、遮挡、掩码、颜色实测来源、校准质量或训练可用性。
- 退出 2 时按 [RC132 说明](rc132-init-diagnostics-2026-12-29.zh-CN.md) 查看 `rejected_views`。若为 `needs_input`，先复核缺失的初始化范围。退出 3 表示 `not_checked`，请检查输入身份和依赖。若为 `initialization_reference_mismatch`，请移除快速选项并核对原版结果。
- 快速模式支持 Ctrl+C，或在非交互标准输入管道中发送单独一行 `cancel`。处理到取消后退出 130，不输出部分几何计数。仅实测了管道取消。数据接纳沿用原有同步校验，期间的管道请求可能要等该步骤结束才被读取。

## 复核范围

[辅助代码](../../scripts/initialization_projection.py)只由显式选项调用。原生训练文件没有改动。[RC137](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/45ca5d486720146f3fb95e140a9ee7fb1d19616f) 的补丁仅作算术参考，未应用。沿用实际固定相机接纳、请求校验、初始化点与颜色摘要、坐标变换、训练归一化、内参缩放与 0.2 训练单位近裁剪设置。相机和点均来自原数据版本。

1. 对所有训练视图与全部原始点计算中心投影。局部坐标只转一次 float32，按轴逐项乘加，用深度的三项乘积计算原有舍入余量。先执行 float32 除法，再用双精度内参投影。按原始点索引取并集，重复坐标仍对应各自的记录。验证组和测试组不参与计算。
2. 使用[原始覆盖检查器](../../native/backend/initialization.py)对第一台训练相机和所有判为失败的相机复算全部点，逐行核对结果。其余视图逐一取一个实际进入图像的原始点，由原始检查器在相同归一化下复核。任何一个视图都不能只凭快速计算判定通过。
3. 快速报告额外包含 `fast_diagnostic`，其中 `full_reference_views` 和 `witness_reference_views` 给出上述两类复核数量。**其余通过视图的全量计数和总并集来自快速计算**，日常运行不会将全部工作重复两次。发现参考实现版本不匹配、复核不一致、计数矛盾或数值异常时，不给出通过结论。
4. 参考投影与相机变换模块按已复核的 LF 源码摘要匹配。这个附加条件只控制快速命令，未替换或改写任何训练检查。正式批次、版本及恢复决策仍由各自原有入口完成。没有修改全局模块、注入训练过程或持久化投影缓存。

## 实测

[完整记录与全部轮次](rc139-inspection-only-optimization-2026-12-29.json) · [预先固定判据](rc139-inspection-only-optimization-2026-12-29/criteria.txt) · [配对程序](rc139-inspection-only-optimization-2026-12-29/bench.py) · [身份与投影复核](rc139-inspection-only-optimization-2026-12-29/verify.py) · [旧版交叉对照](rc139-inspection-only-optimization-2026-12-29/cross.py)

Linux x86-64，Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0。BLAS、OpenMP、MKL 各设单线程。全新合成资料，固定种子 1977，每组另有一台保留测试相机。每组每模式预热一次，按场景与轮次交替先后，每对两个独立 CLI 进程。时间包括启动、读取、身份校验、计算、复核、JSON 输出和退出。表中为最终脚本六轮中位数，左为原版，右为显式快速模式。负值表示用时降低。

| 点数 × 训练视图 | 经过时间 ms | 变化 | CPU ms | 峰值 RSS KiB | 快于原版 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 4,096 × 5 | 168.38 → 151.52 | −10.0% | 168.10 → 151.30 | 31,788 → 31,872 | 6/6 |
| 65,537 × 17 | 388.37 → 259.79 | −33.1% | 388.12 → 259.26 | 48,544 → 41,856 | 6/6 |
| 262,147 × 32 | 1,672.60 → 608.74 | −63.6% | 1,669.18 → 604.33 | 98,942 → 72,742 | 6/6 |
| 131,071 × 13，2 台失败 | 458.91 → 305.15 | −33.5% | 458.64 → 304.71 | 63,374 → 58,204 | 6/6 |
| 65,537 × 9，全部在后方 | 247.70 → 246.54 | −0.5% | 246.60 → 245.88 | 48,476 → 47,034 | 3/6 |

大样本原版 1,594–1,830 ms，快速模式 596–648 ms，峰值 RSS 中位数降 26.5%。首次试验后另查出以 CP932 重定向新增三语帮助会出现编码异常并退出 1。将已有的 UTF-8 输出设置提前到参数解析前，复测帮助退出 0，并用相同材料重跑全部配对。首次小样本慢 6.5%，全后方慢 8.1%，大样本快 61.5%。两套结果独立保留。小样本与全失败场景未见稳定收益，尤其全失败需要逐台完整复核。不能外推到整套软件、真实稀疏文件读取或训练。

### 正确性与兼容性

- 每套 30/30 对结果的原有 JSON 字段与退出码一致，5/5 组无开关标准输出与 RC135 逐字节相同。另行对照完整的权威检查报告，76/76 行、5/5 个并集及点集摘要相同。大样本并集 181,309；两台失败的组仍分别报告画外、相机后方。95 个输入文件的 SHA-256 均未变。
- 另测 78/78 组旋转、非中心主点、尺寸和分辨率组合。显式 COLMAP 文本包含 25 个点、重复坐标、零与负深度、四条图像边缘及 0.2 上下相邻浮点值。两种后端各自的图内数为 10、10、3、0、0、0，去重并集均为 12。缺范围、损坏的图像身份、非有限数、超出 float32 范围均不误判通过。
- [新增定向测试](../../scripts/test_initialization_projection.py)与既有 RC132/133 测试共 15/15。交叉执行 8/8，含复用的用例，不与前者相加。错误的点索引、完整行不一致均触发拒绝。独立副本中的错误参考版本预期在三种语言下均退出 3。真实大样本进程约 350 ms 后收到管道取消，退出 130，同参数重试退出 0 且与原结果字节相同。
- 实际 `create_training_batch_plan` 与 `load_training_batch_plan` 在两份源码上互相重开同一批合成计划，18/18 个锁定来源逐项一致。固定相机准备合同、批次摘要、3DGS 和 2DGS 的 `training_identity` 均相同。每组 7 个准备及计划文件未改写。只调用真实检查点身份函数，未加载训练状态或启动训练。未验证 Windows、硬件 GPU、完整界面、其他依赖版本及真实场景。

### 离线复验

在含本页及 RC135 历史的源码根目录执行。使用已有可信环境，`WORK` 指向新建空目录。下列命令只导出所需的测试源码副本。测试材料和回执均放入该临时目录。

```sh
set -eu
: "${WORK:?select a new empty absolute directory}"
case "$WORK" in /*) ;; *) exit 1 ;; esac
test -d "$WORK" && test -z "$(ls -A "$WORK")" || exit 1
PROBE="$PWD/docs/validation/rc139-inspection-only-optimization-2026-12-29"
BASE=77aae604ef0775f693f412e0b8f481edef70dbf5
mkdir "$WORK"/baseline "$WORK"/candidate "$WORK"/logs "$WORK"/fixtures "$WORK"/home "$WORK"/tmp
for folder in baseline candidate; do
  ref="$BASE"
  if test "$folder" = candidate; then ref=HEAD; fi
  git archive "$ref" native/backend native/worker gaussian-splatting/train.py scripts | tar -x -C "$WORK/$folder"
done
cd "$WORK"
export HOME="$PWD/home" TMPDIR="$PWD/tmp" PYTHONNOUSERSITE=1 PYTHONDONTWRITEBYTECODE=1
unset PYTHONPATH PYTHONHOME
python3 -B "$PROBE/bench.py" setup
python3 -B "$PROBE/bench.py" compare
python3 -B "$PROBE/verify.py"
python3 -B "$PROBE/cross.py"
(cd candidate && python3 -B -m unittest -v scripts.test_initialization_projection \
  scripts.test_check_training_initialization scripts.test_initialization_view_report)
```
