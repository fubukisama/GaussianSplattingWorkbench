"""Linux synthetic CLI comparison, from a fresh directory with baseline/ and candidate/."""
import hashlib
import json
import math
import os
from pathlib import Path
import tempfile
import statistics
import subprocess
import sys
import time

HERE = Path.cwd().resolve()
BASE = HERE / "baseline"
ALT = HERE / "candidate"
FIX = HERE / "fixtures"
OUT = HERE / "logs"
INIT = "native/backend/initialization.py"
SCRIPT = "scripts/check_training_initialization.py"
# count, training views (plus 1 test), backend, resolution, depth distribution
CASES = {
    "small": (4096, 5, "2dgs", 1, "mixed"),
    "medium": (65537, 17, "3dgs", 2, "mixed"),
    "large": (262147, 32, "2dgs", 1, "mixed"),
    "fail2": (131071, 13, "3dgs", 4, "mixed"),
    "rear": (65537, 9, "2dgs", 1, "rear"),
}
BOUNDS = {"mixed": [[-1.8, -.9, -.5], [1.8, .9, 3.25]],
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
            if name == "fail2" and j == 3:
                x = 9.
            if name == "fail2" and j == 4:
                z = 6.
            pose = [[c, 0., s, x], [0., 1., 0., .075], [-s, 0., c, z], [0., 0., 0., 1.]]
            file = f"視点 {j}.png"
            Image.new("RGB", (64, 48), (j, 90, 120)).save(folder / file)
            views.append({"view_id": f"V{j:02}", "image_path": file, "split": "test" if j == 1 else "train",
                "K": [[40., 0., 30.25], [0., 39., 25.5], [0., 0., 1.]],
                "pixel_coordinates": "pixel_border", "c2w_opencv": pose})
        dataset = {"schema": cd.SCHEMA, "source": {"kind": "synthetic"}, "pose_policy": "locked",
                   "scale": {"status": "arbitrary"}, "views": views}
        dataset["initialization"] = {"kind":"random", "seed":1977, "frame":"source",
                                     "count":n, "bounds":BOUNDS[mode], "priors":[]}
        if name == "fail2":
            dataset["transforms"] = {"canonical_to_training": {"mode":"explicit", "s":1.,
                                     "R":np.eye(3).tolist(), "t":[0.,0.,0.]}}
        manifest = folder / cd.MANIFEST_NAME
        cd.write_camera_dataset(dataset, manifest)
        dataset = cd.load_camera_dataset(folder)
        cd.write_camera_dataset(dataset, manifest)
    write(OUT/"initial.json", {"python":sys.version.split()[0], "numpy":np.__version__, "pillow":pillow,
          "source":digest(BASE / INIT), "unchanged":digest(ALT / INIT), "fixtures":snapshot(FIX),
          "old":digest(BASE / SCRIPT), "new":digest(ALT / SCRIPT),
          "helper":digest(ALT/"scripts/initialization_projection.py"), "cases":CASES, "rounds":ROUNDS})


def command(root, name, fast):
    data = json.loads((FIX/name/"camera_dataset.json").read_bytes())
    return [sys.executable, "-I", "-B", str(root/SCRIPT), "--dataset", str(FIX/name),
            "--expected-identity", data["data_identity"], "--backend", CASES[name][2],
            "--resolution", str(CASES[name][3]), "--language", "zh_CN",
            *(["--fast-diagnostic"] if fast else [])]


def run(root, name, fast, tag):
    cmd = command(root, name, fast)
    with tempfile.TemporaryFile() as log:
        started = time.perf_counter_ns()
        proc = subprocess.Popen(cmd, cwd=root, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        _, status, usage = os.wait4(proc.pid, 0)
        elapsed = (time.perf_counter_ns()-started) / 1e6
        proc.returncode = os.waitstatus_to_exitcode(status)
        log.seek(0)
        response = log.read()
    assert proc.returncode == (2 if name in ("rear","fail2") else 0), response[:600]
    with (OUT/f"{tag}-{name}.stdout").open("xb") as stream:
        stream.write(response)
    result = json.loads(response)
    assert not result["training_verified"] and result["geometry_only"]
    assert result["training_views"] == CASES[name][1] and result["point_count"] == CASES[name][0]
    if name=="fail2":
        assert result["rejected_count"]==2, result
    if name=="rear":
        assert result["rejected_count"]==CASES[name][1] and result["any_training_view"]==0
    if fast:
        checks = result.pop("fast_diagnostic")
        assert checks["full_reference_views"] + checks["witness_reference_views"] == CASES[name][1]
    if tag != "old":
        ref = (OUT/f"old-{name}.stdout").read_bytes()
        assert result == json.loads(ref), (name, tag, result)
        if not fast:
            assert response == ref
        elif tag != "fast":
            assert response == (OUT/f"fast-{name}.stdout").read_bytes()
    return {"wall_ms": round(elapsed,3), "cpu_ms":round((usage.ru_utime+usage.ru_stime)*1000,3),
            "peak_kib":usage.ru_maxrss,"exit":proc.returncode}


def compare():
    before = snapshot(FIX)
    assert json.loads((OUT/"initial.json").read_bytes())["fixtures"] == before
    warm, samples = {}, {name:[] for name in CASES}
    for name in CASES:
        warm[name] = [run(BASE,name,False,"old"), run(ALT,name,False,"default"), run(ALT,name,True,"fast")]
        print(name, warm[name], flush=True)
    write(OUT/"warm.json",warm)
    for i in range(ROUNDS):
        for j,name in enumerate(CASES):
            order = (BASE,ALT) if (i+j)%2 == 0 else (ALT,BASE)
            pair = {v.name:run(v,name,v==ALT,f"{i}-{v.name}") for v in order}
            samples[name].append({"order":[r.name for r in order],**pair})
            print(i,name,pair,flush=True)
    assert snapshot(FIX) == before
    write(OUT/"paired.json",samples)
    stats = {}
    for name,rows in samples.items():
        stats[name]={}
        for key in ("wall_ms","cpu_ms","peak_kib"):
            a,b = [[row[v][key] for row in rows] for v in ("baseline","candidate")]
            medians = [statistics.median(x) for x in (a,b)]
            result = {"median":medians, "min_max":[[min(x),max(x)] for x in (a,b)],
                      "wins":sum(y<x for x,y in zip(a,b)), "delta_pct":round(100*(medians[1]/medians[0]-1),3)}
            stats[name][key] = result
            print(name,key,result)
    write(OUT/"summary.json",stats)


if __name__ == "__main__":
    assert __debug__ and sys.platform.startswith("linux")
    if sys.argv[1:]==["setup"]:
        make()
    elif sys.argv[1:]==["compare"]:
        compare()
    else:
        sys.exit("choose setup or compare")
