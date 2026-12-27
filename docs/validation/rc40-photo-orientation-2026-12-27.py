"""Small fixed-camera controls for Pillow 13.0.0. Run from a checkout with python -B."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image, __version__ as pillow

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend import camera_dataset as cd
from native.worker import canonical_training as ct
from native.worker import test_metashape_xml as exchange

WARNING = "camera_exif_orientation_check_decoded_pixels"
LANDSCAPE = (12, 8)
SWAPPED = (8, 12)
PORTRAIT = (9, 13)
SIZE = {LANDSCAPE: [7, 5], SWAPPED: [7, 10], PORTRAIT: [7, 10]}
K = [[8, 0, 2], [0, 10, 1], [0, 0, 1]]
ORIGIN = (2, 1)


def write_photo(path, tag, raster=LANDSCAPE):
    photo = Image.new("RGB", raster)
    photo.putpixel(ORIGIN, (255, 255, 255))
    options = {"quality": 100, "subsampling": 0} if path.suffix == ".jpg" else {}
    if tag is not None:
        tags = Image.Exif()
        tags[274] = tag
        options["exif"] = tags
    photo.save(path, **options)


def run(folder, expected_error=None, **options):
    project = folder / "project"
    project.mkdir()
    final = project / "datasets/capture"
    if expected_error:
        final.mkdir(parents=True)
        (final / "keep").write_bytes(b"previous")
    job = dict(task="import", repositoryRoot=str(ROOT), projectRoot=str(project), scene="capture",
               datasetRoot=str(final.parent), overwrite=bool(expected_error), **options)
    config = project / "job.json"
    config.write_bytes(json.dumps(job).encode())
    before = exchange.hashes(folder / "input")
    result = subprocess.run([sys.executable, "-B", str(ROOT / "native/worker/gsw_worker.py"),
                             "--task", "import", "--config", str(config)], cwd=project, input=b"",
                            capture_output=True, timeout=30)
    log = (result.stdout + result.stderr).decode("utf-8", "replace")
    assert before == exchange.hashes(folder / "input")
    if expected_error:
        assert result.returncode == 1 and expected_error in log, log
        assert [p.name for p in final.iterdir()] == ["keep"] and (final / "keep").read_bytes() == b"previous"
        assert "[worker-camera-dataset]" not in log
        return None, []
    assert result.returncode == 0, log
    manifest = json.loads((final / "source/metadata_manifest.json").read_bytes())
    if "files" in options:
        assert len(manifest["files"]) == len(options["files"]) and "[worker-camera-dataset]" not in log
        for item in manifest["files"]:
            for key in ("archivePath", "trainingPath"):
                assert (final / item[key]).read_bytes() == Path(item["sourcePath"]).read_bytes()
        return final, []
    info = json.loads((final / "camera_dataset_info.json").read_bytes())
    events = [json.loads(line.split("] ", 1)[1])["cameraDatasetInfo"] for line in log.splitlines()
              if line.startswith("[worker-camera-dataset] ")]
    assert len(events) == 1 and events[0]["warnings"] == info["warnings"]
    assert manifest["cameraDatasetInfo"] == info
    data = cd.load_camera_dataset(final)
    assert data["data_identity"] == info["dataIdentity"] and not data["warnings"]
    for view in data["views"]:
        path = view["image_path"]
        assert (final / path).read_bytes() == (folder / "input" / path).read_bytes()
    return final, info["warnings"]


def project(final, declared, marker):
    saved = exchange.hashes(final)
    prepared = ct.prepare_training_dataset(final, final.parent / "prepared", resolution=7)
    data = ct.load_prepared_training_dataset(prepared["manifestPath"], final)
    assert saved == exchange.hashes(final)
    assert data["input_data_identity"] == cd.load_camera_dataset(final)["data_identity"]
    view, = data["views"]
    assert view["source_K"] == K and view["c2w_opencv"] == np.eye(4).tolist()
    with Image.open(final / view["image_path"]) as image:
        rgb = ct.composite_training_image(image)
    y, x = np.unravel_index(np.argmax(np.asarray(rgb)[:, :, 0]), (rgb.height, rgb.width))
    assert rgb.size == declared and (int(x), int(y)) == marker, (rgb.size, x, y)
    size = SIZE[declared]
    assert view["training_size"] == size
    sx, sy = np.array(size) / declared
    np.testing.assert_allclose(view["training_K"], [[8*sx, 0, 2.5*sx], [0, 10*sy, 1.5*sy], [0, 0, 1]],
                               atol=1.e-12, rtol=0)
    pose = np.asarray(view["training_c2w_opencv"])
    projection = np.asarray(ct.pinhole_projection(view["training_K"], *size, .2, data["clipping"]["zfar"]))
    errors = []
    for point, pixel in [([0, 0, 4], ORIGIN), ([1, .4, 4], (4, 2))]:
        assert cd.project_points(view, [point], "opencv_integer") == [[*pixel, 4]]
        world = ct.transform_points(data["transforms"]["canonical_to_training"], [point])[0]
        local = pose[:3, :3].T @ (world - pose[:3, 3])
        clip = projection @ np.append(local, 1.)
        actual = ((clip[:2] / clip[3] + 1) * size - 1) / 2
        expected = (np.array(pixel) + .5) * size / declared - .5
        np.testing.assert_allclose(actual, expected, atol=1.e-12, rtol=0)
        errors.append(float(np.max(np.abs(actual - expected))))
    return max(errors)


def controls():
    # Explicit decoder observations for Pillow 13.0.0, not a calibration policy.
    yield "png", None, LANDSCAPE, ORIGIN
    yield "png", 1, PORTRAIT, ORIGIN
    yield "jpg", 1, LANDSCAPE, ORIGIN
    yield "tiff", 1, LANDSCAPE, ORIGIN
    for ext in ("png", "jpg"):
        for tag in (3, 6):
            yield ext, tag, LANDSCAPE, ORIGIN
    for tag, marker in enumerate(((9, 1), (9, 6), (2, 6), (1, 2), (6, 2), (6, 9), (1, 9)), 2):
        yield "tiff", tag, LANDSCAPE if tag < 5 else SWAPPED, marker
    yield "jpg", 6, SWAPPED, None
    yield "tiff", 6, LANDSCAPE, None


def main():
    missing, errors, cases = [], [], []
    manifests = hashlib.sha256()
    for ext, tag, declared, marker in controls():
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            src = root / "input"
            src.mkdir()
            image = src / ("写真." + ext)
            write_photo(image, tag, PORTRAIT if declared == PORTRAIT else LANDSCAPE)
            view = dict(image_path=image.name, width=declared[0], height=declared[1], K=K,
                        pixel_coordinates="opencv_integer", c2w_opencv=np.eye(4).tolist())
            selected = src / "camera.json"
            selected.write_bytes(json.dumps({"schema": cd.SCHEMA, "views": [view]}).encode())
            init = dict(kind="random", count=8, seed=7, frame="source", bounds=[[-.1, -.1, 3.9], [.1, .1, 4.1]])
            error = "camera_image_dimensions_mismatch" if marker is None else None
            final, warnings = run(root, error, cameraInput=dict(adapter="auto", posePolicy="locked",
                                  sourcePath=str(selected), initialization=init))
            cases.append([ext, tag, declared, marker, warnings or error])
            if final:
                errors.append(project(final, declared, marker))
                manifests.update((final / cd.MANIFEST_NAME).read_bytes())
                expected = [] if tag in (None, 1) else [WARNING]
                if warnings != expected:
                    missing.append([ext, tag])
    for mode, tag in (("metashape_xml_local", 1), ("metashape_xml_local", 6), ("colmap", 6)):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            src = root / "input"
            xml = exchange.fixture(src)
            write_photo(src / "images/left/same.png", tag, (101, 79))
            camera = dict(adapter=mode, posePolicy="locked", splitByPath=exchange.SPLITS)
            if mode == "colmap":
                camera.update(sourcePath=str(src / "sparse/0/cameras.txt"))
            else:
                camera.update(sourcePath=str(xml), initialization=exchange.BOUNDS)
            error = "camera_metashape_image" if mode != "colmap" and tag == 6 else None
            final, warnings = run(root, error, cameraInput=camera)
            if final:
                manifests.update((final / cd.MANIFEST_NAME).read_bytes())
                if warnings != ([WARNING] if tag == 6 else []):
                    missing.append([mode, tag])
            cases.append([mode, tag, warnings or error])
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp).resolve()
        src = root / "input"
        src.mkdir()
        for name in ("a.jpg", "b.png", "c.tiff"):
            write_photo(src / name, 6)
        run(root, files=[dict(path=str(p), name=p.name, size=p.stat().st_size) for p in sorted(src.iterdir())])
    print(json.dumps(dict(pillow=pillow, cases=cases, plainMediaCopies=3, maxErrorPx=max(errors),
                          points=2*len(errors), manifestSequenceSha256=manifests.hexdigest(),
                          unexpectedWarnings=missing)))
    return int(bool(missing))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    sys.exit(main())
