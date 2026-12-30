"""Paired Linux CLI benchmark for a synthetic PLY mesh and a bounded plane."""
import argparse
import hashlib
import json
import os
import platform
import statistics
import struct
import subprocess
import sys
import tempfile
import time
from importlib.metadata import version
from pathlib import Path


WORKER = "native/worker/geometry_evaluation.py"
BACKEND = "native/backend/geometry_evaluation.py"
PROFILE = """
import json, resource, sys, time
from native.backend import geometry_evaluation as backend
from native.worker.geometry_evaluation import main
from plyfile import PlyData

events = []
def observe(fn):
    def call(*args, **kwargs):
        start = time.perf_counter()
        before = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
        value = fn(*args, **kwargs)
        after = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
        events.append([fn.__name__, before, after, round(1000 * (time.perf_counter() - start), 3)])
        return value
    return call

PlyData.read = staticmethod(observe(PlyData.read))
for key in ("_load", "_check_source_triangles", "_sample", "_distances"):
    setattr(backend, key, observe(getattr(backend, key)))
status = main()
print(json.dumps(events))
sys.exit(status)
"""


def sha(data):
    return hashlib.sha256(data).hexdigest()


def fixture(root, n, count):
    # Unequal triangles, non-axis fields, millimetres to metres, offset 0.125 m.
    ply = root / "grid.ply"
    with ply.open("xb") as stream:
        stream.write((f"ply\nformat binary_little_endian 1.0\nelement vertex {(n + 1)**2}\n"
                      "property double X\nproperty double y\nproperty double Z\n"
                      "property uchar red\nproperty uchar green\nproperty uchar blue\nproperty float intensity\n"
                      f"element face {2*n*n}\nproperty list uchar int vertex_indices\n"
                      "property ushort material_index\nend_header\n").encode("ascii"))
        vertex, face = struct.Struct("<dddBBBf"), struct.Struct("<BiiiH")
        for j in range(n + 1):
            for i in range(n + 1):
                stream.write(vertex.pack(1000*i + 125*(i % 2), 1000*j, 125, i % 256, j % 256, 47, i+j))
        for j in range(n):
            for i in range(n):
                a = j * (n + 1) + i
                b = a + n + 1
                stream.write(face.pack(3, a, a+1, b, (i+j) % 7))
                stream.write(face.pack(3, b, a+1, b+1, (i+j) % 7))
    transform = {"s": 1, "R": [[1, 0, 0], [0, 1, 0], [0, 0, 1]], "t": [0, 0, 0],
                 "input_frame": "grid", "output_frame": "grid"}
    config = root / "config.json"
    config.write_text(json.dumps({
        "schema": "gsw.geometry_evaluation_request/1", "evaluation_frame": {"id": "grid", "unit": "m"},
        "candidate": {"kind": "mesh", "path": ply.name, "unit": "mm", "frame": "grid",
                      "to_evaluation": dict(transform, s=.001)},
        "reference": {"kind": "plane_patch", "origin": [0, 0, 0], "unit": "m", "frame": "grid",
                      "to_evaluation": transform, "axis_u": [1, 0, 0], "axis_v": [0, 1, 0],
                      "range_u": [0, n], "range_v": [0, n],
                      "provenance": {"role": "independent_reference", "source": "analytic-plane"}},
        "sampling": {"seed": 71, "count": count}, "coverage_threshold": .1
    }), encoding="utf-8")
    return config, ply


def run(repo, config, output, search, profile=False):
    cmd = [sys.executable, "-B"] + (["-c", PROFILE] if profile else [WORKER])
    cmd.extend(["--config", str(config), "--output-directory", str(output)])
    if search != "numpy":
        cmd.extend(["--mesh-search", search])
    with tempfile.TemporaryFile() as log:
        start = time.perf_counter()
        with subprocess.Popen(cmd, cwd=repo, stdin=subprocess.DEVNULL, stdout=log, stderr=log) as proc:
            _, status, usage = os.wait4(proc.pid, 0)
            elapsed = time.perf_counter() - start
            proc.returncode = os.waitstatus_to_exitcode(status)
        log.seek(0)
        lines = log.read().splitlines()
    if proc.returncode or not json.loads(lines[0])["success"]:
        raise RuntimeError(lines)
    values = {"wall_ms": round(1000 * elapsed, 3), "cpu_ms": round(1000 * (usage.ru_utime + usage.ru_stime), 3),
              "peak_KiB": usage.ru_maxrss}
    if profile:
        values["stages_name_peak_before_KiB_peak_after_KiB_elapsed_ms"] = json.loads(lines[1])
    return values


def check_samples(data, count):
    from io import BytesIO
    import numpy as np

    with np.load(BytesIO(data), allow_pickle=False) as samples:
        for role in ("candidate", "reference"):
            d, p = samples[role + "_distances"], samples[role + "_points"]
            if (d.shape, p.shape, d.dtype, p.dtype) != ((count,), (count, 3), np.float64, np.float64):
                raise ValueError("unexpected sample shape or dtype")
            np.testing.assert_allclose(d, .125, atol=1e-14, rtol=0)
        np.testing.assert_array_equal(samples["reference_covered"], np.zeros(count, dtype=bool))


def compare(root, repos, n, count, search, pairs):
    config, mesh = fixture(root, n, count)
    hashes = {p: sha(p.read_bytes()) for p in (config, mesh)}
    profiles, trials = {}, []
    artifacts = None

    def trial(name, number, profile=False):
        nonlocal artifacts
        output = root / f"{name}-{number}"
        metrics = run(repos[name], config, output, search, profile)
        content = [(output / item).read_bytes() for item in ("report.json", "distances.npz")]
        if artifacts is None:
            artifacts = content
        if artifacts != content or any(sha(p.read_bytes()) != hashes[p] for p in hashes):
            raise ValueError("artifact bytes or source changed")
        return metrics

    for name in repos:
        profiles[name] = trial(name, "profile", True)
    for i in range(pairs):
        order = list(repos) if i % 2 == 0 else list(reversed(repos))
        trials.append({name: trial(name, i) for name in order})

    report = json.loads(artifacts[0])
    coverage = report["completeness"]
    if (report["candidate"]["sha256"] != hashes[mesh] or report["candidate"]["triangles"] != 2*n*n
            or report["artifacts"]["distances"]["sha256"] != sha(artifacts[1])
            or coverage["reference_sample_count"] != count or coverage["missing_count"] != count
            or coverage["covered_count"] != 0 or report["physical_model_accuracy_certified"]
            or report["request"] != json.loads(config.read_bytes())
            or report["reference_to_candidate"]["definition"].endswith("_bvh_v1") != (search == "bvh")):
        raise ValueError("unexpected geometry report")

    medians = {name: {key: statistics.median(t[name][key] for t in trials)
                      for key in ("peak_KiB", "wall_ms", "cpu_ms")} for name in repos}
    return {"cells_per_side": n, "faces": 2*n*n, "vertices": (n+1)**2, "search": search,
            "count_per_role": count, "source_sha256": hashes[mesh], "request_sha256": hashes[config],
            "distance_archive_sha256": sha(artifacts[1]), "byte_identical_runs": 2 + 2*pairs,
            "profiles_excluded_from_medians": profiles, "trials_in_execution_order": trials,
            "medians": medians}, artifacts[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, default=Path.cwd())
    parser.add_argument("--pairs", type=int, choices=range(2, 9), default=6)
    args = parser.parse_args()
    if sys.platform != "linux":
        parser.error("requires Linux wait4 peak RSS units")
    for variable in ("OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS", "OMP_NUM_THREADS"):
        os.environ[variable] = "1"
    repos = {"baseline": args.baseline.resolve(), "candidate": args.candidate.resolve()}
    files = [BACKEND, WORKER, "native/backend/atomic_file.py", "native/worker/camera_import.py"]
    sources = {name: {f: sha((repo / f).read_bytes()) for f in files} for name, repo in repos.items()}
    if any((sources["baseline"][f] != sources["candidate"][f]) != (f == BACKEND) for f in files):
        parser.error("expected different backends with the same worker and same helpers")
    results = []
    checks = []
    with tempfile.TemporaryDirectory() as temporary:
        for n, count, search in ((64, 32, "numpy"), (64, 1024, "bvh"),
                                 (160, 1024, "bvh"), (256, 1024, "bvh")):
            root = Path(temporary) / f"{search}-{n}"
            root.mkdir()
            case, data = compare(root, repos, n, count, search, args.pairs)
            results.append(case)
            checks.append((data, count))
    # Delay importing NumPy in the parent until every child RSS has been collected.
    for data, count in checks:
        check_samples(data, count)
    print(json.dumps({"system": platform.system(), "arch": platform.machine(), "python": platform.python_version(),
                      "numpy": version("numpy"), "plyfile": version("plyfile"), "pairs_per_case": args.pairs,
                      "source_files_sha256": sources, "cases": results}, indent=2))


if __name__ == "__main__":
    main()
