"""CPU checks using synthetic, inverse-rendered checkerboards and real CLIs."""
import copy
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

import numpy as np
from PIL import Image

from native.backend import camera_dataset as cameras, camera_undistort as tool
from native.backend.camera_admission import admit_locked_dataset


ROOT = Path(__file__).resolve().parents[2]
CLI = ROOT / "native/worker/camera_undistort.py"
GROUPS = ((-.18, .036, .002, -.0015), (.145, .028, -.0022, .0017))
ZERO = (0., 0., 0., 0.)


def forward(z, group):
    # Independent vector form with p=(p2,p1) and complex-valued rays.
    k1, k2, p1, p2 = group
    p = complex(p2, p1)
    t = abs(z)**2
    return z * (1 + t*k1 + t*t*k2 + 2*(p.conjugate()*z).real) + p*t


def checker(x, y):
    return ((np.floor(x / 16) + np.floor(y / 16)) % 2) * 255


def fixture(folder, group, explicit=False, unit="unknown", size=(192, 144)):
    """Render a distorted source by solving the inverse polynomial, no library mapper."""
    folder.mkdir()
    views = []
    for i, split in enumerate(("train", "train", "val", "test")):
        w, h = size[0] + i * 2, size[1] + i
        fx, fy, cx, cy = .94*w, 1.13*h, .46875*w, .53*h
        v, u = np.mgrid[:h, :w]
        dest = (u - cx)/fx + 1j*(v - cy)/fy
        rays = dest
        for _ in range(28):
            rays = rays + dest - forward(rays, group)
        if np.max(np.abs(forward(rays, group) - dest)) > 1.e-10:
            raise ValueError("synthetic inverse did not converge")
        board = checker(rays.real*fx + cx, rays.imag*fy + cy)
        rgb = np.stack([board, u % 256, (v + i) % 256], axis=-1).astype(np.uint8)
        path = folder / ("相机%d" % i) / "same.png"
        path.parent.mkdir()
        Image.fromarray(rgb).save(path)
        shift = .5 if i % 2 else 0
        pose = np.eye(4)
        pose[:3, :3] = [[0., -1., 0.], [1., 0., 0.], [0., 0., 1.]]
        pose[:3, 3] = [.75*i, -.3, -2.]
        view = dict(view_id="视图/%d" % i, split=split, width=w, height=h,
                    pixel_coordinates="pixel_border" if shift else "opencv_integer",
                    image_path=path.relative_to(folder).as_posix(), c2w_opencv=pose.tolist(),
                    K=[[fx, 0., cx + shift], [0., fy, cy + shift], [0., 0., 1.]],
                    projection_model="OPENCV", distortion=dict(zip(("k1", "k2", "p1", "p2"), group)))
        if explicit:
            view["output_K"] = [[fx*1.22, 0., cx + shift + 2.],
                                [0., fy*1.25, cy + shift - 1.], [0., 0., 1.]]
        views.append(view)
    source = folder / "known.json"
    source.write_text(json.dumps(dict(schema="gsw.opencv_brown4/1", pose_policy="locked",
                                     source_unit=unit, world_frame="local_right_handed", views=views),
                                 ensure_ascii=False, indent=2), encoding="utf-8")
    return source


def snapshot(directory):
    return {p.relative_to(directory).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in directory.rglob("*") if p.is_file()}


def command(script, *args, rc=0, stdin=b""):
    p = subprocess.run([sys.executable, "-B", str(script), *map(str, args)], input=stdin,
                       capture_output=True, cwd=str(ROOT), timeout=45)
    if p.returncode != rc:
        raise AssertionError((p.returncode, p.stdout, p.stderr))
    return p.stdout.decode("utf-8")


def measure(folder, group):
    """Dense independent coverage, checker and ray checks, plus known 3D controls."""
    rows = json.loads((folder / tool.RECORD).read_text(encoding="utf-8"))["views"]
    result = dict(views=len(rows), total=0, invalid=0, interior=0, wrong_checker=0,
                  max_map_error_px=0., controls=0, max_projection_error_px=0., max_ramp_error=0.)
    for row in rows:
        src, out = row["source"], row["output"]
        with Image.open(folder / out["image_path"]) as im:
            rgb = np.asarray(im)
        with Image.open(folder / row["mask"]["path"]) as im:
            mask = np.asarray(im)
        off = .5 if src["pixel_coordinates"] == "pixel_border" else 0.
        original, output = np.array(src["K"]), np.array(out["K"])
        fy, fx = original[1, 1], original[0, 0]
        cx, cy = original[:2, 2] - off
        w, h = src["width"], src["height"]
        v, u = np.mgrid[:h, :w]
        z = ((u + off - output[0, 2]) / output[0, 0]
             + 1j * (v + off - output[1, 2]) / output[1, 1])
        target = forward(z, group)
        sx, sy = target.real*fx + cx, target.imag*fy + cy
        valid = (sx >= 0) & (sx <= w - 1) & (sy >= 0) & (sy <= h - 1)
        np.testing.assert_array_equal(mask, valid.astype(np.uint8)*255)
        np.testing.assert_equal(rgb[~valid], 0)
        mx, my = tool._coordinates(u, v, *tool._parameters(src))
        result["max_map_error_px"] = max(result["max_map_error_px"], float(np.hypot(mx - sx, my - sy).max()))
        x, y = z.real*fx + cx, z.imag*fy + cy
        interior = valid & (np.abs((x + 8) % 16 - 8) > 2.) & (np.abs((y + 8) % 16 - 8) > 2.)
        result["total"] += int(mask.size)
        result["invalid"] += int((~valid).sum())
        result["interior"] += int(interior.sum())
        result["wrong_checker"] += int(np.count_nonzero(rgb[interior, 0] != checker(x, y)[interior]))
        ramp = valid & (sx < 254)
        result["max_ramp_error"] = max(result["max_ramp_error"], float(abs(rgb[ramp, 1] - sx[ramp]).max()))
        if (folder / cameras.MANIFEST_NAME).exists():
            dataset = admit_locked_dataset(folder)["dataset"]
            canonical = next(view for view in dataset["views"] if view["view_id"] == out["view_id"])
            pose = np.asarray(src["c2w_opencv"])
            rays = np.array([[a, b, 1.] for a in (-.24, -.1, 0., .18) for b in (-.16, 0., .2)])
            world = (rays * 2.4) @ pose[:3, :3].T + pose[:3, 3]
            world *= dataset["scale"]["meters_per_unit"] or 1.
            uv = np.array(cameras.project_points(canonical, world.tolist(), "opencv_integer"))[:, :2]
            expected = (rays @ output.T)[:, :2] - off
            result["controls"] += len(rays)
            result["max_projection_error_px"] = max(result["max_projection_error_px"],
                                                    float(np.linalg.norm(uv - expected, axis=1).max()))
    return result


def worker_import(folder, project, result):
    project.mkdir()
    config = project / "job.json"
    dataset = project / "datasets/capture"
    config.write_text(json.dumps({"task": "import", "repositoryRoot": str(ROOT),
                                  "projectRoot": str(project), "datasetRoot": str(project / "datasets"),
                                  "scene": "capture", "cameraInput": {"adapter": "generic_json",
                                  "sourcePath": str(folder / cameras.MANIFEST_NAME),
                                  "posePolicy": "locked"}}), encoding="utf-8")
    log = command(ROOT / "native/worker/gsw_worker.py", "--task", "import", "--config", config)
    reopened = admit_locked_dataset(dataset, expected_identity=result["data_identity"])["dataset"]
    summary = json.loads(command(ROOT / "native/worker/training_reconstruction_summary.py",
                                 "--backend-root", ROOT, "--dataset", dataset, "--pose-policy", "locked"))
    if (summary["blocked"] or summary["effectiveRunColmap"] or (dataset / "sparse").exists()
            or summary["cameraDataset"]["splits"] != result["splits"] or "[worker-camera-dataset]" not in log):
        raise AssertionError((summary, log))
    for item in reopened["source"]["files"]:
        archived = dataset / "source/camera_input" / item["path"]
        if archived.read_bytes() != (folder / item["path"]).read_bytes():
            raise AssertionError(item["path"])
    return summary, log


class UndistortTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.out = self.root / "准备 1"

    def test_analytic_two_lenses_and_real_worker(self):
        for index, group in enumerate(GROUPS):
            with self.subTest(index=index):
                source = fixture(self.root / str(index), group, explicit=bool(index),
                                 unit="cm" if index else "unknown")
                old = snapshot(source.parent)
                policy = "explicit-k" if index else "keep-k"
                folder = self.root / ("导出%d" % index)
                result = json.loads(command(CLI, "--source", source, "--policy", policy,
                                            "--output-directory", folder))
                self.assertEqual(result["scope"], "locked_import")
                self.assertEqual(result["invalid_pixels"], 0)
                self.assertEqual(result["splits"], {"train": ["视图/0", "视图/1"],
                                                     "val": ["视图/2"], "test": ["视图/3"]})
                moved = folder.rename(self.root / ("移動%d" % index))
                check = json.loads(command(CLI, "--verify", moved, "--expected-version", result["version"]))
                self.assertEqual(check, result)
                data = admit_locked_dataset(moved, result["data_identity"])["dataset"]
                self.assertEqual(data["scale"]["meters_per_unit"], .01 if index else None)
                self.assertIsNone(data["source"]["crs"])
                self.assertEqual(data["data_version"], result["version"])
                for src, view in zip(json.loads(source.read_text(encoding="utf-8"))["views"], data["views"]):
                    self.assertEqual(view["source_c2w_opencv"], src["c2w_opencv"])
                    self.assertEqual(view["source_K"], src.get("output_K", src["K"]))
                    self.assertEqual(view["projection_model"], "PINHOLE")
                    self.assertEqual(view["distortion"], [])
                    self.assertTrue(view["undistorted"])
                    self.assertEqual((view["width"], view["height"]), (src["width"], src["height"]))
                    self.assertFalse(os.path.samefile(source.parent / src["image_path"], moved / view["image_path"]))
                stats = measure(moved, group)
                self.assertLess(stats["max_projection_error_px"], 1.e-10)
                self.assertLess(stats["max_map_error_px"], 1.e-10)
                self.assertLessEqual(stats["max_ramp_error"], .500001)
                self.assertGreater(stats["interior"], 50000)
                self.assertEqual(stats["wrong_checker"], 0)
                self.assertEqual(stats["controls"], 48)
                worker_import(moved, self.root / ("project%d" % index), result)
                self.assertEqual(snapshot(source.parent), old)

    def test_partial_coverage_withholds_whole_manifest_and_verifies_mask(self):
        source = fixture(self.root / "src", GROUPS[1])
        result = json.loads(command(CLI, "--source", source, "--policy", "keep-k",
                                    "--output-directory", self.out))
        self.assertEqual(result["scope"], "masked_export_only")
        self.assertIsNone(result["data_identity"])
        self.assertGreater(result["invalid_pixels"], 0)
        stats = measure(self.out, GROUPS[1])
        self.assertEqual(stats["invalid"], result["invalid_pixels"])
        self.assertEqual(stats["wrong_checker"], 0)
        self.assertLessEqual(stats["max_ramp_error"], .500001)
        self.assertFalse((self.out / cameras.MANIFEST_NAME).exists())
        for path in (self.out, self.out / tool.RECORD, self.out / tool.CALIBRATION):
            with self.assertRaises(cameras.CameraDatasetError):
                admit_locked_dataset(path)
        tool.verify(self.out, result["version"])
        mask = self.out / "validity/v00000000.png"
        with Image.open(mask) as im:
            size = im.size
        Image.new("L", size, 255).save(mask)
        with self.assertRaisesRegex(ValueError, "record_mismatch"):
            tool.verify(self.out, result["version"])

    def test_zero_identity_including_edges_and_black_pixels(self):
        source = fixture(self.root / "src", ZERO, size=(90, 65))
        result = tool.prepare(source, self.out, "keep-k")
        self.assertEqual(result["invalid_pixels"], 0)
        rows = json.loads((self.out / tool.RECORD).read_text(encoding="utf-8"))["views"]
        for row in rows:
            with Image.open(source.parent / row["source"]["image_path"]) as src, \
                    Image.open(self.out / row["output"]["image_path"]) as dst:
                self.assertEqual(src.tobytes(), dst.tobytes())
        self.assertEqual(tool.prepare(source, self.root / "again", "keep-k"), result)

    def test_reject_invalid_inputs_and_never_relax_default_adapter(self):
        source = fixture(self.root / "src", GROUPS[0])
        original = json.loads(source.read_text(encoding="utf-8"))
        with self.assertRaisesRegex(ValueError, "unsupported_schema"):
            cameras.load_camera_dataset(source)
        generic = dict(original, schema=cameras.SCHEMA)
        source.write_text(json.dumps(generic), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "unsupported_projection"):
            cameras.load_camera_dataset(source)
        generic = copy.deepcopy(generic)
        generic["views"][0].update(projection_model="PINHOLE", distortion=list(GROUPS[0]))
        source.write_text(json.dumps(generic), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "unsupported_distortion"):
            cameras.load_camera_dataset(source)
        for key in (*original["views"][0], "k1", "k2", "p1", "p2"):
            doc = copy.deepcopy(original)
            v = doc["views"][0]
            del (v if key in v else v["distortion"])[key]
            with self.subTest(missing=key):
                self.reject(source, doc)
        for change in ({"projection_model": "OPENCV_FISHEYE"}, {"split": "holdout"},
                       {"pixel_coordinates": "unknown"}, {"width": 193}, {"height": True},
                       {"image_path": "../elsewhere.png"}, {"image_path": "a\\b.png"},
                       {"view_id": "视图/1"}, {"image_path": "相机1/same.png"},
                       {"K": [[10., 1.e-14, 8], [0, 22, 10], [0, 0, 1]]},
                       {"distortion": dict(k1=-1., k2=0, p1=0, p2=0)},
                       {"distortion": dict(k1=0, k2=0, p1=0, p2=0, k3=0)},
                       {"distortion": dict(k1=float("nan"), k2=0, p1=0, p2=0)},
                       {"distortion": dict(k1=False, k2=0, p1=0, p2=0)},
                       {"c2w_opencv": np.zeros((4, 4)).tolist()}, {"output_K": np.eye(3).tolist()}):
            doc = copy.deepcopy(original)
            doc["views"][0].update(change)
            with self.subTest(change=change):
                self.reject(source, doc)
        for change in ({"source_unit": "ft"}, {"pose_policy": "solve"}, {"crs": "EPSG:4326"}):
            self.reject(source, dict(original, **change))
        self.reject(source, original, "explicit-k")
        self.reject(source, original, "guess")
        source.write_text('{"schema":1,"schema":2}', encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "duplicate_json_key"):
            tool.prepare(source, self.out, "keep-k")

    def reject(self, source, doc, policy="keep-k"):
        source.write_text(json.dumps(doc), encoding="utf-8")
        with self.assertRaises(ValueError):
            tool.prepare(source, self.out, policy)
        self.assertFalse(self.out.exists())

    def test_inspect_then_prepare_honors_checked_selection(self):
        for i, (group, policy) in enumerate(((GROUPS[0], "keep-k"), (GROUPS[1], "keep-k"),
                                             (GROUPS[1], "explicit-k"))):
            source = fixture(self.root / str(i), group, policy == "explicit-k", "cm")
            target = self.root / ("导出 %d" % i)
            args = ["--photo-root", source.parent, "--output-directory", target, "--policy", policy]
            before = snapshot(self.root)
            check = json.loads(command(CLI, "--inspect", source, *args))
            self.assertEqual(before, snapshot(self.root))
            self.assertFalse(target.exists())
            self.assertEqual(check["scope"], "inspection")
            self.assertEqual(check["source_unit"], "cm")
            self.assertRegex(check["plan"], "^[0-9a-f]{128}$")
            receipt = json.loads(command(CLI, "--source", source, *args, "--expected-plan", check["plan"]))
            self.assertEqual(receipt["scope"], "masked_export_only" if i == 1 else "locked_import")
            self.assertEqual((target / cameras.MANIFEST_NAME).exists(), i != 1)
            saved = json.loads((target / tool.RECORD).read_bytes())["views"]
            self.assertEqual(len(check["views"]), len(saved))
            for row, result in zip(check["views"], saved):
                v = result["source"]
                k = v.get("output_K", v["K"])
                self.assertEqual(row, [v["view_id"], v["split"], v["image_path"], v["width"],
                                       v["height"], v["pixel_coordinates"], k[0][0], k[1][1],
                                       k[0][2], k[1][2], v["width"]*v["height"]-result["invalid_pixels"]])

    def test_inspection_binds_photo_bytes_calibration_and_destination(self):
        source = fixture(self.root / "src", GROUPS[0])
        checked = tool.inspect_inputs(source, self.out, "keep-k", source.parent)
        before = source.read_bytes()
        def stale(target):
            with self.assertRaisesRegex(ValueError, "undistort_selection_changed"):
                tool.prepare(source, target, "keep-k", photo_root=source.parent,
                             expected_plan=checked["plan"])
            self.assertFalse(target.exists())
        stale(self.root / "other")
        source.write_bytes(before + b"\n")
        stale(self.out)
        source.write_bytes(before)
        # Same name and dimensions alone cannot establish provenance.
        photo = source.parent / "相机3/same.png"
        data = photo.read_bytes()
        with Image.open(photo) as image:
            image.load()
            image.putpixel((12, 12), (1, 2, 3))
            image.save(photo)
        changed = snapshot(source.parent)
        stale(self.out)
        self.assertEqual(snapshot(source.parent), changed)
        self.assertEqual(list(self.root.iterdir()), [source.parent])
        photo.write_bytes(data)
        self.out.mkdir()
        with self.assertRaisesRegex(ValueError, "undistort_destination_not_fresh"):
            tool.prepare(source, self.out, "keep-k", photo_root=source.parent, expected_plan=checked["plan"])
        self.assertEqual(list(self.out.iterdir()), [])

    def test_inspection_mismatch_cancel_and_missing_pair(self):
        source = fixture(self.root / "src", GROUPS[0])
        before = snapshot(self.root)
        args = ["--output-directory", self.out, "--policy", "keep-k"]
        self.assertIn("undistort_photo_root_mismatch", command(
            CLI, "--inspect", source, *args, "--photo-root", self.root, rc=2))
        self.assertIn("camera_import_cancelled", command(
            CLI, "--inspect", source, *args, "--photo-root", source.parent, stdin=b"cancel\n", rc=130))
        for extra in (["--photo-root", source.parent], ["--expected-plan", "0"*128],
                      ["--photo-root", source.parent, "--expected-plan", "0"*127]):
            self.assertIn("undistort_plan_required", command(CLI, "--source", source, *args, *extra, rc=2))
        self.assertEqual(before, snapshot(self.root))
        self.assertFalse(self.out.exists())

    def test_cancel_pipe_and_after_writing_first_file(self):
        source = fixture(self.root / "src", GROUPS[0])
        old = snapshot(self.root)
        self.assertIn("camera_import_cancelled", command(CLI, "--source", source,
                      "--policy", "keep-k", "--output-directory", self.out, stdin=b"cancel\n", rc=130))
        self.assertEqual(snapshot(self.root), old)
        stages = []

        def cancel():
            stages.extend(self.root.glob("*/rectified/v00000000.png"))
            return bool(stages)

        with self.assertRaisesRegex(ValueError, "camera_import_cancelled"):
            tool.prepare(source, self.out, "keep-k", cancel)
        self.assertTrue(stages)
        self.assertEqual(snapshot(self.root), old)
        self.assertEqual(list(self.root.iterdir()), [source.parent])

    def test_underflow_and_inexact_integer_cannot_silently_change_calibration(self):
        source = fixture(self.root / "src", GROUPS[0])
        doc = json.loads(source.read_text(encoding="utf-8"))
        doc["views"][0]["K"][0][1] = "tiny"
        source.write_text(json.dumps(doc).replace('"tiny"', '1e-400'), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "numeric_range"):
            tool.prepare(source, self.out, "keep-k")
        doc["views"][0]["K"][0][1] = 0
        doc["views"][0]["c2w_opencv"][0][3] = 2**53 + 1
        self.reject(source, doc)

    def test_fresh_destination_and_explicit_policy(self):
        source = fixture(self.root / "src", GROUPS[0])
        old = snapshot(source.parent)
        self.out.mkdir()
        marker = self.out / "existing.txt"
        marker.write_bytes(b"existing")
        for path in (self.out, source.parent / "new", source):
            with self.assertRaises(ValueError):
                tool.prepare(source, path, "keep-k")
        self.assertEqual(marker.read_bytes(), b"existing")
        command(CLI, "--source", source, "--output-directory", self.root / "no-policy", rc=2)
        self.assertFalse((self.root / "no-policy").exists())
        self.assertEqual(snapshot(source.parent), old)

    def test_reopen_detects_changed_record_version_image_and_calibration(self):
        source = fixture(self.root / "src", GROUPS[0])
        result = tool.prepare(source, self.out, "keep-k")
        with self.assertRaisesRegex(ValueError, "version_mismatch"):
            tool.verify(self.out, "0"*64)
        with self.assertRaisesRegex(ValueError, "identity_mismatch"):
            admit_locked_dataset(self.out, "0"*64)
        for name in (tool.CALIBRATION, cameras.MANIFEST_NAME, tool.RECORD, "rectified/v00000003.png"):
            path = self.out / name
            raw = path.read_bytes()
            if name.endswith(".png"):
                path.write_bytes(raw + b"changed")
            else:
                content = json.loads(raw)
                content["views"][0]["split"] = "test"
                path.write_text(json.dumps(content), encoding="utf-8")
            with self.subTest(path=name), self.assertRaises(ValueError):
                tool.verify(self.out, result["version"])
            path.write_bytes(raw)
        self.assertEqual(tool.verify(self.out, result["version"]), result)

    def test_reject_rotated_or_transparent_input_and_duplicate_holdout(self):
        source = fixture(self.root / "src", GROUPS[0])
        path = source.parent / "相机0/same.png"
        im = Image.new("RGB", (192, 144), (100, 123, 67))
        exif = Image.Exif()
        exif[274] = 6
        im.save(path, "JPEG", exif=exif)
        with self.assertRaisesRegex(ValueError, "image_encoding"):
            tool.prepare(source, self.out, "keep-k")
        im.convert("RGBA").save(path)
        with self.assertRaisesRegex(ValueError, "image_encoding"):
            tool.prepare(source, self.out, "keep-k")
        im.save(path, "JPEG")
        self.assertEqual(tool.prepare(source, self.root / "jpeg", "keep-k")["invalid_pixels"], 0)
        shutil.copyfile(path, source.parent / "相机3/same.png")
        with self.assertRaisesRegex(ValueError, "cross_split"):
            tool.prepare(source, self.out, "keep-k")
        self.assertFalse(self.out.exists())

    def test_single_invalid_holdout_blocks_entire_locked_manifest(self):
        source = fixture(self.root / "src", GROUPS[0])
        doc = json.loads(source.read_text(encoding="utf-8"))
        doc["views"][-1]["distortion"] = dict(zip(("k1", "k2", "p1", "p2"), GROUPS[1]))
        source.write_text(json.dumps(doc), encoding="utf-8")
        result = tool.prepare(source, self.out, "keep-k")
        self.assertEqual(result["scope"], "masked_export_only")
        self.assertEqual(result["splits"]["test"], ["视图/3"])
        self.assertFalse((self.out / cameras.MANIFEST_NAME).exists())

    @unittest.skipIf(os.name == "nt", "symlink creation may need Windows privileges")
    def test_links_and_hard_link_aliases_rejected(self):
        source = fixture(self.root / "src", GROUPS[0])
        path = source.parent / "相机0/same.png"
        moved = path.rename(self.root / "outside.png")
        path.symlink_to(moved)
        with self.assertRaisesRegex(ValueError, "unsafe_file"):
            tool.prepare(source, self.out, "keep-k")
        path.unlink()
        os.link(source.parent / "相机1/same.png", path)
        doc = json.loads(source.read_text(encoding="utf-8"))
        doc["views"][0].update(width=194, height=145)
        self.reject(source, doc)
        self.assertFalse(self.out.exists())

    def test_source_change_during_conversion_aborts_publication(self):
        source = fixture(self.root / "src", GROUPS[0])
        edits = []

        def edit():
            if not edits and list(self.root.glob("*/rectified/v00000000.png")):
                path = source.parent / "相机0/same.png"
                edits.append(path)
                path.write_bytes(path.read_bytes() + b"external edit")
            return False

        with self.assertRaisesRegex(ValueError, "camera_image_hash_mismatch"):
            tool.prepare(source, self.out, "keep-k", edit)
        self.assertTrue(edits)
        self.assertEqual(list(self.root.iterdir()), [source.parent])


if __name__ == "__main__":
    unittest.main()
