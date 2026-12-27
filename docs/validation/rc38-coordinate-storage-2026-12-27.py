"""Small CPU check of existing XYZ storage paths. No solver, GUI or rendering.

Pass an existing project root. Inputs and outputs are synthetic temporary files.
The large values have no assumed CRS, datum or relation to a real location.
"""
from decimal import Decimal
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

import numpy as np
from PIL import Image
from plyfile import PlyData, PlyElement

if __name__ == "__main__":
    if len(sys.argv) != 2 or not __debug__:
        raise SystemExit("Usage: python3 -B rc38-coordinate-storage-2026-12-27.py PROJECT_ROOT")
    ROOT = Path(sys.argv[1]).resolve()
    sys.path.insert(0, str(ROOT))

from native.backend import camera_scale_export, compute
from native.worker import mesh_generation, mesh_material_preview


ORIGIN = (2000000, -4500000, 25)
MM = ((0, 0, 0), (1, 0, 0), (0, 3, 0), (10, 10, 0))
I = np.eye(3).tolist()


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def positions(factor, local):
    return [[(Decimal(0 if local else base) + Decimal(delta) / 1000) * factor
             for base, delta in zip(ORIGIN, offsets)] for offsets in MM]


def xyz(path):
    vertices = PlyData.read(path, mmap=False)["vertex"].data
    return np.column_stack([vertices[axis] for axis in "xyz"])


def errors(values, target, factor):
    return float(max(abs(Decimal.from_float(float(a)) - b) * 1000 / factor
                     for row, goal in zip(values, target) for a, b in zip(row, goal)))


def spacing(values, factor):
    return [float((float(values[i][j]) - float(values[0][j])) * 1000 / factor)
            for i, j in ((1, 0), (2, 1), (3, 0))]


def vertices(path):
    return [[float(v) for v in row.split()[1:4]] for row in path.read_text().splitlines() if row.startswith("v ")]


def mesh_case(work, factor, local):
    target = positions(factor, local)
    src, dest = work / "asset", work / "bundle"
    src.mkdir()
    obj = src / "source.obj"
    obj.write_text("mtllib source.mtl\n" + "".join("v " + " ".join(map(str, row)) + "\n" for row in target)
                   + "vt 0 0\nvt 1 0\nvt 0 1\nvt 1 1\nusemtl tile\nf 1/1 2/2 3/3\nf 3/3 2/2 4/4\n")
    (src / "source.mtl").write_text("newmtl tile\nKd 1 1 1\nmap_Kd tile.png\n")
    Image.new("RGB", (2, 2), (3, 17, 92)).save(src / "tile.png")
    before = {file.name: sha(file) for file in src.iterdir()}
    paths = {key: dest / ("copy." + key) for key in ("obj", "mtl", "png", "zip", "glb")}
    paths["dir"] = dest
    compute.collect_textured_obj_bundle(obj, src, paths)
    assert vertices(obj) == vertices(paths["obj"])
    with zipfile.ZipFile(paths["zip"]) as saved:
        assert saved.read(paths["obj"].name) == paths["obj"].read_bytes()
    geometry = compute.obj_to_ascii_ply(paths["obj"], dest / "geometry.ply")
    mesh_generation.validate_mesh(geometry)
    header, body = geometry.read_text().split("end_header\n")
    assert all("property float " + k in header for k in "xyz")
    text = [[float(v) for v in line.split()] for line in body.splitlines()[:len(target)]]
    payload = xyz(geometry)
    assert payload.dtype.itemsize == 4
    np.testing.assert_array_equal(payload, np.array(text, dtype="f4"))
    material = mesh_material_preview.prepare_material_preview(paths, dest / "preview", dest)
    preview = Path(material["ply"])
    mesh_generation.validate_mesh(preview, textured=True)
    direct = xyz(preview)
    assert direct.dtype.itemsize == 8
    np.testing.assert_array_equal(direct, np.array(vertices(obj)))
    # Exercise only the existing PLY-to-OBJ writer, not an external texturer.
    obj2 = dest / "from_preview.obj"
    compute.write_colmap_textured_ply_as_obj(preview, "tile.png", obj2, "source.mtl")
    assert vertices(obj2) == text
    assert before == {file.name: sha(file) for file in src.iterdir()}
    assert errors(direct, target, factor) < 1.e-6
    if local:
        assert errors(payload, target, factor) < 1.e-5
    else:
        assert spacing(text, factor)[:2] == [0., 0.]
        assert abs(spacing(text, factor)[2] - 10.) < 1.e-6
        assert spacing(payload, factor) == [0., 0., 0.]
    return {"mesh_text_mm": spacing(text, factor), "float_ply_mm": spacing(payload, factor),
            "mesh_double_mm": spacing(direct, factor), "max_double_error_mm": errors(direct, target, factor)}


def recorded_case(work, factor, local, kind):
    target = positions(factor, local)
    points = np.zeros(len(target), dtype=[(axis, kind) for axis in "xyz"] + [("label", "u2")])
    for i, k in enumerate("xyz"):
        points[k] = [float(row[i]) for row in target]
    points["label"] = [1, 7, 101, 65535]
    src = work / (kind + ".ply")
    PlyData([PlyElement.describe(points, "vertex")], byte_order="<").write(src)
    unit = "m" if factor == 1 else "cm"
    t = [-x for x in ORIGIN] if local else [0, 0, 0]
    chain = {"source_to_canonical": {"s": 1. / factor, "R": I, "t": t,
                "input_frame": "source", "output_frame": "canonical", "applied": True},
             "canonical_to_training": {"s": factor, "R": I, "t": [0, 0, 0],
                "input_frame": "canonical", "output_frame": "training", "applied": True}}
    meta = src.with_suffix(".camera-scale.json")
    contract = {"schema": "gsw.training_camera_contract/1", "backend": "3dgs", "pose_policy": "locked",
                "input_data_identity": hashlib.sha256(b"synthetic storage probe").hexdigest(),
                "scale": {"status": "source_declared", "source_unit": unit, "meters_per_unit": 1. / factor,
                          "canonical_unit": "m", "evidence": [{"kind": "source_declaration"}]},
                "transforms": chain, "ply_sha256": sha(src)}
    meta.write_text(json.dumps(contract), encoding="utf-8")
    before = sha(src), sha(meta)
    training = xyz(src)
    previous = src
    for mode in ("source", "training"):
        out = work / (kind + "-" + mode + ".ply")
        command = [sys.executable, "-B", "-m", "native.backend.camera_scale_export", "--input", str(previous),
                   "--output", str(out), "--coordinates", mode, "--representation", "point_cloud"]
        run = subprocess.run(command, cwd=ROOT, capture_output=True, timeout=30)
        assert run.returncode == 0, (run.stdout, run.stderr)
        record = json.loads(out.with_suffix(".camera-scale.json").read_bytes())
        assert record["transforms"] == chain and record["training_contract"] == contract
        assert record["input_sha256"] == sha(previous) and record["output_sha256"] == sha(out)
        assert camera_scale_export.inspect_coordinate_metadata(out)["model_sha256"] == sha(out)
        result = xyz(out)
        assert result.dtype.itemsize == 8
        np.testing.assert_array_equal(PlyData.read(out, mmap=False)["vertex"]["label"], points["label"])
        if mode == "source":
            absolute = result
            assert record["current_unit"] == unit
            np.testing.assert_array_equal(absolute, training.astype("f8") - np.array(t) * factor)
        else:
            assert np.max(abs(result - training)) * 1000 / factor < 1.e-6
        previous = out
    assert (sha(src), sha(meta)) == before
    error = errors(absolute, positions(factor, False), factor)
    if not local and kind == "f4":
        assert spacing(absolute, factor) == [0., 0., 0.]
    else:
        assert error < 1.e-6
    return {"restored_mm": spacing(absolute, factor), "max_abs_error_mm": error,
            "return_error_mm": float(np.max(abs(result - training)) * 1000 / factor)}


if __name__ == "__main__":
    for f in (1, 100):
        for relative in (False, True):
            with tempfile.TemporaryDirectory(prefix="gsw-xyz-") as subdir:
                folder = Path(subdir).resolve()
                print(json.dumps({"factor": f, "local": relative, **mesh_case(folder, f, relative),
                                  **{dt: recorded_case(folder, f, relative, dt) for dt in ("f4", "f8")}}), flush=True)
