"""Bounded offscreen Save As acceptance. Run from a verified repository root.

python3 -B docs/validation/rc135-report-limits-2026-12-29.py /path/to/probe
The paired probe invokes this checkout's real initialization worker. Use an
isolated temporary HOME and a trusted interpreter with project dependencies.
"""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path.cwd()
sys.path.insert(0, str(ROOT))
from scripts.test_check_training_initialization import imported, VIEWS, snapshot
from native.backend.camera_admission import admit_locked_dataset
from native.backend.initialization import inspect_initialization
from native.worker.initialization import _training_view_diagnostics

LIMIT = 16 * 1024 * 1024


def encode(obj):
    return json.dumps(obj, sort_keys=True, ensure_ascii=False, indent=2, allow_nan=False).encode("utf-8")


def run(probe, tmp):
    dataset = imported(tmp, [VIEWS[0], ("second.png", .02, 0.), ("holdout.png", 0., 1.5)])
    original = snapshot(tmp)
    data = admit_locked_dataset(dataset)["dataset"]
    source = tmp / "request.json"
    source.write_bytes(encode(dict(schema="gsw.initialization_request/1", input_data_identity=data["data_identity"],
                                   backend="3dgs", resolution=1, initialization=data["initialization"])))
    normalized = tmp / "normalized.json"
    ui = [probe, ROOT, sys.executable, dataset]
    subprocess.run([*ui, source, "normalize", normalized], check=True, timeout=30)
    request = json.loads(normalized.read_bytes())
    # Only the length of the synthetic provenance notes changes. A single
    # report includes them in request, normalized_request and initialization.
    notes = {"records": [], "note": ""}
    request["initialization"]["provenance"] = notes
    reference = inspect_initialization(data, dataset, request)
    assert reference["status"] == "ready"
    details = _training_view_diagnostics(data, reference)
    base = len(encode(reference))
    extra = len(encode(dict(reference, training_view_diagnostics=details))) - base
    failures = []
    for name in ("ordinary", "with_details", "fallback", "over"):
        with tempfile.TemporaryDirectory(dir=tmp) as folder:
            folder = Path(folder)
            req, out = folder / "input.json", folder / "output.json"
            if name != "ordinary":
                notes.update(records=["A" * 1024] * 5300, note="")
                offset = len(encode(inspect_initialization(data, dataset, request)))
                target = LIMIT - extra if name == "with_details" else LIMIT
                pad = (target - offset) // 3 + int(name == "over")
                assert 0 < pad < 200000
                notes["note"] = "b" * pad
            req.write_bytes(encode(request))
            report = inspect_initialization(data, dataset, request)
            assert report["point_sha256"] == reference["point_sha256"]
            assert report["coverage"] == reference["coverage"]
            assert _training_view_diagnostics(data, report) == details
            plain = len(encode(report))
            include = plain + extra <= LIMIT
            if include:
                report["training_view_diagnostics"] = details
            size = plain + (extra if include else 0)
            if name in ("with_details", "fallback"):
                assert LIMIT - 2 <= size <= LIMIT and include == (name == "with_details")
            if name == "over":
                assert LIMIT < plain <= LIMIT + 3
            rejected = plain > LIMIT
            worker = [sys.executable, "-B", ROOT / "native/worker/initialization.py",
                      "--operation", "inspect", "--dataset", dataset, "--request", req,
                      "--report", out, "--expected-identity", data["data_identity"]]
            p = subprocess.run(worker, input=b"", capture_output=True, timeout=40)
            assert p.returncode == (2 if rejected else 0), p.stderr[-300:]
            if rejected:
                assert json.loads(p.stderr)["code"] == "initialization_resource_limit"
                assert not out.exists() and list(folder.iterdir()) == [req]
            else:
                assert json.loads(p.stdout)["success"] and out.read_bytes() == encode(report)
                assert len(list(folder.iterdir())) == 2
            q = subprocess.run([*ui, req, "reject" if rejected else "accept", out],
                               input=b"", capture_output=True, timeout=70)
            if q.returncode not in (0, 4):
                raise RuntimeError((name, q.returncode, q.stderr[-350:]))
            result = json.loads(q.stdout)
            assert result["worker_exit"] == p.returncode
            assert result["details"] == include
            assert req.read_bytes() == encode(request)
            assert not out.exists() if rejected else out.read_bytes() == encode(report)
            assert snapshot(dataset) == {k.split("project/datasets/small/", 1)[1]: v
                                         for k, v in original.items() if k.startswith("project/datasets/small/")}
            print(json.dumps(dict(case=name, core_bytes=plain, optional_bytes=extra,
                                  worker_bytes=0 if rejected else size, ui_exit=q.returncode, **result)), flush=True)
            if q.returncode:
                failures.append(name)
    assert all(snapshot(tmp)[k] == v for k, v in original.items())
    if failures:
        print("Accepted report could not be saved: " + ", ".join(failures), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    if not __debug__ or os.environ.get("QT_QPA_PLATFORM") != "offscreen":
        raise SystemExit("Use assertions and QT_QPA_PLATFORM=offscreen.")
    with tempfile.TemporaryDirectory() as tmp:
        raise SystemExit(run(Path(sys.argv[1]).resolve(strict=True), Path(tmp).resolve()))
