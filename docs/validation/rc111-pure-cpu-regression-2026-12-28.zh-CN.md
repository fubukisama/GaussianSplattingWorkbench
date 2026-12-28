# RC111｜RC109 本地 Python 回归

[冻结清单](rc111-pure-cpu-regression-2026-12-28-selection.json) · [结果、首轮失败原文与依赖摘要](rc111-pure-cpu-regression-2026-12-28.json) · [RC109 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a6a75210f92b138842f68e52e3862947af82ed94) · [RC110 先前证据](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a3901d7079a1a83a1dc58af6814d89575438fbfc)

**首轮共 251 个 Python 用例，245 通过，1 失败，5 跳过。** 失败发生在照片导入子进程。仅用现成虚拟环境直接复测该模块，2/2 通过。保留原 CTest 失败，目前没有证据表明产品发生回归。

| 首轮入口 | 用例总数 | 通过 | 失败 | 跳过 |
|---|---:|---:|---:|---:|
| 照片导入及只读任务观察 | 2 | 1 | 1 | 0 |
| 合成位图文字掩码 | 2 | 2 | 0 | 0 |
| 相机去畸变、取消和重开 | 15 | 15 | 0 | 0 |
| 记录式 PLY 导出、坐标和属性 | 35 | 35 | 0 | 0 |
| 重建诊断及只读复核 | 28 | 28 | 0 | 0 |
| 14 个单独 unittest 目标 | 169 | 164 | 0 | 5 |

前五行由 CTest 串行执行，**4 个命令通过、1 个失败、0 个跳过**，总耗时 22.57 秒，退出码 8。14 个单独目标均以 0 退出。跳过的 4 个 Windows 路径预算用例与 1 个需要真实 PyTorch 异常类型的用例都保留在结果中。用例数按 unittest 的 Ran 统计，不另加子场景、外层命令和复测。

## 导入为什么失败

[导入用例](../../native/worker/test_native_compute_package.py#L106-L116)会清空子进程的 `PYTHONPATH`。已注册的 Python 通过附加路径才能找到 `plyfile`。首轮 worker 退出 1，报告 `No module named 'plyfile'`。清空该变量单独检查模块可见性，原解释器找不到，现成虚拟环境能找到 1.0.3。两者指向同一 Python 二进制。用后者在相同工作目录按原参数复测，成功导入后再次导入按预期拒绝，原照片和已发布数据集摘要均保持。此次复测没有重新配置 CTest，原注册环境仍需可直接导入该依赖。

## 范围与可复跑条件

- 190 个注册项中，沿用 RC110 的 25 项，新增 5 项，本轮未跑 185 项。两轮均未整组选中 160 项。清单按命令和选测边界列出余项，未选不计跳过。只跑部分模块的上级套件不计整组通过。
- 单独目标包括相机路径和版本发布回退、轨迹导入、初始化、尺度约束、批次预览及锁定计划创建、检查点绑定、失败事件、资源策略、质量方案和报告比较。批次检查到 ready 状态为止。资源策略使用合成状态，不衡量显卡表现。
- Linux x86-64，Python 3.12.16，CTest 3.31.6，NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3。结果列出解释器、已装依赖 RECORD 与入口文件 SHA-256。未安装新依赖。未运行训练、外部求解或联网任务。未接触用户资料，未测安装发布、Windows、GPU 及完整界面。位图用例只验证分析函数。
- 源码固定在 `a6a75210f92b138842f68e52e3862947af82ed94`。核对 1,047 个 native 文件和源目录内 24 个辅助文件。隔离源目录缺少的位图分析脚本按该提交的 Git blob 核对后单独放入辅助目录。RC107 与 RC109 的 native 树均为 `a9182867429d0c96402eb1be4a063a16bec19dd2`。仅核对旧 Linux 程序 SHA-256 `ce6cfc56c5837018e53050c4f9841b836c800544c028cc3de9ecd5184a6d45c7`，本次没有编译或启动该程序。

以下命令在固定源码、已配置的同树 CTest 构建和现有 Python 环境下使用。先把 `SRC`、`BUILD`、`PLAN`、`VENV` 分别设为源码根、独立构建目录、冻结清单和含 plyfile 的现有虚拟环境的绝对路径。完整源码已包含位图脚本。使用与注册命令一致的 Python 3.12，首轮保留注册环境，复测单列。

```bash
set -eu
: "${SRC:?}" "${BUILD:?}" "${PLAN:?}" "${VENV:?}"
q=$(mktemp -d)
mkdir "$q/home" "$q/tmp"
export HOME="$q/home" TMPDIR="$q/tmp" TMP="$q/tmp" TEMP="$q/tmp"
export XDG_CONFIG_HOME="$HOME/config" XDG_CACHE_HOME="$HOME/cache"
export XDG_DATA_HOME="$HOME/data" XDG_STATE_HOME="$HOME/state"
export PYTHONPATH="$SRC:$VENV/lib/python3.12/site-packages"
export PYTHONNOUSERSITE=1 PYTHONDONTWRITEBYTECODE=1 PYTHONUTF8=1 PYTHONIOENCODING=utf-8
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 MKL_NUM_THREADS=1 RAYON_NUM_THREADS=1
export GS_EDITOR_WORKSPACE_ROOT="$q/tmp/workspace" GSW_PATH_TEST_ROOT="$q/tmp/paths"
export GSW_TEST_TEMP="$q/tmp" GSW_PACKAGE_TEST_ROOT="$SRC" GSW_CAMERA_P1_TEST_ROOT="$q/tmp"
export GSW_INITIALIZATION_TEST_ROOT="$q/tmp" GSW_RECORDED_PLY_TEST_ROOT="$q/tmp"
unset GSW_QUALITY_MIP_REAL_FUSED_PLY GSW_CAMERA_SCALE_GPU_PLY GSW_GAUSSIAN_BAKE_SOURCE GSW_SPZ_SOURCE
unset GSW_MODEL_EXPORT_FIXTURE_DIR GSW_REAL_COORDINATE_PLY GSW_REAL_MESH_FIXTURE GSW_CAMERA_BUNDLE_SAMPLE GSW_LAS_EVIDENCE
unset GSW_DIAGNOSTICS_EVIDENCE GSW_REVIEW_JOB GS_EDITOR_RUNTIME_CONFIG GS_EDITOR_RUNTIME_ROOT COLMAP_EXE
python3 -B - "$PLAN" "$q" <<'PY'
import hashlib,json,pathlib,sys
p,q=map(pathlib.Path,sys.argv[1:])
assert hashlib.sha256(p.read_bytes()).hexdigest()=="a7cb5a48610d0d1b8cc0881cf8c633c6ec76140c258d050eae3e7c94c4d7c383"
d=json.loads(p.read_bytes())
for key in ("ctest","direct_unittest"):
    (q/key).write_text("".join(x+"\n" for x in d[key]))
PY
cd "$q/tmp"
ctest --test-dir "$BUILD" --tests-from-file "$q/ctest" --show-only=json-v1 >"$q/observed.json"
python3 -B - "$q/observed.json" "$PLAN" "$SRC" <<'PY'
import json,pathlib,sys
obs,plan,src=map(pathlib.Path,sys.argv[1:])
tests=json.loads(obs.read_bytes())["tests"]
wanted=json.loads(plan.read_bytes())["ctest"]
assert len(tests)==len(wanted) and {t["name"] for t in tests}==set(wanted)
for test in tests:
    exe,*args=test["command"]
    assert pathlib.Path(exe).resolve()==pathlib.Path(sys.executable).resolve()
    expected=[a.replace("source/",str(src)+"/") for a in wanted[test["name"]][1:]]
    assert args==expected
PY
rc=0
ctest --test-dir "$BUILD" --tests-from-file "$q/ctest" -j 1 --no-tests=error -V \
  --output-on-failure --output-junit "$q/first.xml" >"$q/first.log" 2>&1 || rc=$?
echo "$rc" >"$q/first.exit"
while read -r t; do
  rc=0
  timeout 120s python3 -B -m unittest -v "$t" >"$q/$t.log" 2>&1 || rc=$?
  echo "$rc" >"$q/$t.exit"
done <"$q/direct_unittest"
echo "$q"
```

仅在复现相同依赖缺失并核对虚拟环境后，单列复测命令如下。

```bash
(cd "$SRC" && timeout 120s "$VENV/bin/python" -B -m unittest native.worker.test_native_compute_package)
```
