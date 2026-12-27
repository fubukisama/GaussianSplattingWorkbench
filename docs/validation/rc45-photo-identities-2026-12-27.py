"""Small CPU checks for session-local photo names. Run with assertions enabled."""
from hashlib import sha256
from pathlib import Path
import json
import subprocess
import sys
import tempfile

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend.camera_admission import admit_locked_dataset
from native.backend.camera_dataset import CameraDatasetError
from native.backend.compute import preserve_colmap_source_images
from native.backend.reconstruction_review import review_training_originals

NAME = "IMG_0001.JPG"
NORTH, SOUTH = ("north/" + NAME, "south/" + NAME)
DUP = "camera_cross_split_duplicate_content"
TX = (-2.5, 1.75, 3.25)
FOCAL = (13, 19, 23)


def snapshot(folder):
    return {p.relative_to(folder).as_posix(): sha256(p.read_bytes()).hexdigest()
            for p in folder.rglob("*") if p.is_file()}


def photos(src, names, mode):
    colors = [(211, 21, 42), (7, 33, 204)]
    if mode == "swapped":
        colors.reverse()
    elif mode in ("duplicate", "dpi"):
        colors[1] = colors[0]
    pixels = []
    for i, name in enumerate(names):
        path = src / name
        path.parent.mkdir(parents=True, exist_ok=True)
        dpi = 96 if mode == "dpi" and i == 1 else 72
        Image.new("RGB", (16, 12), colors[i] if i < 2 else (17, 190, 53)).save(path, quality=92, dpi=(dpi, dpi))
        with Image.open(path) as image:
            assert image.info["dpi"] == (dpi, dpi)
            pixels.append(image.convert("RGB").tobytes())
    assert (pixels[0] == pixels[1]) == (mode in ("duplicate", "dpi"))
    a, b = ((src / n).read_bytes() for n in names[:2])
    assert (a == b) == (mode == "duplicate")
    if mode == "dpi":
        # JFIF Xdensity and Ydensity are the only bytes allowed to differ.
        assert a[6:11] == b"JFIF\0" and a[:14] == b[:14] and a[18:] == b[18:]
    return pixels[0] == pixels[1]


def run(folder, expected=None, **options):
    project = folder / "project"
    project.mkdir(exist_ok=True)
    target = project / "datasets/capture"
    src = folder / "input"
    before = snapshot(src), target.exists(), snapshot(target)
    config = project / "job.json"
    job = dict(task="import", repositoryRoot=str(ROOT), projectRoot=str(project),
               datasetRoot=str(target.parent), scene="capture", overwrite=False, **options)
    config.write_text(json.dumps(job), encoding="utf-8")
    proc = subprocess.run([sys.executable, "-B", str(ROOT / "native/worker/gsw_worker.py"),
                           "--task", "import", "--config", str(config)], cwd=project,
                          input=b"", capture_output=True, timeout=30)
    log = (proc.stdout + proc.stderr).decode("utf-8", "replace")
    assert snapshot(src) == before[0]
    events = [json.loads(line.split("] ", 1)[1])["cameraDatasetInfo"]
              for line in log.splitlines() if line.startswith("[worker-camera-dataset] ")]
    if expected:
        assert proc.returncode == 1 and expected in log and not events, log
        assert (target.exists(), snapshot(target)) == before[1:]
        return expected
    assert proc.returncode == 0 and target.is_dir(), log
    manifest = json.loads((target / "source/metadata_manifest.json").read_bytes())
    return target, manifest, events


def ordinary(folder, mode, direct=False):
    src = folder / "input"
    repeated_label = mode == "twoDCIM"
    names = ("north/DCIM/" + NAME, "south/DCIM/" + NAME) if repeated_label else (NORTH, SOUTH)
    equal_pixels = photos(src, names, mode)
    before = snapshot(src)
    # Individual file selections have a basename-only relativePath. Directory
    # selections include a directory label. Invert order for the former.
    order = names[::-1] if direct else names
    labels = ("DCIM/" + NAME, "DCIM_2/" + NAME) if repeated_label else order
    files = [dict(path=str(src / n), name=NAME, relativePath=NAME if direct else label,
                  size=(src / n).stat().st_size, type="image/jpeg") for n, label in zip(order, labels)]
    final, manifest, events = run(folder, files=files)
    records = manifest["files"]
    assert not events and len(records) == 2
    for key in ("archivePath", "trainingPath", "sourcePath"):
        assert len({r[key] for r in records}) == 2
    raw = preserve_colmap_source_images(final)
    assert raw == final / "input" and len(snapshot(raw)) == 2
    # Construct a legal two-pose text index from the actual managed names.
    # Read it in the opposite row order. No SfM process or solver is started.
    sparse = final / "sparse/0"
    sparse.mkdir(parents=True)
    (sparse / "cameras.txt").write_text("1 PINHOLE 16 12 13 13 8 6\n", encoding="ascii")
    rows = []
    for entry, item in zip(records, files):
        path = Path(item["path"])
        assert entry["sourcePath"] == str(path) and entry["relativePath"] == item["relativePath"]
        assert entry["originalFilename"] == NAME and entry["byteSize"] == item["size"]
        archive, training = final / entry["archivePath"], final / entry["trainingPath"]
        assert entry["archiveMode"] in ("hardlink", "copy")
        assert archive.samefile(path) == (entry["archiveMode"] == "hardlink")
        assert not training.samefile(path)
        assert archive.read_bytes() == training.read_bytes() == (raw / training.name).read_bytes() == path.read_bytes()
        i = names.index(path.relative_to(src).as_posix())
        rows.append(f"{i+1} 1 0 0 0 {-TX[i]} 0 0 1 {training.name}\n\n")
    (sparse / "images.txt").write_text("".join(reversed(rows)), encoding="ascii")
    report = review_training_originals(final, include_registered=True)
    assert len(report["rows"]) == 2
    captured = {r["path"]: r["sha256"] for r in report["snapshots"] if "sha256" in r}
    by_name = {row["name"]: row for row in report["rows"]}
    for entry, n in zip(records, order):
        row = by_name[Path(entry["trainingPath"]).name]
        assert row["imagePath"] == entry["archivePath"]
        assert row["registeredPhotoPath"] == entry["trainingPath"]
        assert captured[row["imagePath"]] == captured[row["registeredPhotoPath"]] == before[n]
        assert row["pose"]["c2w_opencv"][0][3] == TX[names.index(n)]
    assert snapshot(src) == before
    return dict(firstTwoDecodedEqual=equal_pixels, archives=[r["archiveMode"] for r in records], views=len(by_name),
                relativePaths=[r["relativePath"] for r in records],
                distinctFileDigests=len(set(before.values())), hasManifestSHA=["sha256" in r for r in records])


def transforms(src, paths, splits):
    for split in sorted(set(splits)):
        frames = []
        for i, path in enumerate(paths):
            if splits[i] == split:
                pose = [[1, 0, 0, TX[i]], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]
                frames.append(dict(file_path=path, fl_x=FOCAL[i], fl_y=FOCAL[i], transform_matrix=pose))
        (src / f"transforms_{split}.json").write_text(json.dumps(dict(frames=frames)), encoding="utf-8")


def locked(folder, mode="distinct", names=(NORTH, SOUTH), splits=("train", "test"),
           references=None, error=None, previous=None):
    src = folder / "input"
    equal_pixels = photos(src, names, mode)
    if error == "camera_ambiguous_image_path":
        # Both extensions are valid in that directory even on a case-sensitive volume.
        Image.new("RGB", (16, 12)).save(src / "north/IMG_0001.png")
        Image.new("RGB", (16, 12)).save(src / "north/IMG_0001.jpeg")
    transforms(src, references or names, splits)
    before = snapshot(src)
    result = run(folder, error, cameraInput=dict(adapter="auto", sourcePath=str(src), posePolicy="locked"))
    if error:
        return result
    final, manifest, events = result
    info = json.loads((final / "camera_dataset_info.json").read_bytes())
    identity = info["dataIdentity"]
    data = admit_locked_dataset(final, expected_identity=identity)["dataset"]
    assert identity == manifest["dataIdentity"] == data["data_identity"]
    assert manifest["cameraDatasetInfo"] == info
    assert events == [dict(info, metadataPath=str(final / "camera_dataset.json"))]
    assert len(manifest["cameraSources"]) == len(set(splits))
    for record in manifest["cameraSources"]:
        assert record["sha256"] == before[record["path"]]
        assert (final / record["archivePath"]).read_bytes() == (src / record["path"]).read_bytes()
    records = {m["relativePath"]: m for m in manifest["files"]}
    assert len(records) == len(names) == len(manifest["files"]) == len(data["views"])
    report = review_training_originals(final, expected_identity=identity, include_registered=True)
    assert len(report["rows"]) == len(names)
    by_id = {r["id"]: r for r in report["rows"]}
    ids = []
    captured = {r["path"]: r["sha256"] for r in report["snapshots"] if "sha256" in r}
    for view in data["views"]:
        name, key = view["image_path"], view["view_id"]
        i = names.index(name)
        m, row = records[name], by_id[key]
        assert key == m["viewId"] and key in data["splits"][splits[i]]
        assert splits[i] == view["split"] == m["split"]
        assert TX[i] == view["source_c2w_opencv"][0][3] and FOCAL[i] == view["source_K"][0][0]
        assert row["pose"] == view and row["name"] == row["imagePath"] == row["registeredPhotoPath"] == name
        assert m["sourcePath"] == str(src / name) and m["trainingPath"] == name
        assert m["sha256"] == before[name] == view["sha256"] == captured[name]
        assert m["archiveMode"] == "copy" and not (final / name).samefile(src / name)
        assert (final / name).read_bytes() == (src / name).read_bytes()
        ids.append(key)
    assert len(set(ids)) == len(names)
    cross = mode == "duplicate" and splits[0] != splits[1]
    assert info["warnings"] == ([DUP] if cross else [])
    assert data["warnings"] == ([dict(code=DUP, sha256=before[names[0]], view_ids=ids[:2])] if cross else [])
    assert data["independent_test"] == info["independentTest"] == (not cross)
    if previous is not None:
        assert previous != identity
        try:
            admit_locked_dataset(final, expected_identity=previous)
        except CameraDatasetError as exc:
            assert exc.code == "camera_data_identity_mismatch"
        else:
            raise AssertionError("A different session passed the prior identity")
    assert before == snapshot(src)
    return dict(dataIdentity=identity, ids=ids, paths=list(names), warnings=info["warnings"],
                independentTest=info["independentTest"], previousRejected=previous is not None,
                distinctFileDigests=len({before[n] for n in names}), splitOrder=list(splits),
                firstTwoDecodedEqual=equal_pixels, sourceSHA256=[before[n] for n in names])


def main(root):
    def case(label):
        folder = root / label
        folder.mkdir()
        return folder

    media = {key: ordinary(case(key), mode, direct) for key, mode, direct in [
        ("folders", "distinct", False), ("filesReversed", "distinct", True),
        ("twoDirectoriesNamedDCIM", "twoDCIM", False), ("copies", "duplicate", False), ("dpiFolders", "dpi", False)]}
    first = case("original")
    base = locked(first)
    old = base["dataIdentity"]
    moved = ("sorted/" + NORTH, "sorted/" + SOUTH)
    cameras = {
        "original": base, "newRoot": locked(case("newRoot")),
        "updatedPaths": locked(case("updatedPaths"), names=moved, previous=old),
        "swappedFiles": locked(case("swappedFiles"), "swapped", previous=old),
        "crossSplit": locked(case("crossSplit"), "duplicate", previous=old),
        "samePixels": locked(case("samePixels"), "dpi", previous=old),
        "withinTrain": locked(case("withinTrain"), "duplicate", (NORTH, SOUTH, "east/" + NAME),
                              ("train", "train", "test")),
    }
    assert cameras["newRoot"] == base
    assert set(cameras["updatedPaths"]["ids"]).isdisjoint(base["ids"])
    assert cameras["swappedFiles"]["ids"] == base["ids"]
    assert cameras["swappedFiles"]["sourceSHA256"] == base["sourceSHA256"][::-1]
    assert cameras["updatedPaths"]["sourceSHA256"] == base["sourceSHA256"]
    assert len({x["dataIdentity"] for x in cameras.values()}) == len(cameras) - 1
    rejected = {
        "basename": locked(case("basename"), references=(NAME, SOUTH), error="camera_missing_image"),
        "stalePaths": locked(case("stalePaths"), names=moved, references=(NORTH, SOUTH),
                             error="camera_missing_image"),
        "noExtension": locked(case("noExtension"), references=("north/IMG_0001", SOUTH),
                              error="camera_ambiguous_image_path"),
        "sameReference": locked(case("sameReference"), references=(NORTH, NORTH), error="camera_duplicate_view"),
        "existing": run(first, "Dataset already exists", files=[dict(path=str(first / "input" / SOUTH))]),
    }
    admit_locked_dataset(first / "project/datasets/capture", expected_identity=old)
    return dict(ordinary=media, locked=cameras, rejected=rejected)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    with tempfile.TemporaryDirectory() as tmp:
        print(json.dumps(main(Path(tmp).resolve()), indent=2, sort_keys=True))
