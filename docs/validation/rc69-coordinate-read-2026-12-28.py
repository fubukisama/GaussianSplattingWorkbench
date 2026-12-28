"""Synthetic Linux CPU replay. Run from an isolated scratch directory with TMPDIR set."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time


CASES = {"points": (65536, "<"), "2dgs": (24576, ">"), "3dgs": (16384, "<")}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def generate(root):
    import numpy as np
    from plyfile import PlyData, PlyElement

    for name, (n, order) in CASES.items():
        path = root / (name + ".ply")
        rng = np.random.default_rng(20261228)
        if name == "points":
            fields = [(key, "f8") for key in ("x", "y", "z")] + [
                ("red", "u1"), ("green", "u1"), ("blue", "u1"),
                ("label", "u2"), ("intensity", "f4"), ("tag", "u4")]
        else:
            names = ["x", "y", "z", "nx", "ny", "nz", "f_dc_0", "f_dc_1", "f_dc_2", "opacity"]
            for key, size in (("scale", int(name[0])), ("rot", 4), ("f_rest", 9 if name == "2dgs" else 45)):
                names.extend(f"{key}_{k}" for k in range(size))
            fields = [(key, "f4") for key in names]
        rows = np.empty(n, dtype=fields)
        for field, kind in fields:
            rows[field] = rng.uniform(-2., 2., n) if kind.startswith("f") else np.arange(n, dtype=kind)
        if name == "points":
            rows["x"] += 4500000.125
        PlyData([PlyElement.describe(rows, "vertex")], byte_order=order).write(path)
        eye = np.eye(3).tolist()
        metadata = dict(schema="gsw.training_camera_contract/1", backend="2dgs" if name == "2dgs" else "3dgs",
            input_data_identity=hashlib.sha256(("synthetic-" + name).encode()).hexdigest(), pose_policy="locked",
            scale=dict(status="source_declared", source_unit="cm", meters_per_unit=.01, canonical_unit="m",
                       evidence=[dict(kind="source_declaration")]),
            transforms=dict(source_to_canonical=dict(s=.01, R=eye, t=[0., 0., 0.], applied=True),
                            canonical_to_training=dict(s=2., R=eye, t=[.25, -.5, 1.], applied=True)),
            views=[dict(view_id="one", split="train", width=16, height=12,
                        K=[[12., 0., 8.], [0., 12., 6.], [0., 0., 1.]], training_c2w_opencv=np.eye(4).tolist())],
            ply_sha256=digest(path))
        path.with_suffix(".camera-scale.json").write_text(json.dumps(metadata), encoding="utf-8")


PROFILE = """
import json, sys, time
from native.backend import camera_scale_export as ce
stats = {}
def timer(fn, label):
    def measure(*a, **kw):
        start = time.perf_counter_ns()
        result = fn(*a, **kw)
        bucket = stats.setdefault(label, [0, 0])
        bucket[0] += 1
        bucket[1] += time.perf_counter_ns() - start
        return result
    return measure
if hasattr(ce, "_read_export_ply"):
    ce._read_export_ply = timer(ce._read_export_ply, "decode")
else:
    ce.PlyData.read = staticmethod(timer(ce.PlyData.read, "decode"))
ce.PlyData.write = timer(ce.PlyData.write, "write_ply")
ce._hash = timer(ce._hash, "hash")
start = time.perf_counter_ns()
status = ce.main()
stats["main"] = [1, time.perf_counter_ns() - start]
print(json.dumps(stats), file=sys.stderr)
sys.exit(status)
"""


def arguments(root, folder, name, polling):
    return ["--input", str(root / (name + ".ply")), "--output", str(folder / "metric.ply"),
            "--coordinates", "metric", "--unit", "m", "--representation",
            "point_cloud" if name == "points" else "gaussian"] + (
            ["--cancel-file", str(root / "cancel.request")] if polling else [])


def profile(repo, root, name, polling):
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        run = subprocess.run([sys.executable, "-B", "-c", PROFILE, *arguments(root, Path(tmp), name, polling)],
                             cwd=repo, capture_output=True, timeout=60)
        if run.returncode or not json.loads(run.stdout)["success"]:
            raise RuntimeError(run.stderr.decode())
        return json.loads(run.stderr)


def run_cli(repo, root, name, polling):
    with tempfile.TemporaryDirectory(dir=root) as tmp, tempfile.TemporaryFile(dir=root) as log:
        folder = Path(tmp)
        cmd = [sys.executable, "-B", "-m", "native.backend.camera_scale_export",
               *arguments(root, folder, name, polling), "--progress-json"]
        start = time.perf_counter_ns()
        with subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT, cwd=repo) as proc:
            _, status, usage = os.wait4(proc.pid, 0)
            elapsed = time.perf_counter_ns() - start
            proc.returncode = os.waitstatus_to_exitcode(status)
        log.seek(0)
        raw = log.read()
        if proc.returncode:
            raise RuntimeError(raw.decode())
        receipt = json.loads(raw.splitlines()[-1])
        output = {p.name: digest(p) for p in sorted(folder.iterdir())}
        if (set(output) != {"metric.ply", "metric.camera-scale.json", "metric.cameras.json"} or
                not receipt["success"] or receipt["vertex_count"] != CASES[name][0] or
                receipt["output_unit"] != "m" or receipt["output_sha256"] != output["metric.ply"] or
                receipt["camera_reference"]["sha256"] != output["metric.cameras.json"] or
                json.loads((folder / "metric.camera-scale.json").read_bytes()) != receipt):
            raise RuntimeError("inconsistent output or receipt")
        output["stdout"] = hashlib.sha256(raw).hexdigest()
        return {"wall_ms": elapsed / 1e6, "cpu_ms": (usage.ru_utime + usage.ru_stime) * 1000,
                "peak_rss_kib": usage.ru_maxrss}, output


def measure(roots, root, name, pairs, polling):
    model = root / (name + ".ply")
    sidecar = model.with_suffix(".camera-scale.json")
    before = [digest(model), digest(sidecar)]
    profiles = {label: profile(repo, root, name, polling) for label, repo in roots.items()}
    runs, reference = [], None
    for i in range(pairs):
        pair = {}
        labels = list(roots) if i % 2 == 0 else list(reversed(roots))
        for label in labels:
            pair[label], hashes = run_cli(roots[label], root, name, polling)
            if reference is None:
                reference = hashes
            if hashes != reference or [digest(model), digest(sidecar)] != before:
                raise RuntimeError("output, progress, receipt or source changed")
        runs.append(pair)
    summary = {}
    for label in roots:
        summary[label] = {}
        for key in ("wall_ms", "cpu_ms", "peak_rss_kib"):
            values = [pair[label][key] for pair in runs]
            summary[label][key] = [min(values), statistics.median(values), max(values)]
    return {"vertices": CASES[name][0], "input_bytes": model.stat().st_size, "input_sha256": before,
            "output_sha256": reference, "profile_calls_ns": profiles, "runs": runs, "min_median_max": summary}


def main():
    if sys.platform != "linux":
        raise SystemExit("Linux only (wait4 reports peak RSS in KiB)")
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, required=True)
    parser.add_argument("--pairs", type=int, default=6, choices=range(1, 11))
    parser.add_argument("--no-cancel-file", action="store_true")
    args = parser.parse_args()
    roots = {"RC68": args.baseline.resolve(), "RC69": args.candidate.resolve()}
    os.environ.update(OPENBLAS_NUM_THREADS="1", OMP_NUM_THREADS="1", MKL_NUM_THREADS="1",
                      PYTHONDONTWRITEBYTECODE="1")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        # Keep array generation and NumPy imports out of the measuring parent's RSS.
        subprocess.run([sys.executable, "-B", "-c",
            "import runpy,sys,pathlib;runpy.run_path(sys.argv[1])['generate'](pathlib.Path(sys.argv[2]))",
            __file__, str(root)], check=True, timeout=30)
        records = {name: measure(roots, root, name, args.pairs, not args.no_cancel_file) for name in CASES}
        print(json.dumps(records, indent=2))


if __name__ == "__main__":
    main()
