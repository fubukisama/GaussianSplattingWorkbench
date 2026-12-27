"""Compare the two PLY workflows on an inclined, textured surface and its point cloud.

Pass the project root containing the two public CLI entry points and their test fixtures.
Uses synthetic data in temporary directories. Requires NumPy, Pillow and plyfile.
"""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys

import numpy as np
from PIL import Image
from plyfile import PlyData, PlyElement

if __name__ == "__main__":
    if len(sys.argv) != 2 or not __debug__:
        raise SystemExit("Usage: python3 -B rc37-mesh-export-check-2026-12-27.py PROJECT_ROOT")
    sys.path.insert(0, str(Path(sys.argv[1]).resolve()))

from native.backend import camera_scale_export
from native.backend.tests.test_model_scale_version import ModelScaleVersionTests
from native.backend.tests.test_recorded_ply_export import RecordedPlyExportTests


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read(path):
    return json.loads(path.read_bytes())


def frame(element):
    return np.stack([np.column_stack([element[name] for name in fields])
                     for fields in (("nx", "ny", "nz"), ("tangent_x", "tangent_y", "tangent_z"),
                                    ("bitangent_x", "bitangent_y", "bitangent_z"))], axis=1)


def check(rep, factor, ascii_ply):
    mesh = rep == "mesh"
    t = ModelScaleVersionTests()
    r = RecordedPlyExportTests()
    try:
        t.setUp()
        r.setUp()
        _, _, contract = r.point_fixture()
        source = t.root / "incline.ply"
        positions = np.array([[1, 2, 3], [3, 2, 3], [1, 5, 7], [3, 5, 7]])
        reference = np.array([[6, 22, 36], [6, 26, 36], [0, 22, 44], [0, 26, 44]])
        dirs = [(k + a, "f8") for k in ("n", "tangent_", "bitangent_") for a in "xyz"]
        vertex = np.zeros(4, dtype=[(k, "f8") for k in "xyz"] + dirs +
                          [(k, "u1") for k in ("red", "green", "blue")] + [("label", "u4")])
        for k, values in zip("xyz", positions.T):
            vertex[k] = factor * values
        vertex["red"], vertex["green"], vertex["blue"] = [1, 2, 3, 4], [251, 13, 72, 0], [7, 11, 27, 31]
        vertex["label"] = [4000000003, 4, 2, 3000000001]
        faces = np.zeros(2, dtype=[("vertex_indices", "O"), ("texcoord", "O"), ("texture_index", "u1"),
                                  ("material_index", "u2")] + dirs)
        faces["vertex_indices"][0] = np.array([0, 1, 2], dtype="u2")
        faces["vertex_indices"][1] = np.array([2, 1, 3], dtype="u2")
        faces["texcoord"][0] = np.array([0, 0, 1, 0, 0, 1], dtype="f4")
        faces["texcoord"][1] = np.array([.25, .75, .5, .25, 1, 1], dtype="f4")
        faces["texture_index"], faces["material_index"] = [1, 0], [320, 500]
        for data in (vertex, faces):
            data["ny"], data["nz"] = -.8, .6
            data["tangent_x"], data["bitangent_y"], data["bitangent_z"] = 1., .6, .8
        elements, comments, assets = [PlyElement.describe(vertex, "vertex")], [], []
        if mesh:
            elements.append(PlyElement.describe(faces, "face", len_types={"vertex_indices": "u1", "texcoord": "u2"},
                                                val_types={"vertex_indices": "u2", "texcoord": "f4"}))
            for i, color in enumerate(((31, 1, 4), (0, 20, 254))):
                p = t.root / ("swatch" + str(i) + ".png")
                Image.new("RGB", (2, 2), color).save(p)
                comments.append("TextureFile " + p.name)
                assets.append(p)
        ply = PlyData(elements, comments=comments, text=ascii_ply, byte_order=">")
        if ascii_ply:
            ply.write(source)
        else:
            # Pack mixed list/scalar records independently of the library's scalar writer.
            with source.open("wb") as stream:
                stream.write((ply.header + "\n").encode("ascii"))
                stream.write(vertex.astype(vertex.dtype.newbyteorder(">")).tobytes())
                if mesh:
                    for row in faces:
                        stream.write(struct.pack(">B3HH6fBH9d", 3, *row["vertex_indices"], 6, *row["texcoord"],
                                                 row["texture_index"], row["material_index"], *(row[k] for k, _ in dirs)))
        check_source = PlyData.read(source, mmap=False)
        for kind, data in (("vertex", vertex), ("face", faces)) if mesh else (("vertex", vertex),):
            for k in data.dtype.names:
                for actual, expected_value in zip(check_source[kind][k], data[k]):
                    np.testing.assert_array_equal(actual, expected_value)
        side = source.with_suffix(".camera-scale.json")
        contract["ply_sha256"] = digest(source)
        contract["scale"].update(source_unit="m" if factor == 1 else "cm", meters_per_unit=1. / factor)
        contract["transforms"]["source_to_canonical"]["s"] = 1. / factor
        contract["transforms"]["canonical_to_training"].update(s=factor, R=np.eye(3).tolist(), t=[0, 0, 0])
        side.write_text(json.dumps(contract), encoding="utf-8")
        sources = [source, side, *assets]
        originals = list(map(digest, sources))
        expected = np.array([[.8, 0, .6], [0, 1, 0], [-.6, 0, .8]])

        def inspect(path, multiplier=1):
            result = PlyData.read(path, mmap=False)
            xyz = np.column_stack([result["vertex"][k] for k in "xyz"]) / multiplier
            np.testing.assert_allclose(xyz, reference, rtol=0, atol=1.e-12)
            for name in ("red", "green", "blue", "label"):
                np.testing.assert_array_equal(result["vertex"][name], vertex[name])
            if mesh:
                face = result["face"]
                assert len(face.data) == len(faces)
                for j, name in enumerate(("vertex_indices", "texcoord")):
                    prop = face.properties[j]
                    assert (prop.len_dtype, prop.val_dtype) == (("u1", "u2"), ("u2", "f4"))[j]
                    for before, after in zip(faces[name], face[name]):
                        np.testing.assert_array_equal(before, after)
                for name in ("texture_index", "material_index"):
                    np.testing.assert_array_equal(face[name], faces[name])
                linked = [path.parent / c.split(" ", 1)[1] for c in result.comments if c.startswith("TextureFile ")]
                assert list(map(digest, linked)) == originals[2:]
                a, b, c = np.array([xyz[indices] for indices in face["vertex_indices"]]).transpose(1, 0, 2)
                normals = np.cross(b - a, c - a)
                np.testing.assert_allclose(normals / np.linalg.norm(normals, axis=1)[:, None], frame(face)[:, 0],
                                           rtol=0., atol=1.e-12)
            directions = np.concatenate([frame(result[e]) for e in (("vertex", "face") if mesh else ("vertex",))])
            np.testing.assert_allclose(directions[:, 0], np.tile(expected[0], (len(directions), 1)), rtol=0, atol=1.e-12)
            assert read(path.with_suffix(".camera-scale.json"))["ply_sha256"] == digest(path)
            return dict(max_error=float(np.max(abs(directions - expected))),
                        normal_dot_tangent=float(np.max(abs((directions[:, 0] * directions[:, 1]).sum(axis=1)))),
                        tangent=directions[0, 1].tolist(), bitangent=directions[0, 2].tolist())

        code, response, log = t.cli("inspect", source)
        assert code == 0, log
        identity = response["inputDataIdentity"]
        request = t.alignment_request(identity)
        for row in request["constraints"]:
            row["source_xyz"] = [factor * x for x in row["source_xyz"]]
        version = t.root / "scaled"
        code, response, log = t.cli("create-version", source, identity, version, request=request)
        assert code == 0, log
        model = inspect(Path(response["modelPath"]))
        assert digest(version / "source/original.ply") == originals[0]
        assert digest(version / "source/original.camera-scale.json") == originals[1]
        assert [digest(version / "source" / p.name) for p in assets] == originals[2:]
        scene = t.root / "edit.json"
        scene.write_text(json.dumps({"schema": "gsw.scene_transform/1", "frame": "training", "unit": "training",
            "transform": {"s": 2, "R": [[0, -1, 0], [1, 0, 0], [0, 0, 1]],
                          "t": [factor * i for i in (10, 20, 30)]}}), encoding="utf-8")
        previous, records = source, []
        for i, (mode, unit) in enumerate((("metric", "m"), ("metric", "cm"), ("preserve", "cm"), ("metric", "m"))):
            out = t.root / ("step" + str(i) + ".ply")
            cmd = [sys.executable, "-B", "-m", "native.backend.camera_scale_export", "--input", str(previous),
                   "--output", str(out), "--coordinates", mode, "--unit", unit, "--representation", rep]
            if i == 0:
                cmd.extend(["--scene-transform", str(scene)])
            done = subprocess.run(cmd, capture_output=True, cwd=str(t.repository), timeout=30)
            assert done.returncode == 0, (done.stdout, done.stderr)
            report = read(out.with_suffix(".camera-scale.json"))
            assert report["canonical_scene_transform"]["s"] == 2 and report["scene_scale_multiplier"] == 2
            assert ("scene_transform" in report) == (i == 0)
            assert report["input_sha256"] == digest(previous) and report["output_unit"] == unit
            assert camera_scale_export.inspect_coordinate_metadata(out)["current_unit"] == unit
            record = inspect(out, 1 if unit == "m" else 100)
            assert record["max_error"] < 1.e-12
            records.append(record)
            previous = out
        assert list(map(digest, sources)) == originals
        print(json.dumps({"representation": rep, "factor": factor, "ascii": ascii_ply, "model": model,
                          "recorded_max_error": max(row["max_error"] for row in records),
                          "scene_hops": len(records), "sources": originals}), flush=True)
        return model["max_error"] < 1.e-12 and model["normal_dot_tangent"] < 1.e-12
    finally:
        t.doCleanups()
        r.doCleanups()


if __name__ == "__main__":
    passed = [check(rep, factor, text) for rep in ("mesh", "point_cloud")
              for factor in (1, 100) for text in (True, False)]
    print(f"Model directions: {sum(passed)}/{len(passed)}", file=sys.stderr)
    raise SystemExit(0 if all(passed) else 1)
