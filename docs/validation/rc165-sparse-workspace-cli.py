"""Exercise only the two QCoreApplication commands in a fresh synthetic workspace."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory


def point_file(valid):
    header = (b"ply\nformat binary_little_endian 1.0\nelement vertex 12\n"
              b"property float x\nproperty float y\nproperty float z\n"
              b"property uchar red\nproperty uchar green\nproperty uchar blue\n"
              b"property uchar gsw_point_intensity_code\nproperty ushort sensor_slot\nend_header\n")
    rows = []
    for i in range(12):
        x = {2: -.75, 8: -.875, 10: .25, 11: .5}.get(i, -.5)
        y = -float((1 if i == 4 else i) % 5) / 8
        rows.append(struct.pack("<fffBBBBH", x if i in valid else float("nan"), y, .25,
                                10+i, 150-i, 17+i, 0 if i == 4 else 100+i, 500+i))
    return header + b"".join(rows)


def splats(axes):
    props = ["x", "y", "z", "f_dc_0", "f_dc_1", "f_dc_2", "opacity"]
    props += [f"scale_{i}" for i in range(axes)] + [f"rot_{i}" for i in range(4)]
    header = ("ply\nformat binary_little_endian 1.0\nelement vertex 2\n" +
              "".join(f"property float {name}\n" for name in props) + "end_header\n")
    return header.encode("ascii") + b"".join(
        struct.pack(f"<{len(props)}f", x, .125, .25, 0, 0, 0, 0, *([-1]*axes), 1, 0, 0, 0)
        for x in (-.5, .75))


def digest(data):
    return hashlib.sha256(data).hexdigest()


def check(binary, root):
    inputs = {"sparse.ply": point_file({1, 2, 4, 8, 10, 11}), "invalid.ply": point_file(set()),
              "finite.ply": point_file(range(12)), "2DGS.ply": splats(2), "3DGS.ply": splats(3)}
    for name, contents in inputs.items():
        with (root / name).open("xb") as f:
            f.write(contents)
    evidence = []

    def run(case, command, name, expected, *args):
        proc = subprocess.run([binary, command, root / name, *args], capture_output=True,
                              cwd=root, timeout=30, check=False)
        assert proc.returncode == expected, (case, proc.returncode, proc.stdout, proc.stderr)
        assert all((root / key).read_bytes() == value for key, value in inputs.items())
        reply = json.loads(proc.stderr if expected == 2 else proc.stdout)
        if command == "--rebuild-point-cache":
            assert reply["status"] == {0: "rebuilt", 1: "failed", 3: "cancelled"}[expected]
            if not expected:
                assert reply["points"] == 6 and Path(reply["source"]) == root / name
            elif expected == 1:
                assert reply["error"]
                if name.endswith("GS.ply"):
                    assert reply["error"] == "point_cache_refresh_requires_plain_points"
        else:
            assert reply["ok"] == (expected == 0)
            if expected == 2:
                assert reply["error"]
        evidence.append([case, proc.returncode])
        return reply

    def snapshot(directory):
        return {p.name: digest(p.read_bytes()) for p in directory.iterdir() if p.is_file()}

    rebuild, crop = "--rebuild-point-cache", "--crop-point-cloud"
    run("fresh", rebuild, "sparse.ply", 0)
    cache = root / ".gsw-cache"
    previous = snapshot(cache)
    assert any(k.endswith(".json") for k in previous) and any(k.endswith(".bin") for k in previous)
    flag = root / "cancel.flag"
    flag.touch(exist_ok=False)
    run("pre-cancel", rebuild, "sparse.ply", 3, "--cancel-file", flag)
    assert snapshot(cache) == previous
    run("retry", rebuild, "sparse.ply", 0)
    for name in ["invalid.ply", "2DGS.ply", "3DGS.ply"]:
        run(name, rebuild, name, 1)
    target = root / "測量 crop"
    bounds = ("--bounds", "-1,-1,-1,1,1,1")
    run("nonfinite-spatial", crop, "sparse.ply", 2, target, *bounds)
    assert not target.exists()
    for label, destination in [("full-source", target), ("retry-new", root / "new")]:
        result = run(label, crop, "finite.ply", 0, destination, *bounds)["result"]
        assert result == json.loads((destination / "crop.json").read_bytes())
        assert result["sourcePoints"] == result["keptPoints"] == 12
        assert result["sourceSha256"] == digest(inputs["finite.ply"])
        assert (destination / "crop.ply").read_bytes() == inputs["finite.ply"]
        if destination == target:
            saved = snapshot(target)
            run("existing-directory", crop, "finite.ply", 2, target, *bounds)
            assert snapshot(target) == saved
    assert snapshot(target) == saved
    return {"cases": evidence, "source_sha256": {k: digest(v) for k, v in inputs.items()}}


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with Python assertions enabled.")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("application", type=Path)
    app = parser.parse_args().application.resolve(strict=True)
    with TemporaryDirectory(prefix="rc165-") as directory:
        print(json.dumps(check(app, Path(directory).resolve()), sort_keys=True, indent=2))
