"""Run the native recorded-project probe against generated models only."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

import numpy as np
from plyfile import PlyData

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend import camera_scale_export as export
from native.backend.tests.test_camera_scale_export import CameraScaleExportTests


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fixture(d, kind, label):
    # Use the existing synthetic contract helper and its bound-camera test convention.
    helper = CameraScaleExportTests()
    helper.root = d / ("seed-" + label)
    helper.root.mkdir()
    rot = None if label == "A" else [[0., -1., 0.], [1., 0., 0.], [0., 0., 1.]]
    src, _, contract = helper.fixture(kind, rotation=rot, sh=True)
    contract["views"] = [{
        "view_id": "view-" + label, "split": "train", "width": 640, "height": 480,
        "training_size": [320, 240], "image_path": "synthetic.png",
        "K": [[500., 0., 200.], [0., 600., 150.], [0., 0., 1.]],
        "training_K": [[250., 0., 100.], [0., 300., 75.], [0., 0., 1.]],
        "training_c2w_opencv": [[1., 0., 0., 2.], [0., 1., 0., 3.],
                                [0., 0., 1., 4.], [0., 0., 0., 1.]],
        "projection_model": "PINHOLE", "pixel_coordinates": "pixel_border",
    }]
    contract["clipping"] = {"znear": .2, "zfar": 50., "frame": "training"}
    sidecar = src.with_suffix(".camera-scale.json")
    sidecar.write_text(json.dumps(contract), encoding="utf-8")
    pins = [sha(src), sha(sidecar)]
    native = d / label / "sample.ply"
    native.parent.mkdir()
    export.export_recorded_ply(src, native, mode="training", representation="gaussian")
    assert [sha(src), sha(sidecar)] == pins
    assert "gsw_coordinate_frame training" in PlyData.read(native).comments
    assert export.inspect_coordinate_metadata(native)["training_contract"] == contract
    return native


def cases(d, a, b):
    legacy = json.dumps([{"img_name": "unrelated", "width": 1200, "height": 600,
                          "position": [91, 92, 93], "rotation": np.eye(3).tolist()}])
    for name in ("training3", "training2", "source", "canonical", "legacy",
                 "missingScale", "missingCamera", "swappedScale", "swappedCamera", "changedCamera"):
        case = d / "cases" / name
        case.mkdir(parents=True)
        (case / "cameras.json").write_text(legacy, encoding="utf-8")
        src = case / "sample.ply"
        if name == "legacy":
            shutil.copyfile(d / "seed-A" / "training.ply", src)
        elif name in ("source", "canonical"):
            full = d / ("complete-" + name) / "sample.ply"
            full.parent.mkdir()
            export.export_recorded_ply(a, full, mode=name)
            shutil.copyfile(full, src)
        else:
            shutil.copyfile(b if name == "training2" else a, src)
            if name.startswith("training"):
                continue
            for role, suffix in (("Scale", ".camera-scale.json"), ("Camera", ".cameras.json")):
                if name != "missing" + role:
                    origin = b if name == "swapped" + role else a
                    shutil.copyfile(origin.with_suffix(suffix), src.with_suffix(suffix))
            if name == "changedCamera":
                with src.with_suffix(".cameras.json").open("ab") as f:
                    f.write(b"\n")


def run(probe, d):
    a = fixture(d, "3dgs", "A")
    b = fixture(d, "2dgs", "B")
    cases(d, a, b)
    before = {p: sha(p) for p in d.rglob("*") if p.is_file()}
    r = subprocess.run([str(probe), str(d), sys.executable, str(ROOT)], cwd=ROOT,
                       capture_output=True, timeout=90, text=True, encoding="utf-8")
    print(r.stdout, end="", flush=True)
    if r.stderr:
        print(r.stderr, file=sys.stderr)
    assert all(sha(p) == h for p, h in before.items())
    assert r.returncode == 0 and r.stdout.endswith("roundtrip OK\n"), r.returncode
    observations = json.loads(r.stdout.splitlines()[0])
    assert sha(d / "linked.gsw.json") and not list((d / "export").glob(".gsw-*"))
    for pkg in (d / "project.gsw", d / "moved/copy.gsw"):
        with zipfile.ZipFile(pkg) as archive:
            for suffix in (".ply", ".cameras.json", ".camera-scale.json"):
                members = [archive.read(n) for n in archive.namelist() if n.endswith("/sample" + suffix)]
                assert sorted(members) == sorted(p.with_suffix(suffix).read_bytes() for p in (a, b))
    outputs = {}
    for label, position, camera, dims in (("A", [10, 0, 20], [0, 10, 30], 3),
                                           ("B", [10, -5, 17.5], [15, -10, 22.5], 2)):
        src = d / label / "sample.ply"
        info = export.inspect_coordinate_metadata(src)
        for extra in ("", "-again"):
            out = d / "export" / (label + extra + ".ply")
            record = export.inspect_coordinate_metadata(out)
            assert record["training_contract"] == info["training_contract"]
            assert record["current_frame"] == "source" and record["current_unit"] == "cm"
            view = json.loads(out.with_suffix(".cameras.json").read_bytes())["views"][0]
            assert view["view_id"] == "view-" + label
            assert view["K"] == info["training_contract"]["views"][0]["training_K"]
            np.testing.assert_allclose(np.array(view["c2w_opencv"])[:3, 3], camera, atol=1e-9, rtol=0)
            data = PlyData.read(out)["vertex"].data
            np.testing.assert_allclose([data[c][0] for c in "xyz"], position, atol=1e-9, rtol=0)
            assert sum(s.startswith("scale_") for s in data.dtype.names) == dims
            for i in range(dims):
                np.testing.assert_allclose(data["scale_" + str(i)][0], -2 - i + np.log(10 if label == "A" else 5),
                                           atol=1e-6, rtol=0)
            assert data["opacity"][0] == np.float32(.7)
            outputs[out.name] = sha(out)
    print(json.dumps({"unchanged_inputs": len(before), "outputs": outputs,
                      "input_hashes": {p.relative_to(d).as_posix(): h for p, h in before.items()
                                       if p.parent in (a.parent, b.parent)}}, sort_keys=True))
    status = json.loads(r.stdout.splitlines()[1])
    failed = [] if status == {"orphanSave": False, "lastSaveIntact": True} else ["orphanSave"]
    for case, v in observations.items():
        unmarked = case == "legacy"
        if not (v["cameras"] == int(unmarked) and v["cameraError"] != unmarked and
                v["packed"] == unmarked and v["plainBake"] == unmarked and
                not v["verified"] and v["recordedRefused"]):
            failed.append(case)
    assert not failed, failed


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit("Use a non-optimized Python interpreter and supply the native probe")
    with tempfile.TemporaryDirectory(prefix="gsw-recorded-") as directory:
        run(Path(sys.argv[1]).resolve(strict=True), Path(directory).resolve())
