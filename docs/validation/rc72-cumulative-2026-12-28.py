"""RC70 to RC72 comparison smoke, CPU synthetic files in a new temporary directory."""
import argparse
import csv
import hashlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def invoke(repo, entry, *args, status=0, table=False):
    result = subprocess.run([sys.executable, "-B", entry, *args], cwd=repo,
                            input=b"", capture_output=True, timeout=45)
    if result.returncode != status:
        raise RuntimeError((entry, status, result.returncode, result.stdout[:300], result.stderr[:300]))
    if table:
        return list(csv.reader(io.StringIO(result.stdout.decode("utf-8"))))
    return json.loads(result.stdout)


def exercise(old, current, root):
    def cloud(name, z):
        path = root / (name + ".ply")
        with path.open("x", encoding="ascii") as f:
            f.write("ply\nformat ascii 1.0\nelement vertex 3\nproperty double x\n"
                    "property double y\nproperty double z\nend_header\n")
            for x, y in ((0, 0), (0, 1), (1, 0)):
                f.write(f"{x} {y} {z}\n")
        return path

    def role(p):
        return dict(path=str(p), sha256=digest(p), kind="points", unit="m", frame="demo",
                    to_evaluation=dict(s=1, R=[[1, 0, 0], [0, 1, 0], [0, 0, 1]], t=[0, 0, 0],
                                       input_frame="demo", output_frame="demo"))

    def write(name, value):
        path = root / (name + ".json")
        with path.open("x", encoding="utf8") as f:
            json.dump(value, f, allow_nan=False)
        return path

    a, b = cloud("A", .125), cloud("B", .25)
    ref, other = cloud("R", 0), cloud("R2", .0625)
    provenance = dict(role="independent_reference", source="synthetic")
    requests = {}
    for name, model, standard, threshold in (("A", a, ref, .125), ("B", b, ref, .125),
                                              ("ref", b, other, .125), ("limit", b, ref, .5)):
        requests[name] = write(name, dict(
            schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="demo", unit="m"),
            candidate=role(model), reference=dict(role(standard), provenance=provenance),
            sampling=dict(count=8, seed=72), coverage_threshold=threshold))
    frozen = {p: digest(p) for p in root.iterdir()}
    records = {}

    def record(repo, name, args):
        dest = root / name
        row = invoke(repo, "scripts/run_geometry_with_record.py", name, *args,
                     "--output-directory", dest)[name]
        assert row["source_sha256"] == digest(repo / "native/backend/geometry_evaluation.py")
        assert row["report_sha256"] == digest(dest / "report.json") and row["environment"]
        for filename in ("report.json", "distances.npz"):
            frozen[dest / filename] = digest(dest / filename)
        records[name] = row

    def replay(name, model):
        report = root / name / "report.json"
        return ["--replay-report", report, "--report-sha256", digest(report),
                "--candidate-input", model, "--reference-input", ref]

    for key, model in (("A", a), ("B", b)):
        record(old, "old" + key, ["--config", requests[key]])
        record(current, "new" + key, replay("old" + key, model))
        for filename in ("report.json", "distances.npz"):
            assert (root / ("old" + key) / filename).read_bytes() == (root / ("new" + key) / filename).read_bytes()
    assert records["oldA"]["source_sha256"] != records["newA"]["source_sha256"]
    for key in ("ref", "limit"):
        record(current, key, ["--config", requests[key]])
    assert len({v["environment"] for v in records.values()}) == 1

    checks = []
    for first, second, expected, reason in [
        ("oldA", "oldB", 0, None), ("newA", "newB", 0, None),
        ("oldA", "newA", 4, "evaluator_declaration"), ("newA", "ref", 4, "reference"),
        ("newA", "limit", 4, "threshold"), ("newB", "newA", 3, "incomplete")]:
        declarations = {x: records[x] for x in (first, second)}
        if expected == 3:
            del declarations[second]
        manifest = write(first + "-" + second, declarations)
        args = ["--evaluator-records", manifest, "--report", first, root / first / "report.json",
                "--report", second, root / second / "report.json"]
        compare = "scripts/compare_geometry_reports.py"
        result = invoke(current, compare, "--json", *args, status=expected)
        rows = invoke(current, compare, "--csv", *args, status=expected, table=True)
        assert result["status"] == {0: "comparable", 3: "unknown", 4: "not_comparable"}[expected]
        assert result["evaluator_declarations"]["verified"] is False
        if expected == 4:
            assert result["mismatches"] == [reason], result.get("mismatches")
        if expected:
            assert len(rows) == 1 and all("measurements" not in r for r in result["reports"])
        else:
            assert len(rows) == 3 and all(len(row) == 30 for row in rows)
            counts = [r["measurements"]["completeness"] for r in result["reports"]]
            assert [(s["covered"], s["denominator"]) for s in counts] == [(3, 3), (0, 3)]
        checks.append(dict(labels=[first, second], status=result["status"], exit=expected,
                           reason=reason, csv_data_rows=len(rows)-1))

    entry = "native/worker/geometry_evaluation.py"
    target = root / "retry"
    for name, args, code in [
        ("wrong candidate", replay("oldA", b), "geometry_replay_input_mismatch"),
        ("wrong reference", replay("oldA", a)[:-1] + [other], "geometry_replay_input_mismatch"),
        ("wrong report digest", replay("oldA", a)[:3] + [records["oldB"]["report_sha256"]]
         + replay("oldA", a)[4:], "geometry_replay_report_changed")]:
        before = set(root.iterdir())
        result = invoke(current, entry, *args, "--output-directory", target, status=2)
        assert result["code"] == code and before == set(root.iterdir()), (name, result)
    retry = replay("oldA", a) + ["--output-directory", target]
    assert invoke(current, entry, *retry)["replayInputsVerified"]
    assert invoke(current, entry, *retry, status=2)["code"] == "geometry_fresh_output_directory_required"
    for filename in ("report.json", "distances.npz"):
        assert (target / filename).read_bytes() == (root / "oldA" / filename).read_bytes()
    assert all(digest(p) == h for p, h in frozen.items())
    print(json.dumps(dict(environment=records["newA"]["environment"], comparisons=checks,
                          frozen_files=len(frozen), rejected_replays=3, retry_identical=True,
                          existing_output_protected=True), indent=2))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Use normal Python with assertions enabled.")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, required=True)
    options = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        exercise(options.baseline.resolve(), options.candidate.resolve(), Path(folder).resolve())
