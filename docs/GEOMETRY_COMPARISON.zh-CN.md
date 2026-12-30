# 对照同一参考下的几何评价报告

已保存两份带运行声明的 PLY 报告且评价器版本不同，可按[成对复算说明](validation/rc155-geometry-pair-2026-12-29.md)选择原始文件，在新目录按同一版本重新计算。测量条件或分母不同会停止。

## 先用三个虚构表面试跑

在带有 NumPy 的 Python 3 环境中，从仓库根目录运行[固定示例](examples/geometry_comparison.py)。无需模型、训练、GPU 或其他命令行参数。

```sh
python3 -B docs/examples/geometry_comparison.py
```

示例在自己的临时目录里构造三份新请求，均以同一个单位方形为参考。它逐一调用 `run_geometry_with_record.py`，核对每份报告和评价器源码的 SHA-256，将本轮真实返回的声明按标签合成清单，再调用 `compare_geometry_reports.py --evaluator-records … --json`。下文的 `comparison_rows` 将结果整理成 3 行 × 30 列。终端只显示双向 RMSE（米）、覆盖分子和分母、摘要及版本信息。示例退出时清除自己的临时文件。

- A 和 B 分别平移 0.125 m 和 0.25 m，覆盖阈值为 ≤ 0.125 m。C 只保留左半面，因此候选到参考的距离为零，反向仍有两个网格中心相距 0.25 m，反向 RMSE 为 √((2 × 0.25²) / 4) m。
- `different_threshold` 用 0.25 m 阈值重新评价 B，仅回用 A 和 C 的原结果。`missing_C_record` 保留全部三份原报告，只在另一个清单中省去 C 的声明。退出码 4 和 3 分别来自两次条件检查，两个表格均应为空。示例本身正常完成返回 0。
- 这里检查的是合成几何与声明的对应关系，不能据此评价真实 3DGS、2DGS 或 SfM 的精度。四个参考查询点的覆盖不代表物理面积。

以下是 [RC52](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c90719e98f5ff0736ee1062a830d3e18566e2c76) 在 Linux CPU 上的一次实际输出。摘要和依赖版本随运行环境或源码变化，勿复制成其他实验的记录。

```text
fixed comparable exit 0 rows 3
synthetic | m | threshold 0.125 | verified=false
source_sha256 560705aeec017122a965005a0df363d54d028439b493883ed43b4fa463e7eed8 Python=3.12.16 numpy=2.3.5 scipy=not-loaded plyfile=not-loaded
label | RMSE candidate->reference | RMSE reference->candidate | covered/total | report_sha256
A | 0.125 | 0.125 | 4/4 | 1d50b50b8fad3b61656503084f66a267735ad9585ae57cb49aace5e83e3beba1
B | 0.25 | 0.25 | 0/4 | ddde6c5967acb5f33266047d907aab700c5109bce8e92a2ae6284e8309219874
C | 0.0 | 0.1767766952966369 | 2/4 | 748ad0e932d0762cf66c525b590c5af0a446a59b49ca2b7dabc1dc88922bffca
different_threshold not_comparable exit 4 rows 0
missing_C_record unknown exit 3 rows 0
```

## 对照自己的已有报告

在工作台中用同一份独立参考分别评价各方法。拿到每份结果目录中的 `report.json` 后，在仓库根目录运行下面的[只读命令](../scripts/compare_geometry_reports.py)。只需 Python 标准库。标签由用户指定，输出按输入顺序排列，不做排名。

```sh
python3 -B scripts/compare_geometry_reports.py --report A A/report.json --report B B/report.json --report C C/report.json
```

每个 `--report` 后写一个不重复的标签和一个文件路径。带空格的路径请加引号。可选 2 至 64 份，每份上限 16 MiB。默认显示中文表格，可加 `--language en_US` 或 `--language ja_JP`。加 `--json` 可在标准输出查看详细条件、摘要和分母。工具不创建文件，不扫描目录，不读取报告指向的原件或距离归档。

捕获 `compare_geometry_reports.py` 的输出时，请分别按 UTF-8 解码标准输出和标准错误，例如使用 `subprocess.run(..., capture_output=True, encoding="utf-8")`。本命令只对重定向的流指定 UTF-8，保留交互终端和导入调用方的编码设置。

在 [RC53](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2531c9bc3365110a8b5701a634a1fe36fa1ddbd5) 上，Linux 子进程继承 CP932 时，三语表格会因中文或 `≤` 无法编码而误报退出码 2。JSON 与运行记录原本正常。用 `建筑 甲`、`測量 乙` 两个合成样本[复验](../scripts/test_run_geometry_with_record.py)后，两种编码下捕获的三语表格、JSON 和输入错误提示分别一致。未验证 Windows 控制台和第三方本地化读取器。

| 退出码 | 结果 | 处理 |
|---|---|---|
| 0 | `comparable` | 记录条件一致。按下表读双向结果。 |
| 2 | 参数、文件或 JSON 输入有误 | 检查路径、编码、重复键、标签和文件大小。 |
| 3 | `unknown` | 条件缺失、声明矛盾、尚未测量或无有效距离。查看各行 `reported_status` 和 `unknown`。 |
| 4 | `not_comparable` | 查看 `mismatches` 和各行相对第一份报告的 `differs_from_first`。 |

任一报告无法确认或条件有差异，整组均不显示测量值。保留旧文件，需要时另选同条件的报告，记录排除原因。旧 v1 报告缺少 `sampling.by_role` 时会显示 `missing_by_role`，即使整个组都缺失也不会代填。可从保留的输入另行[核对与复算](GEOMETRY_REPLAY_QA.zh-CN.md)，勿手改摘要。

## 读懂表格

| 列 | 含义 |
|---|---|
| 候选框架/单位 × s | 该候选声明的原坐标框架、单位及到共同评价框架的显式变换尺度。工具不会再次应用变换。 |
| 候选→参考 | 候选查询样本到参考目标的 RMSE、有限数/查询总数和缺测数。 |
| 参考→候选 | 参考查询样本到候选目标的同组统计。双向 RMSE 使用表头的评价单位，仅计有限距离。 |
| 覆盖/参考总数、有限超阈 | 覆盖数是反向有限距离 ≤ 阈值的数量。固定分母含 ROI 内的全部参考查询点。原报告 `missing_count` 包含有限超阈和缺测，两项在表中分开显示。 |

核对报告和内嵌请求的 v1 版本、参考身份与来源声明、参考变换、评价单位与框架、闭合 ROI、阈值、方向距离算法、采样计划、生成器和 NumPy 版本。参考 PLY 依据记录的文件 SHA-256，深度产品另核对清单摘要，解析平面依据完整定义的规范 JSON 摘要。各候选允许不同身份和显式变换，须能映射到同一评价框架。候选侧样本数按各自点数上限和 ROI 核对，逐行列示，不合并分母。

分侧记录还要与[实际采样规则](../native/backend/geometry_evaluation.py)相符。点云的重复坐标仍按行计权，网格依三角形面积抽样。全取点行和解析平面网格中心不用随机种子。随机采样时，候选使用请求种子，参考使用请求种子与 `0x6A09E667` 的按位异或值。相同条件不保证逐点配对。点云覆盖受密度影响，不能推断物理面积。

仅核对主结果的记录。无法仅凭摘要验证外部参考独立性、实际标定、原件、距离归档、训练方法或物理精度。报告未提供的软件构建版本也无法从 v1 模式号推断。详细 JSON 可能含框架名称、ROI 和摘要，分享前请复核。

## 导入 Excel 或研究表格

加 `--csv` 可将同一次对照的结果按输入顺序输出为 UTF-8 CSV。与 `--json` 二选一。可照常添加 `--evaluator-records`。下面的 Python 3 示例从仓库根目录运行，捕获原始字节，避免终端重编码。仅当退出码为 0 才新建文件，若目标已存在则停止。

```python
from pathlib import Path
import subprocess
import sys

result = subprocess.run([
    sys.executable, "-B", "scripts/compare_geometry_reports.py", "--csv",
    "--report", "方法 甲, 北", "A/report.json",
    "--report", "手法 乙", "B/report.json",
    "--report", "Study C", "C/report.json",
], stdout=subprocess.PIPE)
if result.returncode:
    raise SystemExit(result.returncode)
with Path("comparison.csv").open("xb") as output:
    output.write(result.stdout)
```

在 Excel 中选择 **数据 → 从文本/CSV**，指定 UTF-8 和逗号分隔。将 `label_text` 和摘要列设为文本，确认小数点为 `.`。显式标签统一加上固定的 `Label ` 前缀，使单元格以文字开头。逗号和双引号由标准库处理。请用可公开的短标签，勿将路径或个人信息写入标签。原始标签仍用于声明匹配。

- 成功时每份报告一行，固定 30 列。双向 RMSE 和阈值使用 `unit`，每个方向单列样本数、有限数、缺测数及 ROI 外数量。`coverage_denominator` 包含参考侧缺测，`coverage_fraction` 为 0 到 1 的比值，不能当作面积。
- 未用的种子、不适用的摘要和未提供的评价器声明留空。种子 0 保持为 0。`evaluator_declaration_status` 的 `same` 仅表示所给声明相同。CSV 不复制报告路径、框架名称或环境说明。另存 `--json` 结果以核对完整条件，勿跨次拼接后排名。
- 退出码 3 或 4 时，标准输出只有列名，标准错误分别给出 `unknown` 或 `not_comparable`。退出码 2 表示输入错误。查看诊断时去掉 `--csv` 或换用 `--json`，不要把空行当作零误差。

[RC55](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/f2bda1d66a29f0eddc2a57b50bdceaa9e4c98c09) 上的独立 CSV 候选在 Linux CPU 上使用 Python 3.12 与[合成报告](../scripts/test_compare_geometry_reports.py)验证。原测试 12/12，加入 CSV 后 14/14。成功、阈值不同、缺分侧记录和只传一份报告四种输入下，默认表格、英文表格、日文表格及 JSON 共 16/16 组标准输出、错误流和退出码与原版一致。CSV 在继承 CP932 与 UTF-8 的子进程中分别回读，成功组有 3 行数据，退出码 4、3 仅有列名，退出码 2 无标准输出。5 份输入字节不变。未实测 Windows、Excel 或其他表格软件。

## 将 JSON 读成研究表格

RC49 的 `--json` 在标准输出中给出一个完整的多行 JSON 对象。选用 Python 3 的 UTF-8 模式，并将标准错误与标准输出分开。下例只读取列出的文件，标签可以包含空格。

```sh
python3 -ISB -X utf8 scripts/compare_geometry_reports.py --report "方法 甲" A/report.json --report "Method B" B/report.json --report "手法 C" C/report.json --json
```

在分析脚本中，把命令的退出码与捕获的标准输出字节传给下列函数。用 `doc, rows = comparison_rows(returncode, stdout)` 取回原始结果和表格行。每份可比较的报告占一行。退出码 3 或 4 仍有诊断对象，但整组没有 `measurements`，因此返回空行列表。退出码 2 时请查看标准错误。示例只在内存中整理数据，不创建表格文件。

```python
import json

def comparison_rows(returncode, stdout):
    expected = {0: "comparable", 3: "unknown", 4: "not_comparable"}
    if returncode not in expected:
        raise ValueError("Check command arguments and stderr")
    doc = json.loads(stdout.decode("utf-8"))
    if doc["schema"] != "gsw.geometry_comparison/1" or doc["status"] != expected[returncode]:
        raise ValueError("Unexpected comparison schema or status")
    if returncode != 0:
        return doc, []
    c = doc["conditions"]
    rows = []
    for report in doc["reports"]:
        m = report["measurements"]
        row = {k: report[k] for k in ("label", "report_sha256", "distances_sha256")}
        row.update(unit=c["evaluation_frame"]["unit"], frame=c["evaluation_frame"]["id"],
                   threshold=c["threshold"], seed=c["sampling"]["seed"])
        for k in ("kind", "sha256", "definition_sha256", "manifest_sha256"):
            row[f"reference_{k}"] = c["reference"].get(k)
        for role in ("candidate", "reference"):
            detail = c["sampling"]["by_role"][role]
            row[f"{role}_method"] = detail["method"]
            row[f"{role}_seed_used"] = detail["seed_used"]
        for direction in ("candidate_to_reference", "reference_to_candidate"):
            for k in ("rmse", "samples", "finite", "missing", "outside_roi"):
                row[f"{direction}_{k}"] = m[direction][k]
        for k in ("covered", "denominator", "fraction", "finite_above_threshold", "missing"):
            row[f"coverage_{k}"] = m["completeness"][k]
        rows.append(row)
    return doc, rows
```

- 导入表格时，将标签和 SHA-256 列设为文本。按字段名读取，保留原始 JSON 中的 `conditions`（包括 ROI、参考来源、变换摘要和采样版本）。不同运行的行即使标签相同，也不能据此合并比较。
- `report_sha256` 来自所选报告的原始字节。`distances_sha256` 和参考资产摘要来自报告声明，工具未读取对应资产。解析平面用 `reference_definition_sha256`，没有 PLY 文件摘要。示例将不适用的摘要列留空。
- `coverage_fraction` 是 0 到 1 的比值，`coverage_denominator` 是参考侧查询数。各方向的 `_samples` 分别保留。不要把有效数、超阈数和缺测数互换。保留 JSON 的 `null`，例如固定网格的 `reference_seed_used`，不要补成有效种子 0。

Linux CPU 上用下方三份合成报告实跑示例，得到 3 行 × 30 列。相同输入、顺序和标签下，默认语言连续运行两次及切换英文、日文共 4 次，JSON 字节一致。更换参考或阈值、旧报告缺少分侧记录时均得到 0 行。仅传一份报告返回 2，标准输出为空。未验证具体表格软件或跨平台字节一致性。

## 可选核对评价器声明

v1 标识报告结构。即使 NumPy 版本与距离算法名称相同，[RC36 的阈值舍入修复](validation/rc36-2026-12-27.zh-CN.md)也可能改变边界覆盖计数，[RC41 的分类修复](validation/rc41-2026-12-27.zh-CN.md)会拒绝曾被当作普通点的高斯中心。要复算，请保留运行时的评价器版本、实际使用的源码、环境记录和原始报告。不要拿当前工作目录的版本补填历史报告。

有运行记录时，可另备 UTF-8 JSON 清单，执行下面的命令。清单最多 64 KiB。省略 `--evaluator-records` 时沿用原检查，不会查找清单。

```sh
python3 -B scripts/compare_geometry_reports.py --report A A/report.json --report B B/report.json --evaluator-records records.json --json
```

下例中的 `fiction-1` 和 `lab-demo` 均为虚构值。将占位符换成各报告原始字节的 SHA-256，可先从未带清单的 `--json` 输出中核对 `reports[].report_sha256`。只有当运行记录确实对应这些字节时才填写声明。缺少依据的条目留作 `null`。

```json
{
  "A": {"report_sha256": "<A 的 64 位小写十六进制摘要>", "version": "fiction-1", "environment": "lab-demo"},
  "B": {"report_sha256": "<B 的 64 位小写十六进制摘要>", "version": "fiction-1", "environment": "lab-demo"}
}
```

- 标签须与本次输入逐字一致。每项至少提供 `version` 或 `source_sha256`，后者约定为运行时归档的 `native/backend/geometry_evaluation.py` 文件原始字节的 64 位小写十六进制摘要。单个文件无法代表整个程序及依赖。
- 可附 `environment` 作为另行保存的环境记录编号。版本和环境编号均为最多 256 字符的可打印文本，逐字比较。不要填入私密资料。任一项声明的字段，其余项也须具备。多余标签、未知字段、重复键或无效摘要格式属于输入错误，退出 2。
- `evaluator_declarations` 在详细输出中列出核对字段、清单原始字节摘要及 `status`。工具没有核验实际运行版本，`verified` 始终为 `false`。仅填版本时，`same` 只表示版本字符串相同。它不会解除原有的条件冲突或缺项。
- 报告资料完整时，声明不同为 `different`，整组退出 4。缺条目、报告摘要不匹配、字段缺失或仅有环境编号时为 `unknown`，退出 3，查看各行 `evaluator_issue`。资料不足时优先保留未知状态。两种情形均不显示任何测量值。清单不会改变历史报告或触发复算。

## 运行时生成一条声明

在源码仓库根目录使用[可选命令](../scripts/run_geometry_with_record.py)，把简短的非敏感标签放在原有[评价或复算参数](../native/worker/geometry_evaluation.py)之前。例如已有两份请求时，分别指定新的结果目录。

```sh
python3 -B scripts/run_geometry_with_record.py A --config A.json --output-directory A
python3 -B scripts/run_geometry_with_record.py B --config B.json --output-directory B
```

每次成功在标准输出给出一个以标签为键的 JSON 对象。将各次对象原样保留，用下例在内存中合成清单。`outputs` 是每次命令捕获的退出码和标准输出字节。将打印的 JSON 另存为全新的 `records.json`，供上方 `--evaluator-records` 使用。不要重定向到已有文件。

```python
import json

def collect_records(outputs):
    records = {}
    for code, raw in outputs:
        if code != 0:
            raise ValueError("Incomplete run")
        item = json.loads(raw)
        if len(item) != 1 or records.keys() & item.keys():
            raise ValueError("Expected one distinct label per run")
        records.update(item)
    print(json.dumps(records, ensure_ascii=True))
```

- 退出 0 表示本次运行记录齐全。测量状态和能否比较仍须检查原报告。参数或评价失败退出 2，取消沿用 130，不输出记录。已生成评价结果但有记录字段无法确认时退出 3，字段为 `null`，保留本次结果目录。不要据此补填旧报告。
- `report_sha256` 取自本次生成的报告原始字节。`source_sha256` 取自导入前读取的 `native/backend/geometry_evaluation.py`，完成后核对文件字节及实际入口函数的代码对象。没有推断产品发布版本，省略手填的 `version`。运行记录不能证明作者身份、部署环境、全部依赖、逐点等价或真实精度。
- `environment` 仅列出 Python、NumPy、SciPy 和 plyfile 的版本。未加载写作 `not-loaded`。plyfile 未公开版本时只查对应模块旁的发行包元数据。不同依赖记录会保守判为不同，哪怕部分差异仅由输入类型引起。记录不含原始路径、环境变量或输入内容。原报告仍可能包含路径，分享前请复核。
- 该入口在当前进程调用原工作程序，仍只向新目录写入原有评价文件。原 CLI 不加此脚本时保留原回执和退出码。复算时使用原有 `--replay-report`、`--report-sha256` 与必要的显式输入参数，记录对应新报告。

[Linux CPU 合成测试](../scripts/test_run_geometry_with_record.py) 2/2 通过，覆盖新评价、复算、比较器读取、已有目录拒绝和源码不一致时返回未知。另对解析平面及四点 PLY 各运行默认和记录命令，2/2 组报告与距离归档逐字节相同，摘要均与生成文件相符。Python 3.12.16、NumPy 2.3.5，四点组另加载 SciPy 1.17.0 和 plyfile 1.0.3。本轮未验证历史运行环境、第三方读取器、Windows、桌面、GPU 或真实模型。

## 合成验证与来源

基于 [RC48](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bec24667a92107fa0fdb691f66d7b4a5e6656959)，改编自[既有独立预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fdc8deed5fe27ea3ed5fdad6fde96029adc0455e/scripts/compare_geometry_reports.py)。RC48 的[原验证器](../native/tests/verify_geometry_report.py)比较两个版本的合成复算结果。此次入口复用预检逻辑，补充分侧校验、三语表格与标准库支持。旧工具使用 `--output`，本入口只写标准输出，使用 `--json` 查看详情。

在 Linux CPU 上用 [RC48 评价命令](../native/worker/geometry_evaluation.py)生成 6 份合成报告。固定参考是 z = 0 m 的单位方形，阈值 0.125 m，种子 3，每侧请求 4 点，参考为 2 × 2 网格中心，ROI 为 [0, 0, −1] 至 [1, 1, 1] m。三个候选与参考采用相同坐标轴和单位变换。

| 候选 | 候选→参考 RMSE（m） | 参考→候选 RMSE（m） | 覆盖 | 有限超阈 | 反向缺测 |
|---|---:|---:|---:|---:|---:|
| A，平移到 z = 0.125 | 0.125 | 0.125 | 4/4 | 0 | 0 |
| B，平移到 z = 0.25 | 0.25 | 0.25 | 0/4 | 4 | 0 |
| C，同面，仅保留 x ∈ [0, 0.5] | 0 | 0.1767766952966369 | 2/4 | 2 | 0 |

同组 3/3 行符合手算。另把参考移至 z = 0.125 m、单独把 B 的阈值改为 0.25 m，分别得到 `reference` 和 `threshold` 差异。将候选移至 z = 2 m 后，ROI 内没有候选样本，结果为 `unknown`。3/3 对照均隐藏整组数值，6/6 原报告文件摘要未变。

运行 `python3 -ISB scripts/test_compare_geometry_reports.py -v` 可复验[标准库测试](../scripts/test_compare_geometry_reports.py)。RC48 的原有 7/7 项通过，含手制点云摘要、部分缺测、种子、条件差异、旧记录和三语输出。实际评价器用已有 NumPy 生成解析平面报告，对照命令与单测均在禁用第三方包的环境执行。未实测真实点云、网格、深度产品、桌面 UI、Windows、GPU 或训练。没有改动既有报告、指标、训练或安装设置，未发布。

在 [RC49](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8876496c8a8cb84d883ac7636534fd7a3f7ca12c) 上增加声明核对后，上述标准库测试 12/12 通过，含 5 项新增测试。另用上表的合成报告及虚构声明运行命令行，9/9 组符合预期。相同声明保留表中数值。不同版本、缺记录、摘要过期、仅一方提供环境编号都隐藏数值。同一声明仍保留阈值不同、参考不同、旧版缺分侧记录、ROI 内无样本四种限制。6 份原报告、1 份模拟旧报告与 9 份清单的字节均保持不变。不带清单时，对正常、阈值冲突和模拟旧报告分别核对三语表格及 JSON，12/12 组标准输出、错误输出和退出码与 RC49 相同。

## RC51 合并复核

[RC50](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6407bf368cade5c2311d5e8b9c0add572e98a894) 的表格示例可直接读取[评价器声明分支](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/af38fdc631ddf9f0a1ea31ac532cb403b4675b93)的输出。启用声明时，请保留原始 JSON 中的 `evaluator_declarations` 和清单。表格本身没有声明列，声明相同也无法证明实际运行版本。

Linux CPU 合成复核中，默认表格、默认 JSON、阈值冲突、模拟旧报告缺项和仅传一份报告共 5/5 组标准输出、错误流与退出码均与 RC50 相同。虚构声明 4/4 组符合预期。相同声明沿用 3 行 × 30 列，声明不同、缺一条记录、报告摘要过期均为 0 行，退出码分别为 4、3、3。5 份报告和 4 份清单原字节均保留。未认证历史报告的运行环境、第三方严格解析器兼容性或真实精度。[RC50 历史失败与跳过](validation/rc50-2026-12-27.zh-CN.md)继续保留。原生代码、训练来源和锁定检查点均未修改，未安装或发布。
