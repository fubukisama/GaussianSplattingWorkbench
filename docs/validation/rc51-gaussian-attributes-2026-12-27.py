# SPDX-License-Identifier: MIT
"""Check recorded 2DGS and 3DGS export with a cropped row and interleaved PLY properties."""
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CODES = {"uint": "I", "uchar": "B", "float": "f", "double": "d"}
IDENTITY = [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
HALF_TURN = [[-1, 0, 0], [0, -1, 0], [0, 0, 1]]
WXYZ = [(1, 0, 0, 0), (0, 1, 0, 0), (.5, .5, .5, .5)]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def sample(i, axes):
    values = dict(x=1+i, y=2-i, z=3+i, opacity=-2+i, alpha=31+57*i,
                  red=11+i, green=237-i, blue=22*i, label=4000000001+i)
    for j in range(3):
        values[f"f_dc_{j}"] = (i-j)/4
    for j in range(axes):
        values[f"scale_{j}"] = -(1+i+j)/2
    for j, value in enumerate(WXYZ[i]):
        values[f"rot_{j}"] = value
    # 3 channels x 8 degree-one and degree-two terms, all distinct per row.
    for j in range(24):
        values[f"f_rest_{j}"] = (1+24*i+j)/128
    return values


def fixture(path, axes, wide):
    rows = [sample(i, axes) for i in range(3)]
    names = list(rows[0])
    # Interleave channel blocks with metadata. Neither lexical nor numerical order.
    names = names[::2] + names[1::2][::-1]
    types = {name: ("double" if wide else "float") for name in names}
    types.update(label="uint", alpha="uchar", red="uchar", green="uchar", blue="uchar")
    order = "big" if wide else "little"
    header = ["ply", f"format binary_{order}_endian 1.0", "element vertex 3"]
    header += [f"property {types[k]} {k}" for k in names]
    layout = (">" if wide else "<") + "".join(CODES[types[k]] for k in names)
    path.write_bytes(("\n".join(header) + "\nend_header\n").encode("ascii")
                     + b"".join(struct.pack(layout, *(row[k] for k in names)) for row in rows))
    scale = dict(status="source_declared", source_unit="cm", meters_per_unit=.01,
                 canonical_unit="m", evidence=[dict(kind="source_declaration")])
    transforms = dict(source_to_canonical=dict(s=.01, R=IDENTITY, t=[0, 0, 0], input_frame="source",
                                                output_frame="canonical", applied=True),
                      canonical_to_training=dict(s=20, R=HALF_TURN, t=[0, 0, 0], input_frame="canonical",
                                                 output_frame="training", applied=True))
    metadata = dict(schema="gsw.training_camera_contract/1", backend=f"{axes}dgs", pose_policy="locked",
                    scale=scale, transforms=transforms, ply_sha256=digest(path))
    metadata["input_data_identity"] = hashlib.sha256(json.dumps(metadata, sort_keys=True).encode()).hexdigest()
    path.with_suffix(".camera-scale.json").write_text(json.dumps(metadata), encoding="utf-8")
    return rows, types, metadata


def read_output(path, types):
    head, payload = path.read_bytes().split(b"end_header\n", 1)
    lines = head.decode("ascii").splitlines()
    assert "format binary_little_endian 1.0" in lines and "element vertex 2" in lines
    output = dict(types, x="double", y="double", z="double")
    assert [s for s in lines if s.startswith("property ")] == [f"property {v} {k}" for k, v in output.items()]
    fmt = "<" + "".join(CODES[k] for k in output.values())
    assert len(payload) == 2 * struct.calcsize(fmt)
    return [dict(zip(output, row)) for row in struct.iter_unpack(fmt, payload)]


def check(folder, axes, wide):
    source = folder / "input.ply"
    crop = folder / "crop.json"
    crop.write_text("[1]", encoding="utf-8")
    rows, types, metadata = fixture(source, axes, wide)
    files = [source, source.with_suffix(".camera-scale.json"), crop]
    original = [digest(p) for p in files]
    worst = 0.
    for first in (True, False):
        mode = "source" if first else "training"
        output = folder / (mode + ".ply")
        args = [sys.executable, "-B", "-m", "native.backend.camera_scale_export",
                "--input", str(source), "--output", str(output), "--coordinates", mode,
                "--representation", "auto" if first else "gaussian"]
        if first:
            args.extend(["--deleted-indices", str(crop), "--deleted-vertex-count", "3"])
        run = subprocess.run(args, cwd=ROOT, capture_output=True, timeout=30)
        assert run.returncode == 0, (run.stdout, run.stderr)
        report = json.loads(run.stdout)
        assert report["input_sha256"] == digest(source) and report["output_sha256"] == digest(output)
        assert report["input_metadata_sha256"] == digest(source.with_suffix(".camera-scale.json"))
        assert report["input_data_identity"] == metadata["input_data_identity"]
        assert report["output_frame"] == mode and report["output_unit"] == ("cm" if first else "training")
        assert report["gaussian_dimensions"] == axes and report["sh_rotation"]["degree"] == 2
        assert report["representation"] == ("2dgs_surfel_gaussian" if axes == 2 else "3dgs_gaussian")
        assert report["deleted_vertices"] == int(first) and report["vertex_count"] == 2
        for index, result in zip((0, 2), read_output(output, types)):
            expected = rows[index].copy()
            if first:
                for key, factor in zip("xyz", (-5, -5, 5)):
                    expected[key] *= factor
                for j in range(axes):
                    expected[f"scale_{j}"] += math.log(5)
                # A half turn around Z changes the sign of exactly the odd-m real SH.
                for j in range(0, 24, 2):
                    expected[f"f_rest_{j}"] *= -1
            w, x, y, z = WXYZ[index]
            target = (-z, -y, x, w) if first else WXYZ[index]
            quat = [result[f"rot_{j}"] for j in range(4)]
            assert min(math.dist(perm, quat) for perm in (target, [-v for v in target])) < 1e-7
            for key, value in expected.items():
                if key.startswith("rot_"):
                    continue
                if key.startswith(("scale_", "f_rest_")):
                    error = abs(result[key]-value)
                    worst = max(worst, error)
                    assert error <= (2e-13 if wide else 3e-7), (key, error)
                else:
                    assert result[key] == value, (key, result[key], value)
        assert original == [digest(p) for p in files]
        files.extend([output, output.with_suffix(".camera-scale.json")])
        original.extend(digest(p) for p in files[-2:])
        source = output
    print(axes, "double BE" if wide else "float LE", "max_abs_log_scale_or_sh", worst)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Enable Python assertions")
    for dimensions in (2, 3):
        for double in (False, True):
            with tempfile.TemporaryDirectory() as name:
                check(Path(name).resolve(), dimensions, double)
