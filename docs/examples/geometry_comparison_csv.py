# SPDX-License-Identifier: MIT
"""python3 -B docs/examples/geometry_comparison_csv.py

Synthetic planes only. Keep new reports, declarations and UTF-8 CSVs in a fresh
directory under the current one. Codes 3 and 4 give a header only. No ranking.
仅用合成平面。每次在当前目录下新建目录，保留报告、声明和 CSV。退出码 3、4 仅有表头。
合成平面のみ。毎回新しいディレクトリに報告・申告・CSV を保存。終了コード 3、4 は見出しのみ。
"""
import csv
from pathlib import Path
import subprocess
import sys
import tempfile

from geometry_comparison import ROOT, compare, digest, evaluate


def check(root, name, cases, code, header=None):
    files = [item for report, _ in cases.values()
             for item in (report, report.with_name("distances.npz"))]
    before = {path: digest(path) for path in files}
    doc, expected = compare(root, name, cases, code)  # existing JSON example writes the manifest
    manifest = root / (name + ".json")
    args = [sys.executable, "-B", ROOT / "scripts/compare_geometry_reports.py",
            "--csv", "--evaluator-records", manifest]
    for label, (path, _) in cases.items():
        args.extend(["--report", label, path])
    result = subprocess.run(args, stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
    reason = doc["status"] if code else ""
    if result.returncode != code or result.stderr.decode("utf-8").strip() != reason:
        raise ValueError("Unexpected CSV status")
    if digest(manifest) != doc["evaluator_declarations"]["records_sha256"] or any(
            digest(path) != sha for path, sha in before.items()):
        raise ValueError("Input changed")

    target = root / (name + ".csv")
    with target.open("xb") as stream:
        stream.write(result.stdout)
    with target.open(encoding="utf-8", newline="") as stream:
        fields, *rows = csv.reader(stream, strict=True)
    if len(fields) != 30 or len(set(fields)) != 30 or (header is not None and fields != header):
        raise ValueError("Unexpected CSV header")
    if len(rows) != (0 if code else len(cases)):
        raise ValueError("Unexpected CSV row count")
    for row, values in zip(rows, expected, strict=True):
        label = values["label"]
        report, record = cases[label]
        wanted = dict(values)
        del wanted["frame"]
        wanted["label_text"] = "Label " + wanted.pop("label")
        wanted["evaluator_declaration_status"] = "same"
        if (wanted["report_sha256"] != before[report]
                or wanted["report_sha256"] != record["report_sha256"]
                or wanted["distances_sha256"] != before[report.with_name("distances.npz")]
                or dict(zip(fields, row, strict=True)) != {k: "" if v is None else str(v) for k, v in wanted.items()}):
            raise ValueError("CSV differs from the bound reports or JSON")
    print(target.name, "columns", len(fields), "rows", len(rows))
    return fields


def demo():
    root = Path(tempfile.mkdtemp(dir=".", prefix="synthetic-csv-"))
    print(root.name, flush=True)
    cases = {"A": evaluate(root, "A", .125), "B": evaluate(root, "B", .25),
             "C": evaluate(root, "C", 0, width=.5)}
    header = check(root, "fixed", cases, 0)
    check(root, "missing_C_record", dict(cases, C=(cases["C"][0], None)), 3, header)
    alt = evaluate(root, "B_alt", .25, threshold=.25)
    check(root, "different_threshold", {"A": cases["A"], "B_alt": alt, "C": cases["C"]}, 4, header)


if __name__ == "__main__":
    if len(sys.argv) != 1:
        sys.exit("No arguments / 无需参数 / 引数不要")
    demo()
