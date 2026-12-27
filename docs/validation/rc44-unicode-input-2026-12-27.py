"""Tiny public CLI checks for legal Unicode names, JSON receipts and file identities.

Run with python -B, without -O. Only temporary, generated PNG, PLY and JSON inputs.
"""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image
from plyfile import PlyData

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend import camera_dataset as cd
from native.worker import canonical_training as ct

# id, parent, camera file, relative image path, PLY file.
CASES = [
    ("ascii", "scan 01", "camera.json", "images/frame 1.png", "cloud 01.ply"),
    ("root", "測量 データ", "camera.json", "images/frame 1.png", "cloud 01.ply"),
    ("calibration", "scan 01", "相机 設定.json", "images/frame 1.png", "cloud 01.ply"),
    ("japanese", "scan 01", "camera.json", "画像/空 と 雲.png", "地形 データ.ply"),
    ("chinese", "测量 点云", "相机 参数.json", "图像/山谷 北面.png", "地形 模型.ply"),
    ("mixed", "記録 🌸", "位置 相机.json", "写真/水面 🌸.png", "雲 🌸.ply"),
]
K = [[8., 0., 2.], [0., 10., 1.], [0., 0., 1.]]
POSE = np.eye(4).tolist()
PLY = (b"ply\nformat ascii 1.0\nelement vertex 2\nproperty double x\nproperty double y\n"
       b"property double z\nend_header\n1 2 3\n2 2 3\n")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def sha(path):
    return digest(path.read_bytes())


def save(path, record):
    path.write_text(json.dumps(record, ensure_ascii=False, allow_nan=False), encoding="utf-8")
    return path


def invoke(root, encoding, script, *args):
    env = dict(os.environ, PYTHONUTF8="1", PYTHONIOENCODING=encoding)
    return subprocess.run([sys.executable, "-B", str(ROOT / "native/worker" / script), *map(str, args)],
                          cwd=root, input=b"", capture_output=True, timeout=30, env=env)


def camera(root, calibration, relative):
    source = root / "input"
    picture = source / relative
    picture.parent.mkdir(parents=True)
    Image.new("RGB", (12, 8), (17, 53, 101)).save(picture)
    view = dict(image_path=relative, width=12, height=8, K=K, pixel_coordinates="opencv_integer", c2w_opencv=POSE)
    selected = save(source / calibration, dict(schema=cd.SCHEMA, views=[view]))
    before = (picture.read_bytes(), selected.read_bytes())
    project = root / "project"
    project.mkdir()
    config = save(root / "import.json", dict(task="import", repositoryRoot=str(ROOT), projectRoot=str(project),
                  datasetRoot=str(project / "datasets"), scene="capture",
                  cameraInput=dict(sourcePath=str(selected), adapter="auto", posePolicy="locked",
                                   initialization=dict(kind="random", frame="source", seed=7, count=8,
                                                       bounds=[[-.1, -.1, 3.9], [.1, .1, 4.1]]))))
    proc = invoke(root, "cp932", "gsw_worker.py", "--task", "import", "--config", config)
    assert proc.returncode == 0, proc.stdout
    final = project / "datasets/capture"
    info = json.loads((final / "camera_dataset_info.json").read_bytes())
    manifest = json.loads((final / "source/metadata_manifest.json").read_bytes())
    events = [json.loads(line.split("] ", 1)[1])["cameraDatasetInfo"] for line in proc.stdout.decode("utf-8").splitlines()
              if line.startswith("[worker-camera-dataset] ")]
    assert events == [dict(info, metadataPath=str(final / "camera_dataset.json"))]
    assert manifest["cameraDatasetInfo"] == info
    assert manifest["sourcePath"] == str(selected) and manifest["sourceRoot"] == str(source)
    record, = manifest["files"]
    archive, = manifest["cameraSources"]
    assert record["relativePath"] == record["trainingPath"] == relative
    assert record["sourcePath"] == str(picture)
    assert archive["path"] == calibration and archive["archivePath"] == "source/camera_input/" + calibration
    assert (final / archive["archivePath"]).read_bytes() == selected.read_bytes() == before[1]
    assert archive["sha256"] == sha(selected)
    raw = cd.load_camera_dataset(final)
    expected = "v-" + digest(relative.encode("utf-8"))[:24]
    report = ct.prepare_training_dataset(final, root / "prepared", resolution=1)
    prepared = ct.load_prepared_training_dataset(report["manifestPath"], final)
    uid = raw["data_identity"]
    assert uid == info["dataIdentity"] == manifest["dataIdentity"] == prepared["input_data_identity"]
    assert record["viewId"] == expected and raw["pose_policy"] == "locked"
    for data in (raw, prepared):
        v, = data["views"]
        assert v["image_path"] == relative and v["view_id"] == expected
        assert v["sha256"] == record["sha256"] == sha(picture)
        assert v["source_K"] == K and v["c2w_opencv"] == POSE
    assert (final / relative).read_bytes() == picture.read_bytes() == before[0]
    with Image.open(final / relative) as im:
        assert np.all(np.asarray(ct.composite_training_image(im)) == [17, 53, 101])
    return final, dict(camera=uid, view=expected, png=sha(picture), calibration=sha(selected))


def read(path):
    return json.loads(path.read_bytes().decode("utf-8"))


def geometry(root, model):
    reference = root / ("ref " + model.name)
    raw = PLY.replace(b"2 2 3\n", b"2 2 3.125\n")
    reference.write_bytes(raw)
    axes = dict(s=1., R=np.eye(3).tolist(), t=[0., 0., 0.], input_frame="survey", output_frame="survey")
    common = dict(frame="survey", unit="m", to_evaluation=axes)
    cfg = save(root / "条件 评价.json", dict(schema="gsw.geometry_evaluation_request/1",
               evaluation_frame=dict(id="survey", unit="m"), sampling=dict(count=4, seed=0), coverage_threshold=.0625,
               candidate=dict(common, path=str(model), sha256=sha(model)),
               reference=dict(common, path=str(reference), sha256=sha(reference),
                              provenance=dict(role="independent_reference", source="generated"))))

    def evaluate(destination, a, b, *args):
        result = invoke(root, "cp932", "geometry_evaluation.py", *args, "--output-directory", destination)
        assert result.returncode == 0, result.stdout
        receipt = json.loads(result.stdout.decode("utf-8"))
        report, arrays = destination / "report.json", destination / "distances.npz"
        assert receipt["success"] and receipt["reportPath"] == str(report) and receipt["distancesPath"] == str(arrays)
        assert bool(receipt.get("replayInputsVerified")) == (args[0] == "--replay-report")
        info = read(report)
        for role, path in (("candidate", a), ("reference", b)):
            for source in (info[role], info["request"][role]):
                assert source["path"] == str(path) and source["sha256"] == sha(path)
        assert info["artifacts"]["distances"] == dict(path=arrays.name, sha256=sha(arrays))
        assert info["completeness"]["covered_count"] == 1 and info["completeness"]["reference_sample_count"] == 2
        with np.load(arrays, allow_pickle=False) as data:
            for key in ("candidate_distances", "reference_distances"):
                np.testing.assert_array_equal(data[key], [0., .125])
            np.testing.assert_array_equal(data["reference_covered"], [True, False])
        return report, sha(arrays)

    first, original = evaluate(root / "結果 01", model, reference, "--config", cfg)
    first_sha = sha(first)
    a, b = root / "点云 再計算.ply", root / "参考 資料.ply"
    a.write_bytes(model.read_bytes())
    b.write_bytes(reference.read_bytes())
    _, replay = evaluate(root / "复算 02", a, b, "--replay-report", first, "--report-sha256", first_sha,
                         "--candidate-input", a, "--reference-input", b)
    assert first_sha == sha(first) and original == replay
    assert a.read_bytes() == model.read_bytes() == PLY and b.read_bytes() == reference.read_bytes() == raw
    return dict(candidate=sha(model), reference=sha(reference), distances=original)


def verify_model(destination, inspection, solution):
    manifest = destination / "model-scale-version.json"
    version = read(manifest)
    assert version["input_data_identity"] == inspection["data_identity"]
    assert read(destination / version["solution_path"]) == solution
    scaled = destination / version["model_path"]
    sidecar = read(scaled.with_suffix(".camera-scale.json"))
    assert sidecar["scale"] == version["scale"] and sidecar["ply_sha256"] == sha(scaled)
    source = sidecar["input_model"]
    assert source["path"] == "source/original.ply" and source["data_identity"] == inspection["data_identity"]
    assert sha(destination / source["path"]) == source["sha256"] == digest(PLY)
    descriptor = sidecar["scale"]["derivation"]["input_manifest"]
    archived = destination / descriptor["path"]
    assert read(archived) == inspection and sha(archived) == descriptor["sha256"]
    vertices = PlyData.read(str(scaled), mmap=False)["vertex"].data
    np.testing.assert_array_equal(np.column_stack([vertices[k] for k in "xyz"]), [[3, 6, 9], [6, 6, 9]])
    return manifest, sha(scaled)


def verify_dataset(destination, inspection, solution):
    version = cd.load_camera_dataset(destination)
    assert version["scale"]["derivation"]["solution"] == solution
    original, = inspection["views"]
    view, = version["views"]
    assert view["image_path"] == original["image_path"] and view["view_id"] == original["view_id"]
    assert sha(destination / view["image_path"]) == view["sha256"] == original["sha256"]
    assert version["data_identity"] != inspection["data_identity"]
    return destination / "camera_dataset.json", version["data_identity"]


def receipt(result, report, expected, model):
    # Record both observed failure modes on RC44, without treating a file as CLI success.
    try:
        response = json.loads(result.stdout.decode("utf-8").splitlines()[-1])
    except UnicodeDecodeError:
        assert result.returncode == 0
        return "invalid_utf8"
    if result.returncode != 0:
        assert result.returncode == 2 and response["code"] == "camera_scale_operation_failed", response
        assert not response["success"] and "cp932" in response["detail"]
        return "encoding_error"
    assert response["success"] and response["reportPath"] == str(report) and response["reportSha256"] == sha(report)
    if model is not None:
        assert response["summary"]["modelFileName"] == model.name
    for key, value in expected.items():
        assert response[key] == value
    return "ok"


def scale(root, name, kind, source):
    statuses = {}
    control = None
    for encoding in ("utf-8", "cp932"):
        folder = root / (kind + "-" + encoding)
        folder.mkdir()
        destination = folder / name
        results = statuses[encoding] = {}
        args = []
        for operation in ("inspect", "solve", "create-version"):
            report = folder / (name + " " + operation + ".json")
            result = invoke(root, encoding, "scale_constraints.py", "--operation", operation, "--" + kind, source,
                            "--report", report, *args)
            assert report.is_file(), result.stdout
            record = read(report)
            expected = {}
            if operation == "inspect":
                inspection = record
                uid = inspection["data_identity"]
                expected["inputDataIdentity"] = uid
                if kind == "model":
                    assert inspection["model"]["path"] == str(source) and inspection["model"]["file_name"] == source.name
                    assert inspection["model"]["sha256"] == sha(source)
                else:
                    assert inspection == cd.load_camera_dataset(source)
                length = dict(id="length", kind="distance", role="fit", source_a=[0., 0., 0.], source_b=[2., 0., 0.],
                              reference_distance=6., reference_unit="m", reference_id="ruler",
                              provenance=dict(source="generated"))
                request = save(folder / "scale request.json", dict(schema="gsw.scale_constraints/1",
                               input_data_identity=uid, input_frame="source", mode="scale_only",
                               fit_tolerance_m=1e-8, constraints=[length]))
                args = ["--request", request, "--expected-identity", uid]
            elif operation == "solve":
                solution = record
                assert solution["source_to_metric"]["s"] == 3
                args += ["--output-directory", destination, "--expected-solution-sha256", solution["solution_sha256"]]
            else:
                assert record == solution
                if kind == "model":
                    manifest, output = verify_model(destination, inspection, solution)
                    expected.update(versionPath=str(destination), modelPath=str(destination / "scaled.ply"))
                else:
                    manifest, output = verify_dataset(destination, inspection, solution)
                    expected.update(datasetPath=str(destination))
                expected.update(manifestSha256=sha(manifest))
            results[operation] = receipt(result, report, expected, source if kind == "model" else None)
            if encoding == "utf-8":
                assert results[operation] == "ok"
        pair = dict(identity=uid, solution=solution["solution_sha256"], output=output)
        if control is None:
            control = pair
        assert pair == control
    return control, statuses


def run(case):
    label, parent, calibration, relative, filename = case
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve() / parent
        root.mkdir()
        dataset, photo = camera(root, calibration, relative)
        model = root / filename
        model.write_bytes(PLY)
        numbers = geometry(root, model)
        fixed, model_status = scale(root, model.stem, "model", model)
        version, dataset_status = scale(root, model.stem, "dataset", dataset)
        assert version["identity"] == photo["camera"] and model.read_bytes() == PLY
        assert sha(root / "input" / relative) == photo["png"] and sha(root / "input" / calibration) == photo["calibration"]
        return dict(case=label, photo=photo, geometry=numbers, model=fixed, dataset=version,
                    receipts=dict(model=model_status, dataset=dataset_status))


def input_only():
    # Keep every output name ASCII and vary only the input basename across languages.
    names = ("cloud 01.ply", "地形 データ.ply", "地形 模型.ply", "雲 🌸.ply")
    checks = {}
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        if not str(root).isascii():
            raise RuntimeError("Use an ASCII temporary root for this isolated control.")
        identities = set()
        for encoding in ("utf-8", "cp932"):
            checks[encoding] = {}
            for i, name in enumerate(names):
                source = root / name
                if encoding == "utf-8":
                    source.write_bytes(PLY)
                report = root / f"{encoding}-{i}.json"
                result = invoke(root, encoding, "scale_constraints.py", "--operation", "inspect",
                                "--model", source, "--report", report)
                assert report.is_file(), result.stdout
                record = read(report)
                identities.add(record["data_identity"])
                assert record["model"]["path"] == str(source) and record["model"]["file_name"] == name
                assert record["model"]["sha256"] == sha(source) == digest(PLY)
                expected = dict(inputDataIdentity=record["data_identity"])
                checks[encoding][name] = receipt(result, report, expected, source)
        uid, = identities
        print(json.dumps(dict(identity=uid, receipts=checks), sort_keys=True))
        return int(any(v != "ok" for group in checks.values() for v in group.values()))


def main():
    if not __debug__:
        raise RuntimeError("Run without -O so all checks execute.")
    if sys.argv[1:] == ["--input-only"]:
        return input_only()
    if len(sys.argv) != 1:
        raise SystemExit("Usage: python -B " + Path(__file__).name + " [--input-only]")
    rows = [run(case) for case in CASES]
    for row in rows:
        for key in ("model", "geometry"):
            assert row[key] == rows[0][key]
        assert row["photo"]["png"] == rows[0]["photo"]["png"]
    for row in rows[:3]:
        assert row["photo"] == rows[0]["photo"] and row["dataset"] == rows[0]["dataset"]
    for key in ("view", "camera", "calibration"):
        assert len({row["photo"][key] for row in rows}) == 4
    outcomes = [status for row in rows for kind in row["receipts"].values()
                for tests in kind.values() for status in tests.values()]
    print(json.dumps(dict(cases=rows, passed=outcomes.count("ok"), total=len(outcomes)), sort_keys=True))
    return int(set(outcomes) != {"ok"})


if __name__ == "__main__":
    sys.exit(main())
