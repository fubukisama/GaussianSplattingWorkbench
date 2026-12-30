# SPDX-License-Identifier: MIT
"""Three synthetic surfaces only. No input files or ranking.
仅用三个合成表面，无需输入文件，不排名。合成面のみ。入力ファイル不要、順位付けなし。
"""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


# Same 30 columns as the comparison_rows example in GEOMETRY_COMPARISON.zh-CN.md.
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


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(script, *args):
    return subprocess.run([sys.executable, "-B", ROOT / "scripts" / script, *args],
                          stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, timeout=60)


def evaluate(tmp, label, height, width=1, threshold=.125):
    pose = dict(s=1, R=[[1, 0, 0], [0, 1, 0], [0, 0, 1]], t=[0, 0, 0], input_frame="wall", output_frame="wall")
    plane = dict(frame="wall", unit="m", to_evaluation=pose, kind="plane_patch",
                 axis_u=[1, 0, 0], axis_v=[0, 1, 0], range_v=[0, 1])
    request = dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="wall", unit="m"),
                   reference=dict(plane, origin=[0, 0, 0], range_u=[0, 1],
                                  provenance=dict(role="independent_reference", source="synthetic")),
                   candidate=dict(plane, origin=[0, 0, height], range_u=[0, width]),
                   coverage_threshold=threshold, sampling=dict(seed=3, count=4, reference_grid_shape=[2, 2]),
                   roi=dict(frame="wall", unit="m", min=[0, 0, -1], max=[1, 1, 1]))
    config, folder = tmp / (label + ".json"), tmp / label
    with config.open("x", encoding="utf-8") as stream:
        json.dump(request, stream)
    process = run("run_geometry_with_record.py", label, "--config", config, "--output-directory", folder)
    process.check_returncode()
    record = json.loads(process.stdout)[label]
    report = folder / "report.json"
    if (record["report_sha256"] != digest(report)
            or record["source_sha256"] != digest(ROOT / "native/backend/geometry_evaluation.py")
            or not record["environment"]):
        raise ValueError("Incomplete or mismatched record")
    return report, record


def compare(tmp, name, cases, expected):
    manifest = tmp / (name + ".json")
    records = {k: record for k, (_, record) in cases.items() if record is not None}
    with manifest.open("x", encoding="utf-8") as stream:
        json.dump(records, stream)
    args = ["--json", "--evaluator-records", manifest]
    for label, (path, _) in cases.items():
        args.extend(["--report", label, path])
    result = run("compare_geometry_reports.py", *args)
    if result.returncode != expected:
        raise RuntimeError((name, result.returncode))
    doc, rows = comparison_rows(result.returncode, result.stdout)
    if doc["evaluator_declarations"]["verified"] or doc["evaluator_declarations"]["records_sha256"] != digest(manifest):
        raise ValueError("Unexpected declaration status")
    if expected and (rows or any("measurements" in item for item in doc["reports"])):
        raise ValueError("Unexpected measurements")
    print(name, doc["status"], "exit", result.returncode, "rows", len(rows))
    return doc, rows


def demo(tmp):
    cases = {"A": evaluate(tmp, "A", .125), "B": evaluate(tmp, "B", .25),
             "C": evaluate(tmp, "C", 0, width=.5)}
    doc, rows = compare(tmp, "fixed", cases, 0)
    declaration = doc["conditions"]["evaluator_declaration"]
    print("synthetic | m | threshold", doc["conditions"]["threshold"], "| verified=false")
    print("source_sha256", declaration["source_sha256"], declaration["environment"])
    print("label | RMSE candidate->reference | RMSE reference->candidate | covered/total | report_sha256")
    for row in rows:
        print(row["label"], row["candidate_to_reference_rmse"], row["reference_to_candidate_rmse"],
              f'{row["coverage_covered"]}/{row["coverage_denominator"]}', row["report_sha256"], sep=" | ")

    # Re-evaluate B with another threshold. Do not edit a report or its declaration.
    other = evaluate(tmp, "B_alt", .25, threshold=.25)
    changed, _ = compare(tmp, "different_threshold", {"A": cases["A"], "B_alt": other, "C": cases["C"]}, 4)
    if changed["mismatches"] != ["threshold"]:
        raise ValueError("Expected only a threshold mismatch")

    # Keep the same three reports and omit just C's declaration from this second manifest.
    missing, _ = compare(tmp, "missing_C_record", dict(cases, C=(cases["C"][0], None)), 3)
    if missing["reports"][2].get("evaluator_issue") != "missing_declaration":
        raise ValueError("Expected a missing declaration")


if __name__ == "__main__":
    if len(sys.argv) != 1:
        sys.exit("No arguments / 无需参数 / 引数不要")
    with tempfile.TemporaryDirectory() as directory:
        demo(Path(directory))
