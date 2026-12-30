"""Read RC35 managed camera files and check the five synthetic RC36 views.

Run without -O. Pass an existing RC35 root followed by the RC36 root.
Requires NumPy and Pillow. This invokes the import CLI and CPU preparation only.
"""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image


def hashes(root):
    return {p.relative_to(root): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in root.rglob("*") if p.is_file()}


def fixture(root, kind):
    root.mkdir()
    if kind == "gsw":
        for split in ("train", "val", "test"):
            Image.new("RGB", (12, 8), (12, 30, 40)).save(root / (split + ".png"))
            frame = {"file_path": split, "transform_matrix": np.eye(4).tolist()}
            (root / ("transforms_" + split + ".json")).write_text(
                json.dumps({"camera_angle_x": .7, "frames": [frame]}), encoding="utf-8")
        view = {"image_path": "train.png", "width": 12, "height": 8,
                "K": [[8, 0, 2.5], [0, 12, 1.5], [0, 0, 1]], "pixel_coordinates": "opencv_integer",
                "w2c_opencv": [[0, -1, 0, 4], [1, 0, 0, -2], [0, 0, 1, -6], [0, 0, 0, 1]]}
        selected = root / "transforms_calibrated.json"
        selected.write_text(json.dumps({"schema": "gsw.camera_dataset/1", "views": [view]}), encoding="utf-8")
        return selected, [3, 3, 10]
    (root / "images").mkdir()
    model = root / "sparse/0"
    model.mkdir(parents=True)
    cams, poses = bytearray(), bytearray()
    if kind == "bin":
        cams.extend(struct.pack("<Q", 2))
        poses.extend(struct.pack("<Q", 2))
    for i, (w, h, fx, fy, cx, cy) in enumerate(((12, 8, 8, 12, 3, 2), (9, 13, 12, 8, 2, 3)), 1):
        name = str(i) + ".png"
        Image.new("RGB", (w, h), (i, 30, 40)).save(root / "images" / name)
        if kind == "bin":
            cams.extend(struct.pack("<iiQQ4d", i, 1, w, h, fx, fy, cx, cy))
            poses.extend(struct.pack("<i7di", i, .5, .5, .5, .5, -6, -2, -4, i))
            poses.extend(name.encode("ascii") + b"\0" + struct.pack("<Q", 0))
        else:
            cams.extend(f"{i} PINHOLE {w} {h} {fx} {fy} {cx} {cy}\n".encode("ascii"))
            poses.extend(f"{i} .5 .5 .5 .5 -6 -2 -4 {i} {name}\n\n".encode("ascii"))
    (model / ("cameras." + kind)).write_bytes(cams)
    (model / ("images." + kind)).write_bytes(poses)
    return model / ("images.bin" if kind == "bin" else "cameras.txt"), [3, 8, 7]


def check(repo, base, selected, point, kind, legacy):
    from native.backend import camera_dataset as camera
    from native.worker import canonical_training as training

    base.mkdir()
    mode = "generic_json" if legacy and kind == "gsw" else "auto"
    bounds = [[x + delta for x in point] for delta in (-.1, .1)]
    job = {"task": "import", "repositoryRoot": str(repo), "projectRoot": str(base),
           "datasetRoot": str(base / "datasets"), "scene": "capture",
           "cameraInput": {"adapter": mode, "posePolicy": "locked", "sourcePath": str(selected),
                           "initialization": {"kind": "random", "count": 8, "seed": 7,
                                              "frame": "source", "bounds": bounds}}}
    config = base / "job.json"
    config.write_text(json.dumps(job), encoding="utf-8")
    result = subprocess.run([sys.executable, "-B", str(repo / "native/worker/gsw_worker.py"),
                             "--task", "import", "--config", str(config)], input=b"", cwd=base,
                            capture_output=True, timeout=30, env=dict(os.environ, PYTHONPATH=str(repo)))
    assert result.returncode == 0, (result.stdout, result.stderr)
    managed = base / "datasets/capture"
    saved = hashes(managed)
    raw = camera.load_camera_dataset(managed)
    assert len(raw["views"]) == (1 if kind == "gsw" else 2)
    prepared = training.prepare_training_dataset(managed, base / "prepared", resolution=7)
    files = hashes(base / "prepared")
    data = training.load_prepared_training_dataset(prepared["manifestPath"], managed)
    assert data["input_data_identity"] == raw["data_identity"]
    assert files == hashes(base / "prepared") and saved == hashes(managed)
    assert len(data["initial_points"]) == 8 and len(data["views"]) == len(raw["views"])
    normalization = data["transforms"]["canonical_to_training"]
    world = training.transform_points(normalization, [point])[0]
    errors, views = [], {}
    for view in data["views"]:
        assert camera.project_points(view, [point]) == [[5., 5., 4.]]
        width = view["width"]
        size, pixel = {12: ([7, 5], [29/12, 21/8]), 9: ([7, 10], [61/18, 87/26])}[width]
        assert view["training_size"] == size and width not in views
        pose = np.asarray(view["training_c2w_opencv"])
        local = pose[:3, :3].T @ (world - pose[:3, 3])
        projection = training.pinhole_projection(view["training_K"], *size, .2, data["clipping"]["zfar"])
        clip = np.asarray(projection) @ np.append(local, 1.)
        actual = ((clip[:2] / clip[3] + 1) * size - 1) / 2
        np.testing.assert_allclose(actual, pixel, rtol=0, atol=1.e-12)
        errors.append(float(np.max(np.abs(actual - pixel))))
        views[width] = (view["K"], view["c2w_opencv"], view["training_K"], view["training_c2w_opencv"])
    return views, max(errors), raw["data_identity"]


def main(previous, current):
    sys.path.insert(0, str(current))
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp).resolve()
        views, results = {}, []
        for kind in ("gsw", "txt", "bin"):
            source = root / kind
            selected, point = fixture(source, kind)
            original = hashes(source)
            old = check(previous, root / ("old-" + kind), selected, point, kind, True)
            assert hashes(source) == original
            new = check(current, root / ("new-" + kind), selected, point, kind, False)
            assert hashes(source) == original and new == old
            views[kind] = new[0]
            results.append({"format": kind, "views": len(new[0]), "max_abs_error_px": new[1]})
        assert views["txt"] == views["bin"]
        print(json.dumps({"old_files_match": True, "sources_unchanged": True, "results": results}))


if __name__ == "__main__":
    if len(sys.argv) != 3 or not __debug__:
        raise SystemExit("Usage: python3 -B rc36-camera-probe-2026-12-27.py RC35_DIR RC36_DIR")
    main(*(Path(arg).resolve() for arg in sys.argv[1:]))
