"""Synthetic locked-camera imports, report replay and localized QtCore output. No training."""
from pathlib import Path
import hashlib
import json
import subprocess
import sys
import tempfile

from PIL import Image, PngImagePlugin

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.worker.canonical_training import prepare_training_dataset
from native.backend.training_batch_plan import _SOURCE_FILES

CASES = ("same_file", "near", "same_pixels", "train_val", "no_test")
DUPLICATE = "camera_cross_split_duplicate_content"


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def snapshot(root):
    return {p.relative_to(root).as_posix(): sha(p) for p in root.rglob("*") if p.is_file()}


def write(file, value):
    with file.open("x", encoding="utf-8") as f:
        json.dump(value, f, ensure_ascii=False)


def call(cmd, expected=0):
    result = subprocess.run(cmd, input=b"", capture_output=True, timeout=35)
    assert result.returncode == expected, (cmd[0:4], result.returncode, result.stderr[-600:], result.stdout[-500:])
    return result.stdout


def summary(root, name):
    dataset = root / name / "project/datasets/capture"
    info = json.loads((dataset / "camera_dataset_info.json").read_bytes())
    cmd = [sys.executable, "-B", ROOT / "native/worker/training_reconstruction_summary.py",
           "--backend-root", ROOT, "--dataset", dataset, "--pose-policy", "locked",
           "--camera-dataset-identity", info["dataIdentity"]]
    raw = call(cmd)
    report = json.loads(raw)
    assert report["decision"] == "reuse_locked" and not report["blocked"] and not report["effectiveRunColmap"]
    return raw, report["cameraDataset"]


def make(root, name):
    base = root / name
    base.mkdir()
    source = base / "source"
    project = base / "project"
    project.mkdir()
    groups = {"train": [0.0, 1.0], "val": [0.25]}
    if name != "no_test":
        groups["test"] = [0.0 if name == "same_pixels" else 1e-8]
    for group, centers in groups.items():
        frames = []
        (source / group).mkdir(parents=True)
        for i, x in enumerate(centers):
            ref = f"{group}/{i}"
            file = source / (ref + ".png")
            color = 9 + i + {"train": 0, "val": 2, "test": 3}[group]
            original = source / "train/0.png"
            if (name == "same_file" and group == "test") or (name == "train_val" and group == "val"):
                file.write_bytes(original.read_bytes())
            elif name == "same_pixels" and group == "test":
                meta = PngImagePlugin.PngInfo()
                meta.add_text("fixture", "identical pixels and camera")
                with Image.open(original) as image:
                    image.save(file, pnginfo=meta)
            else:
                Image.new("RGB", (16, 12), (color, 80, 150)).save(file)
            pose = [[1., 0., 0., x], [0., 1., 0., 0.], [0., 0., 1., 0.], [0., 0., 0., 1.]]
            frames.append(dict(file_path=ref, transform_matrix=pose))
        write(source / ("transforms_" + group + ".json"), dict(camera_angle_x=0.7, frames=frames))
    before = snapshot(source)
    cfg = dict(task="import", repositoryRoot=str(ROOT), projectRoot=str(project),
               datasetRoot=str(project / "datasets"), scene="capture",
               cameraInput=dict(adapter="blender_transforms", sourcePath=str(source), posePolicy="locked",
                                initialization=dict(kind="random", seed=7, count=16, frame="source",
                                                    bounds=[[-.5, -.5, -3.], [.5, .5, -1.]])))
    write(base / "import.json", cfg)
    out = call([sys.executable, "-B", ROOT / "native/worker/gsw_worker.py",
                "--task", "import", "--config", base / "import.json"])
    assert b"[worker-camera-dataset]" in out and before == snapshot(source)
    ds = project / "datasets/capture"
    manifest = json.loads((ds / "camera_dataset.json").read_bytes())
    info = json.loads((ds / "camera_dataset_info.json").read_bytes())
    raw, current = summary(root, name)
    (base / "summary.json").write_bytes(raw)
    prepared = prepare_training_dataset(ds, base / "prepared", resolution=1)
    contract = json.loads(Path(prepared["contractPath"]).read_bytes())
    expected = name in ("near", "same_pixels")
    assert manifest["independent_test"] is contract["independent_test"] is expected
    assert info["independentTest"] is current["independentTest"] is expected
    assert (DUPLICATE in info["warnings"]) == (name in ("same_file", "train_val"))
    assert current["warnings"] == info["warnings"] and current["splits"] == info["splits"]
    assert info["counts"] == {k: len(groups.get(k, [])) for k in ("train", "val", "test")}
    assert all((ds / v["image_path"]).read_bytes() == (source / v["image_path"]).read_bytes()
               for v in manifest["views"])
    assert not set(contract["splits"]["train"]) & set(contract["splits"]["test"])
    if name != "no_test":
        a, b = source / "train/0.png", source / "test/0.png"
        assert (sha(a) == sha(b)) == (name == "same_file")
        with Image.open(a) as x, Image.open(b) as y:
            assert (x.tobytes() == y.tobytes()) == (name in ("same_file", "same_pixels"))
        views = {v["image_path"]: v for v in manifest["views"]}
        dx = views["test/0.png"]["c2w_opencv"][0][3] - views["train/0.png"]["c2w_opencv"][0][3]
        assert dx == groups["test"][0]
    return info, current


def images(root, folder, tag):
    folder.mkdir(exist_ok=True)
    src = root / "near/source"
    for split in ("unverified", "test"):
        manifest = folder / f"{tag}-{split}.json"
        output = folder / f"{tag}-{split}-out.json"
        write(manifest, dict(version=1, split=split, views=[dict(
            id="v", reference=str(src / "test/0.png"), render=str(src / "train/0.png"))]))
        raw = call([sys.executable, "-B", ROOT / "scripts/measure_image_quality.py",
                    "--manifest", manifest, "--output", output], 2 if split == "test" else 0)
        if split == "test":
            assert not output.exists()
        else:
            assert raw == output.read_bytes()
            report = json.loads(raw)
            assert report["split"] == "unverified" and report["evidence"]["held_out_verified"] is False
            digest = sha(output)
    return digest


def replay(root):
    for name in CASES:
        base = root / name
        raw, current = summary(root, name)
        assert raw == (base / "summary.json").read_bytes()
        prepared = prepare_training_dataset(base / "project/datasets/capture", base / "prepared", resolution=1)
        assert prepared["contract"]["independent_test"] is current["independentTest"]
    assert len(_SOURCE_FILES) == 18


def review(root, qt, translations, old=None):
    inputs = json.loads((root / "cases.json").read_bytes())
    assert len(inputs) == 10
    positive = inputs[2]
    unknown = [{k: v for k, v in positive.items() if k != missing} for missing in
               ("independentTest", "warnings", "schema")]
    unknown.extend([dict(positive, independentTest="true"), dict(positive, independentTest=False),
                    dict(positive, blocked=True)])
    records = inputs + unknown + [dict(inputs[0], independentTest=True),
                                  dict(inputs[8], independentTest=True),
                                  dict(positive, warnings=["camera_exif_orientation_check_decoded_pixels"]),
                                  dict(inputs[8], posePolicy="solve", sourceCounts=positive["counts"])]
    states = ["dup", "dup", "clear", "clear", "clear", "clear", "dup", "dup", "none", "none"]
    states += ["unknown"] * len(unknown) + ["dup", "none", "clear", "none"]
    catalog = json.loads((ROOT / "native/i18n/catalog.json").read_bytes())
    labels = {"dup": "记录显示，不同分组", "clear": "记录显示，跨组未发现", "unknown": "现有记录无法确认图像",
              "none": "当前分组中没有测试", "scope": "文件不同也可能", "counts": "视图分组（"}
    texts = {}
    for key, prefix in labels.items():
        (entry,) = [v for src, v in catalog.items() if src.startswith(prefix)]
        assert set(entry) == {"zh_CN", "en_US", "ja_JP"} and len(set(entry.values())) == 3
        texts[key] = entry
    cases = root.parent / "checks.json"
    write(cases, records)
    for lang in ("en_US", "ja_JP", "zh_CN"):
        def run(exe, folder):
            response = json.loads(call([exe, folder / f"workbench_{lang}.qm", cases]))
            assert len(response) == len(states) == len(records)
            return response
        current = run(qt, translations)
        if old:
            prior = run(*old)
            assert all((a["blocked"], a["decision"]) == (b["blocked"], b["decision"])
                       for a, b in zip(current, prior))
            claim = {"en_US": "test images are excluded from training and densification",
                     "zh_CN": "测试图不参与训练或增密", "ja_JP": "テスト画像は学習や高密度化に使用しません"}[lang]
            assert all(claim in r["text"] for r in prior[:10])
            assert all(claim not in r["text"] for r in current)
        for record, state, result in zip(records, states, current):
            lines = result["text"].splitlines()
            assert {s for s in ("dup", "clear", "unknown", "none") if texts[s][lang] in lines} == {state}
            assert (texts["scope"][lang] in lines) == (state != "none")
            assert (DUPLICATE in result["text"]) == (state == "dup")
            counts = texts["counts"][lang]
            for i, group in enumerate(("train", "val", "test"), 1):
                counts = counts.replace(f"%{i}", str(record["counts"][group]))
            assert counts in lines
        print(lang, len(states), "summaries OK")


def main():
    if not __debug__ or len(sys.argv) not in (3, 5):
        raise SystemExit("Use Python with assertions enabled and supply PROBE QM_DIR [OLD_PROBE OLD_QM_DIR]")
    args = [Path(p).resolve() for p in sys.argv[1:]]
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary).resolve() / "inputs"
        root.mkdir()
        rows = []
        for name in CASES:
            info, current = make(root, name)
            print(name, info["counts"], info["independentTest"], info["warnings"])
            rows.extend([info, current])
        write(root / "cases.json", rows)
        original = snapshot(root)
        digest = images(root, root.parent / "reports", "first")
        replay(root)
        review(root, args[0], args[1], args[2:])
        assert digest == images(root, root.parent / "reports", "second")
        assert snapshot(root) == original
        print(len(original), "files unchanged, RGB8 report SHA-256", digest)


if __name__ == "__main__":
    main()
