"""Run with a trusted RC106 adapter and a never-used directory. No real model inputs."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import numpy as np

SIZES = (16384, 65536)
SEED = 20261228
ORDER = ((0, 1, 2), (2, 1, 0), (1, 2, 0), (0, 2, 1))
FIELDS = ("x y z f_dc_0 f_dc_1 f_dc_2 opacity scale_0 scale_1 scale_2 rot_0 rot_1 rot_2 rot_3".split()
          + [f"f_rest_{i}" for i in range(45)])
TIMES = [s + "_" + k + "_ms" for s in ("export", "pack", "import", "load_packed") for k in ("wall", "cpu")]


def sha(f):
    with f.open("rb") as fobj:
        return hashlib.file_digest(fobj, "sha256").hexdigest()


def save(path, data):
    with path.open("x") as f:
        json.dump(data, f, indent=2, allow_nan=False)
        f.write("\n")


def fixture(path, n):
    rng = np.random.Generator(np.random.PCG64(SEED + n))
    side = int(n**0.5)
    y, x = np.divmod(np.arange(n), side)
    a = np.empty((n, 59), dtype="<f4")
    a[:, 0:2] = (np.column_stack((x, y)) - side/2 + rng.uniform(-.25, .25, (n, 2))) * .08
    a[:, 2] = .04*a[:, 0] - .13*a[:, 1] + (x >= side//2) * 2.25 + rng.normal(0, .01, n)
    a[:, 3:6] = rng.uniform(-1.4, 1.4, (n, 3))
    a[:, 6] = rng.uniform(-5.5, 5.5, n)
    a[:, 7:10] = rng.uniform(-6, -2, (n, 3))
    q = rng.normal(size=(n, 4))
    a[:, 10:14] = q / np.linalg.norm(q, axis=1, keepdims=True)
    sh = rng.normal(size=(n, 3, 15))
    sh[:, :, :3] *= .19
    sh[:, :, 3:] *= .09
    a[:, 14:] = sh.clip(-.75, .75).reshape(n, 45)
    header = ("ply\nformat binary_little_endian 1.0\n" + f"element vertex {n}\n"
              + "".join(f"property float {name}\n" for name in FIELDS) + "end_header\n")
    with path.open("xb") as out:
        out.write(header.encode("ascii"))
        out.write(a.tobytes())


def run(exe, root):
    root.mkdir()
    frozen = dict(sizes=SIZES, seed_plus_count=SEED, rng="PCG64", numpy=np.__version__,
                  degree=3, source={}, adapter=sha(exe), order=[],
                  metrics="mean, linear p95, max absolute component errors on all xyz, log-scale, DC, SH1, SH2-3, "
                          "opacity logit, alpha probability, and sign-invariant quaternion angles in degrees",
                  timing=TIMES, repeats=4, trimming=False)
    for n in SIZES:
        d = root / str(n)
        d.mkdir()
        src = d / "source.ply"
        fixture(src, n)
        frozen["source"][str(n)] = dict(bytes=src.stat().st_size, sha256=sha(src))
    for i, qualities in enumerate(ORDER):
        for n in (SIZES if i % 2 == 0 else SIZES[::-1]):
            for q in qualities:
                for v in ((3, 4) if (i+q) % 2 == 0 else (4, 3)):
                    frozen["order"].append([i+1, n, q, v])
    save(root/"plan.json", frozen)
    print("frozen", sha(root/"plan.json"), frozen["source"], flush=True)
    with (root/"trials.jsonl").open("x") as log:
        for i, n, q, v in frozen["order"]:
            d = root / str(n)
            assert sha(d/"source.ply") == frozen["source"][str(n)]["sha256"]
            row = dict(pair=i, count=n, quality=q, version=v)
            with tempfile.TemporaryDirectory(dir=d) as tmp:
                cwd = Path(tmp)
                (cwd/"case").write_bytes(b"RC106\n")
                p = subprocess.run([exe, str(v), str(q)], cwd=cwd, capture_output=True, timeout=60)
                assert p.returncode == 0, (row, p.returncode, p.stderr[-240:])
                [line] = [line for line in p.stdout.splitlines() if line.startswith(b"RC106 ")]
                row.update(zip(TIMES, map(float, line.split()[1:]), strict=True))
                for key, name in (("spz", "packet.spz"), ("ply", "work.ply")):
                    f = cwd / name
                    h = sha(f)
                    stored = d / (h + "." + key)
                    row[key + "_sha256"], row[key + "_bytes"] = h, f.stat().st_size
                    if stored.exists():
                        assert sha(stored) == h
                    else:
                        f.rename(stored)
            assert sha(d/"source.ply") == frozen["source"][str(n)]["sha256"]
            print(json.dumps(row, allow_nan=False), file=log, flush=True)
            if q == ORDER[i-1][-1] and v == (4 if (i+q) % 2 == 0 else 3):
                print("complete", i, n, flush=True)
    assert sha(exe) == frozen["adapter"]


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 3:
        raise SystemExit("Run without -O. Arguments are TRUSTED_ADAPTER and NEW_DIRECTORY.")
    run(Path(sys.argv[1]).resolve(strict=True), Path(sys.argv[2]).absolute())
