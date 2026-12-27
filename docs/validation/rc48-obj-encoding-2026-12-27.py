"""Exercise RC48 OBJ collection and mesh publication with a synthetic generator."""
import contextlib
import hashlib
import io
import json
from pathlib import Path
import runpy
import sys
import tempfile
from unittest.mock import patch
import zipfile

from PIL import Image
from plyfile import PlyData

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend.tests.test_texture_collection import hashes
from native.worker import mesh_generation
from native.worker.test_mesh_material_preview import read_ply

# Reuse the earlier CPU fixture's generator stand-in. Both the geometry
# converter and the guard in mesh_generation.run are production functions.
Generated = runpy.run_path(str(Path(__file__).with_name("rc42-material-mapping-2026-12-27.py")))["Generated"]
XYZ = [(0, 0, 0), (4, 0, 0), (4, 0, 3), (0, 0, 3), (4, 2, 0), (4, 2, 3)]
NORMALS = [(0, -1, 0), (1, 0, 0)]
UV = [(.875, .125), (.875, .875), (.125, .125), (.125, .875), (.125, .375),
      (.625, .875), (.375, .125), (.875, .375), (.625, .875), (.125, .625)]
# One-based vertex, texture and normal indices. The last two triangles
# share an edge with the front wall but use the side material and normal.
FACES = [((1, 2, 3), (3, 1, 2), 1), ((1, 3, 4), (5, 6, 4), 1),
         ((2, 5, 6), (7, 8, 9), 2), ((2, 6, 3), (7, 9, 10), 2)]
COUNTS = [(3, 4, 1), (4, 6, 2), (6, 9, 2), (6, 10, 2)]
# Hand-derived source pixels, ordered by face and corner. Origin is top left.
PIXELS = [[(0, 3), (3, 3), (3, 0)], [(0, 2), (2, 0), (0, 0)],
          [(1, 3), (3, 2), (2, 0)], [(1, 3), (2, 0), (0, 1)]]
CASES = ("flat", "positive", "negative_v", "negative_vt", "negative_vn",
         "all_negative", "mixed", "uv_only", "normals_only")


def rgb(page, x, y):
    return (30 + page * 160, 40 + x * 37, 10 + y * 43)


def records(case):
    lines = ["mtllib corner.mtl"]
    prior = [0, 0, 0]
    for i, (vertices, texcoords, normal) in enumerate(FACES):
        if case != "flat":
            if i % 2 == 0:
                lines.append("o " + ("front" if i == 0 else "side"))
            lines.extend([f"g panel_{i}", "s off" if i % 2 else "s 1"])
        counts = COUNTS[-1] if case == "flat" else COUNTS[i]
        for k, (key, rows) in enumerate((("v", XYZ), ("vt", UV), ("vn", NORMALS))):
            if (key == "vn" and case == "uv_only") or (key == "vt" and case == "normals_only"):
                continue
            for row in rows[prior[k]:counts[k]]:
                lines.append(key + " " + " ".join(map(str, row)))
        prior = counts
        if i % 2 == 0:
            lines.append("usemtl " + ("brick" if i == 0 else "stone"))
        tokens = []
        for j, (v, t) in enumerate(zip(vertices, texcoords)):
            parts = []
            for k, (key, absolute) in enumerate(zip(("v", "vt", "vn"), (v, t, normal))):
                negative = (case in ("all_negative", "uv_only", "normals_only", "negative_" + key)
                            or case == "mixed" and (i + j + k) % 2 == 1)
                parts.append(str(absolute - counts[k] - 1 if negative else absolute))
            if case == "uv_only":
                parts.pop()
            elif case == "normals_only":
                parts[1] = ""
            tokens.append("/".join(parts))
        lines.append("f " + " ".join(tokens))
    return lines


def fixture(root, case):
    model = root / "source"
    source = root / "generated/output/refined_mesh/source"
    source.mkdir(parents=True)
    cloud = model / "point_cloud/iteration_7/point_cloud.ply"
    cloud.parent.mkdir(parents=True)
    names = "x y z f_dc_0 f_dc_1 f_dc_2 opacity scale_0 scale_1 scale_2 rot_0 rot_1 rot_2 rot_3".split()
    cloud.write_text("ply\nformat ascii 1.0\nelement vertex 1\n" +
                     "".join(f"property float {n}\n" for n in names) +
                     "end_header\n0 0 0 0 0 0 1 -1 -1 -1 1 0 0 0\n", encoding="ascii")
    (model / "cfg_args").write_text("Namespace(source_path='')", encoding="ascii")
    for page in (0, 1):
        image = Image.new("RGB", (4, 4))
        image.putdata([rgb(page, x, y) for y in range(4) for x in range(4)])
        image.save(source / f"tile{page}.png")
    # Library order differs from order of use.
    (source / "corner.mtl").write_text(
        "newmtl stone\nKd 1 1 1\nmap_Kd tile1.png\nnewmtl brick\nKd 1 1 1\nmap_Kd tile0.png\n",
        encoding="ascii")
    (source / "corner.obj").write_text("\n".join(records(case)) + "\n", encoding="ascii")
    return model, source


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def check_bundle(files, source, case):
    obj = Path(files["obj"])
    lines = obj.read_text(encoding="utf-8").splitlines()
    assert lines[0] == "mtllib " + Path(files["mtl"]).name
    assert lines[1:] == (source / "corner.obj").read_text(encoding="ascii").splitlines()[1:]
    with zipfile.ZipFile(files["zip"]) as z:
        expected = [obj, Path(files["mtl"]), *map(Path, files["pngs"])]
        assert sorted(z.namelist()) == sorted(p.name for p in expected)
        for p in expected:
            assert z.read(p.name) == p.read_bytes()
    normal_rows, checked, face = [], 0, 0
    for row in lines:
        if row.startswith("vn "):
            normal_rows.append(tuple(map(float, row.split()[1:])))
        if row.startswith("f "):
            for token in row.split()[1:]:
                fields = token.split("/")
                if case == "uv_only":
                    assert len(fields) == 2
                    continue
                index = int(fields[2])
                assert normal_rows[index - 1 if index > 0 else index] == NORMALS[face // 2]
                checked += 1
            face += 1
    assert face == 4 and checked == (0 if case == "uv_only" else 12)
    return checked


def check_preview(preview, indices):
    header, points, faces = read_ply(preview["ply"])
    assert "comment TextureFile atlas.png" in header
    assert not any(k.endswith((" nx", " ny", " nz")) for k in header)
    assert points == XYZ and [face[0] for face in faces] == indices
    assert preview["materials"] == preview["texturePages"] == 2
    corners = 0
    with Image.open(preview["atlas"]) as raw:
        atlas = raw.convert("RGB")
        for i, (_, uv) in enumerate(faces):
            for j, (x, y) in enumerate(PIXELS[i]):
                ax = uv[j * 2] * atlas.width - .5
                ay = (1 - uv[j * 2 + 1]) * atlas.height - .5
                assert max(abs(ax - round(ax)), abs(ay - round(ay))) < 1e-5
                assert atlas.getpixel((round(ax), round(ay))) == rgb(i // 2, x, y)
                corners += 1
    assert corners == 12
    return corners


def check(root, case):
    model, source = fixture(root, case)
    before = hashes(model), hashes(source)
    backend = Generated("3dgs")
    backend.generated, backend.source = root / "generated", model
    config = dict(mode="sugar", modelDirectory=str(model), outputRoot=str(root / "out"), runName="panel", iteration=7)
    events = []
    with patch("sys.stdin", io.StringIO()), contextlib.redirect_stdout(io.StringIO()):
        code = mesh_generation.run(config, backend, lambda *e: events.append(e))
    record = json.loads((root / "out/panel/result.json").read_bytes())
    assert (hashes(model), hashes(source)) == before
    files = backend.files
    normals = check_bundle(files, source, case)
    assert record["geometry"] == dict(vertices=6, faces=4) and "coordinateStorageWarning" not in record
    assert record["meshPath"] == files["mesh"]
    mesh = PlyData.read(files["mesh"], mmap=False)
    assert mesh["vertex"].data.dtype.names == ("x", "y", "z")
    assert mesh["vertex"].data.tolist() == XYZ
    indices = [tuple(v - 1 for v in corners) for corners, _, _ in FACES]
    assert [tuple(row) for row in mesh["face"]["vertex_indices"]] == indices
    stages = [event[1] for event in events]
    assert stages.index("mesh_validation") < stages.index("mesh_ready") < stages.index("texture_preview")
    result = dict(sourceOBJ=sha(source / "corner.obj"), geometryPLY=sha(record["meshPath"]),
                  normalsInCollectedOBJ=normals, state=record["state"], stage=record["stage"])
    if case == "normals_only":
        assert code == 1 and record["state"] == "failed" and record["stage"] == "texture_preview"
        assert "vertex and UV index" in record["error"]
        assert record["completedStages"] == ["mesh", "texture"] and "materialPreview" not in record
        assert all(stage not in stages for stage in ("texture_ready", "done"))
        return dict(result, reason=record["error"])
    assert code == 0 and record["state"] == "done", record.get("error")
    assert stages.index("texture_preview") < stages.index("texture_ready") < stages.index("done")
    preview = record["materialPreview"]
    assert events[-1][3]["previewPath"] == preview["ply"]
    return dict(result, corners=check_preview(preview, indices), previewPLY=sha(preview["ply"]),
                atlasPNG=sha(preview["atlas"]))


def main():
    results = {}
    for case in CASES:
        with tempfile.TemporaryDirectory() as tmp:
            results[case] = check(Path(tmp).resolve(), case)
    assert len({r["sourceOBJ"] for r in results.values()}) == len(CASES)
    assert len({r["geometryPLY"] for r in results.values()}) == 1
    for artifact in ("previewPLY", "atlasPNG"):
        assert len({r[artifact] for r in results.values() if artifact in r}) == 1
    print(json.dumps(results, sort_keys=True, indent=2))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    main()
