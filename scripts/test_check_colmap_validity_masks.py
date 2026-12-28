"""Synthetic fixed cameras only. Never train or open user data."""
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

from PIL import Image

REPO = Path(__file__).resolve().parents[1]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def snapshot(root):
    return {p.relative_to(root).as_posix(): sha(p) for p in root.rglob("*") if p.is_file()}


def write(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
    return path


def fixture(root, kind):
    model = root / "sparse/0"
    model.mkdir(parents=True)
    (root / "masks").mkdir()
    cameras, images, points = [model / (stem + "." + kind)
                               for stem in ("cameras", "images", "points3D")]
    binary = kind == "bin"
    cameras.write_bytes(struct.pack("<QiiQQdddd", 1, 1, 1, 16, 12, 12, 12, 8, 6)
                        if binary else b"1 PINHOLE 16 12 12 12 8 6\n")
    xyz = [(-.2, -.2, 4.), (.2, -.1, 4.5), (.1, .2, 5.)]
    poses = bytearray(struct.pack("<Q", 3) if binary else b"")
    rows = []
    for i, group in enumerate(("train", "val", "test"), 1):
        name = f"{group}/画像 01.png"
        photo = root / "images" / name
        photo.parent.mkdir(parents=True)
        rgb = Image.new("RGB", (16, 12))
        rgb.putpixel((8, 6), (10*i, 23, 80))
        rgb.save(photo)
        mask = root / "masks" / f"视图 {i}.png"
        valid = Image.new("L", (16, 12), 255)
        valid.paste(0, (0, 0, 1, 12))
        valid.save(mask)
        rows.append(dict(image_path="images/" + name, source_image_id=str(i), split=group,
                         image_sha256=sha(photo), mask_path=mask.relative_to(root).as_posix(),
                         mask_sha256=sha(mask)))
        tx = (i-2)*.125
        observations = [(8+12*(x+tx)/z, 6+12*y/z, k) for k,(x,y,z) in enumerate(xyz, 1)]
        if binary:
            poses += struct.pack("<idddddddi", i, 1, 0, 0, 0, tx, 0, 0, 1)
            poses += name.encode() + b"\0" + struct.pack("<Q", len(xyz))
            for obs in observations:
                poses += struct.pack("<ddq", *obs)
        else:
            poses += f"{i} 1 0 0 0 {tx} 0 0 1 {name}\n".encode()
            poses += (" ".join(str(x) for obs in observations for x in obs) + "\n").encode()
    images.write_bytes(poses)
    cloud = bytearray(struct.pack("<Q", len(xyz)) if binary else b"")
    for k, point in enumerate(xyz, 1):
        track = (1,k-1,2,k-1,3,k-1)
        if binary:
            cloud += struct.pack("<QdddBBBdQiiiiii", k,*point,17,23,38,0.,3,*track)
        else:
            cloud += (" ".join(map(str,(k,*point,17,23,38,0.,*track)))+"\n").encode()
    points.write_bytes(cloud)
    data = dict(schema="gsw.colmap_validity_masks/1", model=cameras.relative_to(root).as_posix(),
                alignment="same_decoded_grid", cameras_sha256=sha(cameras), images_sha256=sha(images),
                views=rows)
    write(root / "mapping.json", data)
    return data


def invoke(*args):
    return subprocess.run([sys.executable, "-B", *map(str, args)], cwd=REPO, input=b"",
                          capture_output=True, timeout=30)


def imported(root, data, work, scene="example", source=None):
    work.mkdir(exist_ok=True)
    selected = (dict(sourcePath=str(source), adapter="generic_json") if source else
                dict(adapter="colmap", sourcePath=str(root / data["model"]),
                     splitByPath={row["image_path"]: row["split"] for row in data["views"]}))
    config = dict(task="import", repositoryRoot=str(REPO), projectRoot=str(work),
                  datasetRoot=str(work/"datasets"), scene=scene,
                  cameraInput=dict(selected, posePolicy="locked"))
    run = invoke("native/worker/gsw_worker.py", "--task", "import", "--config",
                 write(work / (scene+"-job.json"), config))
    if run.returncode:
        raise AssertionError((run.stdout+run.stderr).decode(errors="replace")[-1000:])
    return work/"datasets"/scene


def plan(work, managed, identity):
    request = dict(schema="gsw.training_batch_plan/1",
                   datasets=[dict(id="example", path=str(managed), data_identity=identity)],
                   matrix={"backend": ["3dgs", "2dgs"]},
                   base=dict(quality="quick", trainingSeed=17, trainOptions=dict(iterations=1000, resolution=1)),
                   initialization_policy="dataset_declared", evaluation_policy="declared_splits")
    run = invoke("native/worker/training_batch.py", "--operation", "create-plan",
                 "--request", write(work/"request.json", request), "--report", work/"receipt.json",
                 "--workspace", work, "--repository", REPO)
    if run.returncode:
        raise AssertionError((run.stdout+run.stderr).decode(errors="replace")[-1000:])
    return Path(json.loads(run.stdout.splitlines()[-1])["planPath"])

def cli(root, *extra):
    return invoke("-m", "scripts.check_colmap_validity_masks", "--root", root,
                  "--mapping", root/"mapping.json", *extra)


class ValidityChecks(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name).resolve()

    def check_status(self, root, expected, *args, error=None):
        before = snapshot(self.base)
        call = cli(root, *args)
        self.assertEqual(call.returncode, expected, call.stderr + call.stdout)
        report = json.loads(call.stdout.decode("utf-8"))
        self.assertEqual(report["status"], "hold" if expected == 3 else "rejected")
        self.assertEqual(set(report["message"]), {"en", "zh-CN", "ja"})
        for key in ("training_admitted", "fair_scoring_admitted", "masks_applied"):
            self.assertIs(report[key], False)
        if expected == 2:
            self.assertEqual(report["code"], error)
            self.assertNotIn("views", report)
            self.assertNotIn("version", report)
        self.assertNotIn(str(self.base), call.stdout.decode("utf-8"))
        self.assertEqual(snapshot(self.base), before)
        return report

    def roundtrip(self, kind):
        from native.backend.camera_admission import admit_locked_dataset
        from native.worker.canonical_training import prepare_training_dataset, training_contract
        from native.worker.training_batch import load_training_batch_plan
        root = self.base / "原始 模型"
        m = fixture(root, kind)
        source = snapshot(root)
        first = self.check_status(root, 3)
        self.assertEqual([(v["split"], v["valid_pixels"], v["invalid_pixels"]) for v in first["views"]],
                         [(s, 180, 12) for s in ("train", "val", "test")])
        work = self.base / "管理 コピー"
        managed = imported(root, m, work)
        data = admit_locked_dataset(managed, first["data_identity"])["dataset"]
        self.assertEqual([v["view_id"] for v in first["views"]], [v["view_id"] for v in data["views"]])
        self.assertFalse((managed/"masks").exists())
        self.assertFalse((managed/"mapping.json").exists())
        contract = training_contract(prepare_training_dataset(managed, resolution=1))
        self.assertEqual(contract["splits"], data["splits"])
        self.assertFalse(any("mask" in key for view in contract["views"] for key in view))
        manifest = plan(work, managed, data["data_identity"])
        old = snapshot(work)
        args = ("--expected-version", first["version"], "--managed-root")
        checked = self.check_status(root, 3, *args, managed)
        self.assertEqual(checked["managed_manifest_sha256"], sha(managed/"camera_dataset.json"))
        moved = self.base / "移動"
        shutil.copytree(work, moved)
        relocated = moved / managed.relative_to(work)
        relocated_source = self.base / "独立 資料"
        shutil.copytree(root, relocated_source)
        # Make the previous locations unavailable without erasing any inputs.
        hidden = self.base / "retained"
        root.rename(hidden)
        saved = self.base / "old-workspace"
        work.rename(saved)
        self.assertEqual(self.check_status(relocated_source, 3, *args, relocated), checked)
        self.assertEqual(snapshot(saved), old)
        self.assertEqual(snapshot(hidden), source)
        saved.rename(work)
        hidden.rename(root)
        for folder in (work, moved):
            loaded = load_training_batch_plan(folder / manifest.relative_to(work), REPO)
            self.assertEqual(loaded["state"]["status"], "ready")
            self.assertEqual([r["configuration"]["backend"] for r in loaded["plan"]["runs"]],
                             ["3dgs", "2dgs"])
            self.assertTrue(all(r["splits"] == data["splits"] for r in loaded["plan"]["runs"]))
            self.assertEqual(len(loaded["plan"]["source_fingerprints"]), 18)
            self.assertEqual(snapshot(folder), old)
        self.assertEqual(snapshot(root), source)
        return root, m, first, relocated

    def test_text_import_locked_plan_and_migration(self):
        self.roundtrip("txt")

    def test_binary_import_locked_plan_and_migration(self):
        self.roundtrip("bin")

    def test_managed_copy_requires_pin_and_matching_calibration(self):
        root = self.base / "source"
        m = fixture(root, "txt")
        managed = imported(root, m, self.base / "project")
        self.check_status(root, 2, "--managed-root", managed, error="expected_version_required")
        version = self.check_status(root, 3)["version"]
        args = ("--expected-version", version, "--managed-root")
        self.check_status(root, 2, *args, root, error="source_copy_overlap")
        self.check_status(root, 2, *args, root/"masks", error="source_copy_overlap")
        other = imported(root, m, self.base / "second", source=managed/"camera_dataset.json")
        self.check_status(root, 3, *args, other)
        receipt = other/"source/metadata_manifest.json"
        record = json.loads(receipt.read_bytes())
        record["files"][0]["split"] = "test"
        write(receipt, record)
        self.check_status(root, 2, *args, other, error="managed_receipt_mismatch")
        summary = managed/"camera_dataset_info.json"
        original = summary.read_bytes()
        altered = json.loads(original)
        altered["splits"]["val"].clear()
        write(summary, altered)
        self.check_status(root, 2, *args, managed, error="managed_summary_mismatch")
        summary.write_bytes(original)
        archive = managed / "source/camera_input" / m["model"]
        archive.write_bytes(archive.read_bytes() + b"\n")
        self.check_status(root, 2, *args, managed, error="managed_calibration_mismatch")

    def test_no_implicit_mask_or_output(self):
        root = self.base / "source"
        fixture(root, "txt")
        before = snapshot(self.base)
        self.assertEqual(invoke("-m", "scripts.check_colmap_validity_masks", "--root", root).returncode, 2)
        self.check_status(root, 2, "--output", root/"mapping.json", error="invalid_arguments")
        self.assertEqual(snapshot(self.base), before)
        self.check_status(root, 2, "--root", root, error="repeated_option")
        (root/"masks"/"extra.png").write_bytes((root/"masks"/"视图 1.png").read_bytes())
        a = self.check_status(root, 3)
        Image.new("L", (16, 12), 255).save(root/"masks"/"extra.png")
        self.assertEqual(a, self.check_status(root, 3))

    def test_explicit_view_set_and_file_identity(self):
        import copy
        root = self.base / "source"
        m = fixture(root, "bin")
        for reason, modify in (
            ("view_set_mismatch", lambda v: v.pop()),
            ("duplicate_or_ambiguous_path", lambda v: v.append(v[0])),
            ("duplicate_or_ambiguous_path", lambda v: v[1].update(mask_path=v[0]["mask_path"])),
            ("duplicate_or_ambiguous_path", lambda v: v[0].update(mask_path=v[0]["image_path"])),
            ("view_binding", lambda v: v[0].update(source_image_id="2")),
            ("invalid_view", lambda v: v[1].pop("split")),
            ("invalid_view", lambda v: v[1].update(split="unknown")),
            ("photo_hash", lambda v: v[0].update(image_sha256=v[1]["image_sha256"])),
            ("mask_hash", lambda v: v[0].update(mask_sha256="0"*64)),
            ("missing_file", lambda v: v[2].update(mask_path="masks/missing.png")),
        ):
            with self.subTest(reason=reason):
                doc = copy.deepcopy(m)
                modify(doc["views"])
                write(root/"mapping.json", doc)
                self.check_status(root, 2, error=reason)
        write(root/"mapping.json", dict(m, images_sha256="0"*64))
        self.check_status(root, 2, error="calibration_hash")
        write(root/"mapping.json", dict(m, alignment="unknown"))
        self.check_status(root, 2, error="invalid_mapping")
        write(root/"mapping.json", m)
        self.check_status(root, 3)

    def test_duplicate_key_and_transparent_grayscale(self):
        root = self.base / "source"
        m = fixture(root, "bin")
        mapping = root/"mapping.json"
        raw = mapping.read_text(encoding="utf-8")
        mapping.write_text('{"alignment":"same_decoded_grid",' + raw[1:], encoding="utf-8")
        self.check_status(root, 2, error="camera_duplicate_json_key")
        row = m["views"][1]
        path = root/row["mask_path"]
        Image.new("L", (16, 12), 255).save(path, transparency=255)
        row["mask_sha256"] = sha(path)
        write(mapping, m)
        self.check_status(root, 2, error="ambiguous_grid")

    def test_photo_grid_and_split_ambiguity(self):
        root = self.base / "source"
        m = fixture(root, "txt")
        row = m["views"][0]
        photo = root / row["image_path"]
        exif = Image.Exif()
        exif[274] = 6
        Image.new("RGB", (16, 12), (2, 4, 1)).save(photo, exif=exif)
        row["image_sha256"] = sha(photo)
        write(root/"mapping.json", m)
        self.check_status(root, 2, error="ambiguous_grid")
        photo.write_bytes((root / m["views"][1]["image_path"]).read_bytes())
        row["image_sha256"] = sha(photo)
        write(root/"mapping.json", m)
        self.check_status(root, 2, error="cross_split_duplicate")

    def test_dimensions_encoding_and_empty_mask(self):
        root = self.base / "source"
        m = fixture(root, "txt")
        row = m["views"][1]
        mask = root / row["mask_path"]
        for mode, size, color, reason in (
            ("L", (12, 16), 255, "wrong_size"),
            ("RGB", (16, 12), "white", "expected_gray8_png"),
            ("1", (16, 12), 1, "expected_gray8_png"),
            ("I;16", (16, 12), 255, "expected_gray8_png"),
            ("L", (16, 12), 1, "nonbinary_mask"),
            ("L", (16, 12), 0, "no_valid_pixels"),
        ):
            with self.subTest(mode=mode, color=color):
                Image.new(mode, size, color).save(mask)
                row["mask_sha256"] = sha(mask)
                write(root/"mapping.json", m)
                self.check_status(root, 2, error=reason)

    def test_old_receipt_does_not_rebind_split_or_mask(self):
        root = self.base / "source"
        m = fixture(root, "txt")
        first = self.check_status(root, 3)
        old = ("--expected-version", first["version"])
        for row in m["views"]:
            mask = root / row["mask_path"]
            Image.new("L", (16, 12), 255).save(mask)
            row["mask_sha256"] = sha(mask)
        self.check_status(root, 2, error="mask_hash")
        write(root/"mapping.json", m)
        self.check_status(root, 2, *old, error="version_mismatch")
        full = self.check_status(root, 3)
        self.assertEqual(full["data_identity"], first["data_identity"])
        self.assertTrue(all(v["invalid_pixels"] == 0 for v in full["views"]))
        m["views"][1]["split"] = "test"
        write(root/"mapping.json", m)
        self.check_status(root, 2, "--expected-version", full["version"], error="version_mismatch")
        self.assertNotEqual(self.check_status(root, 3)["data_identity"], full["data_identity"])

    def test_black_pixels_have_different_support_in_explicit_pair_measurement(self):
        from native.worker.image_quality_measurement import measure_image_quality
        root = self.base / "source"
        row = fixture(root, "txt")["views"][0]
        checked = self.check_status(root, 3)
        pair = dict(id="synthetic", reference=row["image_path"], render="prediction.png")
        def measure(view):
            evidence = measure_image_quality(dict(version=1, views=[view]), root)["evidence"]
            self.assertIs(evidence["held_out_verified"], False)
            return evidence["views"][0]
        for x in (0, 1):
            with Image.open(root/row["image_path"]) as image:
                self.assertEqual(image.getpixel((x, 0)), (0, 0, 0))
                image.putpixel((x, 0), (255, 255, 255))
                image.save(root/"prediction.png")
            a = measure(pair)
            b = measure(dict(pair, mask=row["mask_path"]))
            self.assertEqual(a["valid_pixels"], 192)
            self.assertAlmostEqual(a["metrics"]["mse"], 1/192)
            self.assertEqual(b["valid_pixels"], checked["views"][0]["valid_pixels"])
            self.assertEqual(b["ssim_windows"], 10)
            self.assertAlmostEqual(b["metrics"]["mse"], x/180)


if __name__ == "__main__":
    unittest.main()
