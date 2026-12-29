# SPDX-License-Identifier: MIT
"""RC164 synthetic records, comparison, optional ROI audits and paired recomputation."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from scripts.test_audit_mesh_roi_support import FIX, RUN, TOOL, AUDIT, call, sha, triangles


def save(path, data):
    with path.open("x", encoding="utf-8") as out:
        json.dump(data, out, allow_nan=False)
    return sha(path)


def run(folder):
    point = FIX["fixture"](folder, "point", FIX["A"], True)
    changed = FIX["fixture"](folder, "shifted", [(x,y,z+1/64) for x,y,z in FIX["A"]], True)
    b = FIX["fixture"](folder, "b", FIX["B"], False)
    mesh = FIX["fixture"](folder, "mesh", FIX["FACE"], True)
    moved = triangles(folder, "raised", [[(x,y,z+1/64) for x,y,z in FIX["FACE"]]], True)
    probes = FIX["fixture"](folder, "probes", FIX["Q"], False)
    items = {"P": (point,b), "Q": (changed,b), "empty": (point,b), "M": (mesh,probes), "N": (moved,probes)}
    records, pins, bindings = {}, {}, {}
    for key, (candidate, reference) in items.items():
        box = FIX["SLIVER" if key == "empty" else "BOX"]
        req = dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="site", unit="m"),
                   candidate=candidate, reference=dict(reference, provenance=dict(
                       role="independent_reference", source="analytic fixture")),
                   sampling=dict(count=32, seed=17), coverage_threshold=3/16,
                   roi=dict(frame="site", unit="m", min=box[0], max=box[1]))
        config = folder/(key+".json")
        save(config, req)
        row = call(RUN, key, "--config", config, "--output-directory", folder/key)
        pins[key] = save(folder/(key+".record.json"), row)
        records.update(row)

    checks = [("P","Q",0,"comparable"), ("M","N",0,"comparable"),
              ("P","empty",3,"unknown"), ("P","M",4,"not_comparable")]
    for x, y, _, _ in checks:
        path = folder/(x+y+".records.json")
        bindings[x+y] = (path, save(path, {k: records[k] for k in (x, y)}))

    def compare():
        raw = {}
        for x, y, code, status in checks:
            path, pin = bindings[x+y]
            assert sha(path) == pin
            p = subprocess.run([sys.executable, "-B", ROOT/"scripts/compare_geometry_reports.py",
                                "--report", x, folder/x/"report.json", "--report", y, folder/y/"report.json",
                                "--evaluator-records", path, "--json"], cwd=ROOT,
                               input=b"", capture_output=True, timeout=30)
            result = json.loads(p.stdout)
            assert p.returncode == code and result["status"] == status, (x, y, p.returncode, result["status"])
            assert all(("measurements" in row) == (code == 0) for row in result["reports"])
            raw[x+y] = p.stdout
        return raw

    def snapshot():
        return {f: sha(f) if f.is_file() else None for f in folder.rglob("*")}

    baseline = snapshot()
    prior = compare()
    audit = {}
    for key, (candidate, reference) in items.items():
        args = ["--evaluator-records", folder/(key+".record.json"), "--records-sha256", pins[key],
                "--label", key, "--report", folder/key/"report.json", "--distances", folder/key/"distances.npz",
                "--candidate", folder/candidate["path"], "--reference", folder/reference["path"]]
        is_mesh = candidate["kind"] == "mesh"
        result = call(TOOL if is_mesh else AUDIT, *args)
        assert result["archive_bytes_match"] and result["report_sha256"] == records[key]["report_sha256"]
        if is_mesh:
            opt = call(TOOL, "--certify-boxes", *args)
            opt.pop("box_work")
            assert opt == result
        d = result["directions"]["reference_to_candidate"]
        audit[key] = dict(status=result["report_status"], archive=result["distances_sha256"],
                          queries=d["query_count"], hits=sum(d["within_threshold"].values()),
                          exterior_hits=d["within_threshold"]["outside_only"])
    assert audit["empty"]["status"] == "no_reconstruction_samples_in_roi"
    assert (audit["empty"]["queries"], audit["empty"]["exterior_hits"]) == (2,2)
    assert (audit["M"]["queries"], audit["M"]["hits"], audit["M"]["exterior_hits"]) == (5,4,3)
    assert compare() == prior and snapshot() == baseline
    path, pin = bindings["PQ"]
    paired = folder/"new"
    pair = call(ROOT/"scripts/recompute_geometry_pair.py",
                "--side", "P", folder/"P/report.json", folder/point["path"],
                "--side", "Q", folder/"Q/report.json", folder/changed["path"],
                "--reference", folder/b["path"], "--evaluator-records", path, "--records-sha256", pin,
                "--source-sha256", sha(ROOT/"native/backend/geometry_evaluation.py"),
                "--output-directory", paired)
    assert pair["complete"] and pair["status"] == "comparable"
    fresh = json.loads((paired/"pair/comparison.json").read_bytes())
    old = json.loads(prior["PQ"])
    assert fresh["status"] == "comparable" and old["conditions"] == fresh["conditions"]
    # Replay selects absolute paths explicitly. Keep the old report and check
    # the new report identity against its own declaration, then compare results.
    for i, key in enumerate(("P","Q"), 1):
        dest = paired/"pair"/str(i)
        assert fresh["reports"][i-1]["report_sha256"] == sha(dest/"report.json")
        assert old["reports"][i-1]["measurements"] == fresh["reports"][i-1]["measurements"]
        assert (dest/"distances.npz").read_bytes() == (folder/key/"distances.npz").read_bytes()
    assert {k:v for k,v in snapshot().items() if k != paired and paired not in k.parents} == baseline
    return dict(audit=audit, comparisons=[dict(labels=[x,y], exit=code, status=status, byte_identical=True)
                                         for x,y,code,status in checks], archived_inputs_unchanged=True,
                pair=dict(complete=True, comparison="comparable", measurements_and_npz_identical=True))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Enable assertions")
    with tempfile.TemporaryDirectory() as tmp:
        print(json.dumps(run(Path(tmp).resolve()), indent=2))
