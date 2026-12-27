"""Check generated SuGaR material data with a CPU-only stand-in for mesh generation."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch
import zipfile

from PIL import Image
from plyfile import PlyData

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from native.backend import compute
from native.backend.tests.test_texture_collection import hashes
from native.worker import mesh_generation
from native.worker.test_mesh_generation import Backend
from native.worker.test_mesh_material_preview import read_ply

# Source OBJ uses the red page twice and a second name for that same image.
# Green is declared first in the MTL. PNG row zero is at the top.
OBJ = """mtllib sample.mtl
v 0 0 0
v 1 0 0
v 0 1 0
v 0 0 1
v 2 2 2
vt .25 .25
vt .75 .25
vt .25 .75
vt .75 .75
vt .125 .25
vt .875 .25
vt .625 .75
usemtl 赤
f 1/1 2/2 3/3
usemtl green
f 2/5 4/6 3/7
usemtl 赤
f -5/-4 -3/-5 -2/-6
usemtl red_again
f 1/2 4/1 2/3
"""
MTL = """newmtl green
Kd 1 1 1
map_Kd b/page.png
newmtl red_again
map_Kd a/page.png
newmtl 赤
map_Kd a/page.png
"""
# Zero-based indices and local image pixels, derived by hand from the OBJ above.
FACES = [(0, 1, 2), (1, 3, 2), (0, 2, 3), (0, 3, 1)]
PIXELS = [("a", [(0, 1), (1, 1), (0, 0)]), ("b", [(0, 1), (3, 1), (2, 0)]),
          ("a", [(1, 0), (0, 0), (1, 1)]), ("a", [(1, 1), (0, 1), (0, 0)])]
WIDTH = {"a": 2, "b": 4}


def pixel(page, x, y):
    return (160 if page == "a" else 20, 20 if page == "a" else 160, 10*y + x, 255)


def fixture(root, case):
    model = root / "source"
    cloud = model / "point_cloud/iteration_7/point_cloud.ply"
    cloud.parent.mkdir(parents=True)
    names = "x y z f_dc_0 f_dc_1 f_dc_2 opacity scale_0 scale_1 scale_2 rot_0 rot_1 rot_2 rot_3".split()
    cloud.write_text("ply\nformat ascii 1.0\nelement vertex 1\n" +
                     "".join(f"property float {n}\n" for n in names) +
                     "end_header\n0 0 0 0 0 0 1 -1 -1 -1 1 0 0 0\n", encoding="ascii")
    (model / "cfg_args").write_text("Namespace(source_path='')", encoding="ascii")
    source = root / "generated/output/refined_mesh/source"
    for page, width in WIDTH.items():
        directory = source / page
        directory.mkdir(parents=True)
        image = Image.new("RGB", (width, 2))
        for x in range(width):
            for y in range(2):
                image.putpixel((x, y), pixel(page, x, y)[:3])
        image.save(directory / "page.png")
    obj = OBJ.replace("f 2/5", {"tab": "f\t2/5", "indent": "  f 2/5",
                               "aligned": "f  \t2/5"}.get(case, "f 2/5"))
    if case == "vertex":
        # Equivalent positive indices keep the old shortened PLY indices in range.
        obj = obj.replace("v 1 0 0", "v\t1 0 0").replace("f -5/-4 -3/-5 -2/-6", "f 1/4 3/3 4/2")
    if case == "no_uv":
        obj = obj.replace("f 2/5 4/6 3/7", "f 2 4 3")
    mtl = MTL.replace("map_Kd b/page.png\n", "") if case == "no_map" else MTL
    (source / "sample.mtl").write_text(mtl, encoding="utf-8")
    (source / "sample.obj").write_text(obj, encoding="utf-8")
    return model, source


class Generated(Backend):
    """Use actual PLY admission and collection. Never invoke a generator or renderer."""
    inspect_training_point_cloud = staticmethod(compute.inspect_training_point_cloud)

    def scene_backend(self, *args):
        with patch.object(compute, "OUTPUT_DIR", self.OUTPUT_DIR):
            return compute.scene_backend(*args)

    def start_mesh_export(self, scene, iteration, options):
        with patch.object(compute, "OUTPUT_DIR", self.OUTPUT_DIR), \
                patch.object(compute, "SUGAR_DIR", self.generated):
            self.files = compute.collect_sugar_mesh_outputs(scene, iteration, self.source, 0)
        self.MESH_JOBS["mesh"] = {"status": "done", "output_mesh": self.files["mesh"], "texture": self.files}
        return {"id": "mesh"}


def check_atlas(preview):
    header, vertices, faces = read_ply(preview["ply"])
    assert "comment TextureFile atlas.png" in header
    assert len(vertices) == 5 and [face[0] for face in faces] == FACES
    assert (preview["materials"], preview["texturePages"]) == (3, 2)
    with Image.open(preview["atlas"]) as atlas:
        offsets = {}
        for (_, uv), (page, local) in zip(faces, PIXELS, strict=True):
            for u, v, (x, y) in zip(uv[::2], uv[1::2], local, strict=True):
                tx, ty = u * atlas.width - .5, (1 - v) * atlas.height - .5
                ax, ay = round(tx), round(ty)
                assert max(abs(ax - tx), abs(ay - ty)) < 1.e-5
                assert atlas.getpixel((ax, ay)) == pixel(page, x, y)
                assert offsets.setdefault(page, (ax - x, ay - y)) == (ax - x, ay - y)
        for page, (ox, oy) in offsets.items():
            width = WIDTH[page]
            for x in range(-2, width + 2):
                for y in range(-2, 4):
                    assert 0 <= ox+x < atlas.width and 0 <= oy+y < atlas.height
                    assert atlas.getpixel((ox+x, oy+y)) == pixel(page, min(width-1, max(0, x)), min(1, max(0, y)))


def run(root, case):
    model, generated = fixture(root, case)
    backend = Generated("3dgs")
    backend.generated, backend.source = root / "generated", model
    before = hashes(model), hashes(generated)
    config = dict(mode="sugar", modelDirectory=str(model), outputRoot=str(root/"out"), runName="sample", iteration=7)
    events = []
    with patch("sys.stdin", io.StringIO()), contextlib.redirect_stdout(io.StringIO()):
        code = mesh_generation.run(config, backend, lambda *event: events.append(event))
    record = json.loads((root/"out/sample/result.json").read_bytes())
    assert before == (hashes(model), hashes(generated))
    files = backend.files
    assert Path(files["obj"]).is_file() and Path(files["mesh"]).is_file()
    with zipfile.ZipFile(files["zip"]) as archive:
        for name in archive.namelist():
            assert archive.read(name) == (Path(files["obj"]).parent/name).read_bytes()
    mesh = PlyData.read(files["mesh"], mmap=False)
    triangles = [tuple(map(int, face["vertex_indices"])) for face in mesh["face"].data]
    preview = record.get("materialPreview")
    print(json.dumps(dict(case=case, code=code, state=record["state"], stage=record["stage"],
                          vertices=len(mesh["vertex"].data), faces=len(triangles), preview=preview and preview["faces"])))
    if case in ("tab", "indent", "vertex") and (len(mesh["vertex"].data) != 5 or triangles != FACES):
        return (code == 1 and record["stage"] == "mesh_validation" and record["state"] == "failed"
                and record["completedStages"] == [] and "meshPath" not in record and preview is None
                and "SuGaR OBJ" in record["error"] and not any(e[1] in ("mesh_ready", "texture_ready", "done") for e in events))
    assert triangles == FACES and len(mesh["vertex"].data) == 5
    if case in ("no_uv", "no_map"):
        reason = "vertex and UV index" if case == "no_uv" else "missing its diffuse texture"
        assert code == 1 and record["state"] == "failed" and reason in record["error"]
        assert record["completedStages"] == ["mesh", "texture"] and preview is None
        assert Path(record["meshPath"]).is_file() and not any(e[1] in ("texture_ready", "done") for e in events)
    else:
        assert code == 0 and record["state"] == "done" and events[-1][3]["previewPath"] == preview["ply"]
        assert Path(files["pngs"][0]).read_bytes() == (generated/"b/page.png").read_bytes()
        assert Path(files["pngs"][1]).read_bytes() == (generated/"a/page.png").read_bytes()
        check_atlas(preview)
    return True


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    failures = []
    for test in ("ordinary", "aligned", "tab", "indent", "vertex", "no_uv", "no_map"):
        with tempfile.TemporaryDirectory() as directory:
            if not run(Path(directory).resolve(), test):
                failures.append(test)
    print(json.dumps({"cases": 7, "failures": failures}))
    sys.exit(int(bool(failures)))
