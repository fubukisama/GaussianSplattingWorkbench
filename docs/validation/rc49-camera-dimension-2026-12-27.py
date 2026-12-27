"""Mixed grids, explicitly supplied calibration and locked import. CPU only."""
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend.camera_admission import admit_locked_dataset
from native.backend.camera_dataset import SCHEMA, load_camera_dataset, project_points
from native.worker import canonical_training as ct

# Common camera center (1, -2, 0) with OpenCV axes. No holdout or metric claim.
POSE = [[1, 0, 0, 1], [0, 1, 0, -2], [0, 0, 1, 0], [0, 0, 0, 1]]
BLENDER = [[1, 0, 0, 1], [0, -1, 0, -2], [0, 0, -1, 0], [0, 0, 0, 1]]
WORLD = [[1, -2, 4], [2, -1, 4], [0, -3, 4]]
COLORS = [(220, 15, 17), (33, 190, 44), (18, 33, 208)]
# Each row contains size, manual /2 size, fx/fy, border cx/cy, and expected
# pixel-border coordinates. Values are independent of the product functions.
GRIDS = {
    "full.png": ((40, 32), (20, 16), (24, 16, 17.5, 14.5),
                 [(17.5, 14.5), (23.5, 18.5), (11.5, 10.5)]),
    "resized.png": ((30, 16), (15, 8), (18, 8, 13.125, 7.25),
                    [(13.125, 7.25), (17.625, 9.25), (8.625, 5.25)]),
    "crop.png": ((31, 23), (16, 12), (24, 16, 12.5, 11.5),
                 [(12.5, 11.5), (18.5, 15.5), (6.5, 7.5)]),
}
ERROR = "camera_image_dimensions_mismatch"


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def snapshot(root):
    return {p.relative_to(root).as_posix(): digest(p) for p in root.rglob("*") if p.is_file()}


def matrix(name, offset=0):
    fx, fy, cx, cy = GRIDS[name][2]
    return [[fx, 0, cx - offset], [0, fy, cy - offset], [0, 0, 1]]


def fixture(folder, generic, mismatch):
    folder.mkdir()
    full = Image.new("RGB", (40, 32))
    for (u, v), color in zip([(17, 14), (23, 18), (11, 10)], COLORS):
        full.paste(color, (u - 1, v - 1, u + 2, v + 2))
    full.save(folder / "full.png")
    full.resize((30, 16), Image.Resampling.NEAREST).save(folder / "resized.png")
    full.crop((5, 3, 36, 26)).save(folder / "crop.png")
    views = []
    for name, ((w, h), _, (fx, fy, cx, cy), _) in GRIDS.items():
        if generic:
            # Source integer pixel centers. Only the supplied principal point differs.
            views.append(dict(image_path=name, width=40 if mismatch and name == "crop.png" else w,
                              height=h, K=matrix(name, .5), pixel_coordinates="opencv_integer",
                              c2w_opencv=POSE))
        else:
            views.append(dict(file_path=name, w=w, h=32 if mismatch and name == "resized.png" else h,
                              fl_x=fx, fl_y=fy, cx=cx, cy=cy, pixel_coordinates="pixel_border",
                              transform_matrix=BLENDER))
    path = folder / ("camera.json" if generic else "transforms_train.json")
    body = dict(schema=SCHEMA, views=views) if generic else dict(frames=views)
    path.write_text(json.dumps(body, sort_keys=True), encoding="utf-8")
    return path


def run_import(project, selected, mismatch):
    target = project / "datasets" / "capture"
    assert not target.exists()
    init = dict(kind="random", count=8, seed=7, frame="source",
                bounds=[[.9, -2.1, 3.9], [1.1, -1.9, 4.1]])
    config = dict(task="import", repositoryRoot=str(ROOT), projectRoot=str(project),
                  datasetRoot=str(target.parent), scene="capture", overwrite=False,
                  cameraInput=dict(adapter="auto", sourcePath=str(selected), posePolicy="locked", initialization=init))
    job = project / ("first.json" if mismatch else "retry.json")
    job.write_text(json.dumps(config), encoding="utf-8")
    proc = subprocess.run([sys.executable, "-B", str(ROOT / "native/worker/gsw_worker.py"),
                           "--task", "import", "--config", str(job)], cwd=project,
                          input=b"", capture_output=True, timeout=30)
    log = (proc.stdout + proc.stderr).decode("utf-8", "replace")
    events = [json.loads(line.split("] ", 1)[1])["cameraDatasetInfo"]
              for line in log.splitlines() if line.startswith("[worker-camera-dataset] ")]
    if mismatch:
        assert proc.returncode == 1 and ERROR in log and not events and not target.exists(), log
        return
    assert proc.returncode == 0 and len(events) == 1 and target.is_dir(), log
    return target, events[0]["dataIdentity"]


def projection_checks(root, final, identity, resolution):
    # CPU preparation and re-open only. No optimizer or image renderer is run.
    receipt = ct.prepare_training_dataset(final, root / f"prep-{resolution}", resolution=resolution)
    data = ct.load_prepared_training_dataset(receipt["manifestPath"], final)
    assert data["input_data_identity"] == identity and data["pose_policy"] == "locked"
    assert data["resolution_policy"] == ("preserve" if resolution == 1 else "manual_scale")
    local = ct.transform_points(data["transforms"]["canonical_to_training"], WORLD)
    errors = []
    assert len(data["views"]) == 3 and {v["image_path"] for v in data["views"]} == GRIDS.keys()
    for view in data["views"]:
        name = view["image_path"]
        size, half, _, uv = GRIDS[name]
        output = size if resolution == 1 else half
        assert view["training_size"] == list(output) and view["K"] == matrix(name)
        ratio = np.array(output) / size
        k = np.diag([*ratio, 1]) @ matrix(name)
        np.testing.assert_allclose(view["training_K"], k, rtol=0, atol=1e-12)
        pose = np.asarray(view["training_c2w_opencv"])
        xyz = (local - pose[:3, 3]) @ pose[:3, :3]
        clip = data["clipping"]
        projection = ct.pinhole_projection(view["training_K"], *output, clip["znear"], clip["zfar"])
        homogeneous = np.column_stack((xyz, np.ones(len(xyz)))) @ np.asarray(projection).T
        assert np.all(homogeneous[:, 3] > 0)
        pixels = (homogeneous[:, :2] / homogeneous[:, 3:] + 1) * output / 2
        expected = np.asarray(uv) * ratio
        np.testing.assert_allclose(pixels, expected, rtol=0, atol=1e-11)
        errors.extend(np.max(np.abs(pixels - expected), axis=1).tolist())
    return errors


def check_adapter(root, adapter):
    generic = adapter == "generic_json"
    inputs, project = root / "inputs", root / "project"
    inputs.mkdir(parents=True)
    project.mkdir()
    mismatch = fixture(inputs / "old_dimensions", generic, True)
    selected = fixture(inputs / "explicit", generic, False)
    original = snapshot(inputs)
    run_import(project, mismatch, True)
    assert snapshot(inputs) == original
    final, identity = run_import(project, selected, False)
    before = snapshot(final)
    archive = json.loads((final / "source/metadata_manifest.json").read_bytes())
    assert archive["dataIdentity"] == identity
    source, = archive["cameraSources"]
    assert source["sha256"] == digest(selected) == digest(final / source["archivePath"])
    data = admit_locked_dataset(final, expected_identity=identity)["dataset"]
    assert data == load_camera_dataset(final / "camera_dataset.json")
    assert data["source"]["adapter"] == adapter and data["pose_policy"] == "locked"
    assert len(data["views"]) == 3 and {v["image_path"] for v in data["views"]} == GRIDS.keys()
    image_hashes = {}
    for view in data["views"]:
        name = view["image_path"]
        size, _, _, uv = GRIDS[name]
        assert (view["width"], view["height"]) == size and view["c2w_opencv"] == POSE
        assert view["source_pixel_coordinates"] == ("opencv_integer" if generic else "pixel_border")
        assert view["source_K"] == matrix(name, .5 if generic else 0)
        assert view["K"] == matrix(name) and view["pixel_coordinates"] == "pixel_border"
        assert digest(selected.parent / name) == view["sha256"] == digest(final / name)
        image_hashes[name] = view["sha256"]
        border = project_points(view, WORLD)
        assert border == [[x, y, 4] for x, y in uv]
        assert project_points(view, WORLD, "opencv_integer") == [[x-.5, y-.5, 4] for x, y in uv]
        with Image.open(final / name) as im:
            assert im.size == size
            assert [im.getpixel((int(x), int(y))) for x, y, z in border] == COLORS
    errors = projection_checks(root, final, identity, 1) + projection_checks(root, final, identity, 2)
    assert snapshot(inputs) == original and snapshot(final) == before
    assert admit_locked_dataset(final, expected_identity=identity)["dataset"] == data
    return dict(dimension_rejection=ERROR, retry="locked", data_identity=identity,
                input_manifest_sha256=digest(selected), image_sha256=image_hashes,
                unchanged_input_files=len(original), unchanged_managed_files=len(before),
                view_count=len(data["views"]), projected_markers=len(data["views"])*len(WORLD),
                prepared_projections=len(errors), max_abs_error_px=max(errors))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    with tempfile.TemporaryDirectory(prefix="cam49-") as temp:
        results = {name: check_adapter(Path(temp) / name, name)
                   for name in ("generic_json", "blender_transforms")}
        assert results["generic_json"]["image_sha256"] == results["blender_transforms"]["image_sha256"]
        print(json.dumps(results, sort_keys=True, indent=2))
