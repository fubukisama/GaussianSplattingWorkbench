"""RC137 offline inspection A/B. From a fresh private working directory.
Use the same trusted interpreter for all phases. No trainer or runtime rendering.
"""
import hashlib
import json
import math
import os
from pathlib import Path
import pstats
import statistics
import subprocess
import sys
import time

HERE = Path.cwd().resolve()
BASE = HERE / "source"
ALT = HERE / "candidate"
FIX = HERE / "fixtures"
OUT = HERE / "logs"
INIT = "native/backend/initialization.py"
WORKER = "native/worker/initialization.py"
# count, training views (plus 1 test), backend, resolution, depth distribution
CASES = {
    "small": (4096, 5, "2dgs", 1, "mixed"),
    "medium": (65537, 17, "3dgs", 2, "mixed"),
    "large": (262147, 32, "2dgs", 1, "mixed"),
    "front": (131071, 13, "3dgs", 4, "front"),
    "rear": (131071, 13, "2dgs", 1, "rear"),
}
BOUNDS = {"mixed": [[-1.8, -.9, -.5], [1.8, .9, 3.25]],
          "front": [[-.1, -.1, 3.], [.1, .1, 4.]],
          "rear": [[-.1, -.1, -4.], [.1, .1, -3.]]}
ROUNDS = 6
for var in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ[var] = "1"
os.environ.pop("PYTHONPATH", None)
os.environ.pop("PYTHONHOME", None)
os.environ["PYTHONNOUSERSITE"] = "1"
os.environ["PYTHONDONTWRITEBYTECODE"] = "1"


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def snapshot(root):
    return {str(p.relative_to(root)): digest(p) for p in sorted(root.rglob("*")) if p.is_file()}


def write(path, data):
    with path.open("x", encoding="utf-8") as f:
        json.dump(data, f, sort_keys=True, indent=2, ensure_ascii=False, allow_nan=False)
        f.write("\n")


def make():
    sys.path.insert(0, str(BASE))
    import numpy as np
    from PIL import Image, __version__ as pillow
    from native.backend import camera_dataset as cd
    for name, (n, count, backend, res, mode) in CASES.items():
        folder = FIX / name
        folder.mkdir()
        views = []
        for j in range(count + 1):
            angle = (j % 7 - 3) * .064
            c, s = math.cos(angle), math.sin(angle)
            x, z = (j % 11 - 5) * .13, (j % 5 - 2) * .08
            pose = [[c, 0., s, x], [0., 1., 0., .075], [-s, 0., c, z], [0., 0., 0., 1.]]
            file = f"視点 {j}.png"
            Image.new("RGB", (64, 48), (j, 90, 120)).save(folder / file)
            views.append({"view_id": f"V{j:02}", "image_path": file, "split": "test" if j == 1 else "train",
                "K": [[40., 0., 30.25], [0., 39., 25.5], [0., 0., 1.]],
                "pixel_coordinates": "pixel_border", "c2w_opencv": pose})
        dataset = {"schema": cd.SCHEMA, "source": {"kind": "synthetic"}, "pose_policy": "locked",
                   "scale": {"status": "arbitrary"}, "views": views}
        manifest = folder / cd.MANIFEST_NAME
        cd.write_camera_dataset(dataset, manifest)
        dataset = cd.load_camera_dataset(folder)
        cd.write_camera_dataset(dataset, manifest)
        request = {"schema": "gsw.initialization_request/1", "input_data_identity": dataset["data_identity"],
                   "backend": backend, "resolution": res, "initialization": {"kind": "random", "count": n,
                   "seed": 1977, "frame": "source", "priors": [], "bounds": BOUNDS[mode]}}
        write(FIX / (name + ".json"), request)
    write(OUT / "initial.json", {"python": sys.version.split()[0], "numpy": np.__version__, "pillow": pillow,
                                "source": digest(BASE / INIT), "worker": digest(BASE / WORKER),
                                "fixtures": snapshot(FIX), "cases": CASES, "rounds": ROUNDS})


def command(root, name, path, profile=None):
    req = FIX / (name + ".json")
    identity = json.loads(req.read_bytes())["input_data_identity"]
    return [sys.executable, "-B", *(["-m", "cProfile", "-o", str(profile)] if profile else []),
            str(root / WORKER), "--operation", "inspect", "--dataset", str(FIX / name),
            "--request", str(req), "--expected-identity", identity, "--report", str(path)]


def run(root, name, tag, profile=None):
    out = OUT / f"{tag}-{name}.json"
    cmd = command(root, name, out, profile)
    with (OUT / f"{tag}-{name}.log").open("xb+") as log:
        started = time.perf_counter_ns()
        proc = subprocess.Popen(cmd, cwd=root, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        _, status, usage = os.wait4(proc.pid, 0)
        elapsed = (time.perf_counter_ns() - started) / 1e6
        proc.returncode = os.waitstatus_to_exitcode(status)
        log.seek(0)
        response = log.read()
    assert proc.returncode == 0 and json.loads(response)["success"], response[:600]
    report = json.loads(out.read_bytes())
    assert report["input_data_identity"] == cmd[-3] and report["point_count"] == CASES[name][0]
    rows = report["coverage"]["per_view"]
    assert [r["view_id"] for r in rows] == [f"V{j:02}" for j in range(CASES[name][1] + 1) if j != 1]
    assert report["clipping"]["minimum_positive_view_z"] == .2
    assert all(r["initial_points"] >= r["positive_depth"] >= r["forward_past_backend_near"]
               >= r["inside_image"] >= 0 for r in rows)
    reference = OUT / f"base-{name}.json"
    if reference != out:
        assert reference.read_bytes() == out.read_bytes(), (tag, name)
    return {"wall_ms": round(elapsed, 3), "cpu_ms": round((usage.ru_utime + usage.ru_stime) * 1000, 3),
            "peak_kib": usage.ru_maxrss, "exit": proc.returncode, "report_sha256": digest(out),
            "point_sha256": report["point_sha256"], "status": report["status"],
            "union": report["coverage"]["any_training_view"]}


def baseline():
    results = {}
    for name in CASES:
        results[name] = run(BASE, name, "base")
        print(name, results[name], flush=True)
    write(OUT / "baseline.json", results)


def profile(root, tag):
    stats = {}
    for name in ("medium", "large"):
        p = OUT / f"profile-{tag}-{name}.pstats"
        run(root, name, "profile-" + tag, p)
        data = pstats.Stats(str(p))
        stats[name] = {"total_ms": round(data.total_tt*1000, 3)}
        for (file, line, func), (cc, nc, tt, ct, callers) in data.stats.items():
            if func in ("_coverage", "inspect_initialization", "training_normalization",
                        "resolve_initialization_points", "admit_locked_dataset", "_publish_json"):
                stats[name][func] = dict(calls=nc, self_ms=round(tt*1000, 3), cumulative_ms=round(ct*1000, 3))
        print(name, stats[name], flush=True)
    write(OUT / f"profile-{tag}.json", stats)


def paired():
    # Warm each implementation separately. No profile or unit test in timings.
    warm = {name: [run(root, name, f"warm-{root.name}") for root in (BASE, ALT)] for name in CASES}
    write(OUT / "warm.json", warm)
    samples = {name: [] for name in CASES}
    for i in range(ROUNDS):
        for j, name in enumerate(CASES):
            pair = {}
            order = (BASE, ALT) if (i+j) % 2 == 0 else (ALT, BASE)
            for root in order:
                result = run(root, name, f"round{i}-{root.name}")
                pair[root.name] = {k: result[k] for k in ("wall_ms", "cpu_ms", "peak_kib", "exit")}
            samples[name].append({"order": [r.name for r in order], **pair})
            print(i, name, pair, flush=True)
    write(OUT / "paired.json", samples)
    for name, rows in samples.items():
        for k in ("wall_ms", "cpu_ms", "peak_kib"):
            medians = [statistics.median(r[ver][k] for r in rows) for ver in ("source", "candidate")]
            wins = sum(r["candidate"][k] < r["source"][k] for r in rows)
            print(name, k, medians, round(100*(medians[1]/medians[0]-1), 2), wins)
    write(OUT / "candidate-source.json", {"sha256": digest(ALT / INIT), "worker": digest(ALT / WORKER)})


if __name__ == "__main__":
    assert __debug__ and sys.platform.startswith("linux")
    if sys.argv[1:] == ["baseline"]:
        make()
        baseline()
        profile(BASE, "base")
    elif sys.argv[1:] == ["compare"]:
        profile(ALT, "candidate")
        paired()
    else:
        sys.exit("expected baseline or compare")
    assert snapshot(FIX) == json.loads((OUT / "initial.json").read_bytes())["fixtures"]
