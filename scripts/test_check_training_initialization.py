"""Synthetic fixed-camera import, preparation, inspection and read-only diagnosis."""
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from PIL import Image

from native.backend import camera_dataset
from native.backend.camera_admission import admit_locked_dataset
from native.worker.canonical_training import prepare_training_dataset, load_prepared_training_dataset

ROOT = Path(__file__).resolve().parents[1]
WORKER = ROOT / "native/worker"
TOOL = ROOT / "scripts/check_training_initialization.py"
VIEWS = [("正面.png", 0., 0.), ("left A.png", -2., 0.), ("右 B.png", 2., 0.),
         ("near.png", 0., .95), ("behind.png", 0., 1.5), ("holdout.png", 0., -2.)]


def snapshot(root):
    return {p.relative_to(root).as_posix(): sha256(p.read_bytes()).hexdigest()
            for p in root.rglob("*") if p.is_file()}


def invoke(*args, env=None):
    return subprocess.run([sys.executable, "-B", *args], stdin=subprocess.DEVNULL,
                          capture_output=True, encoding="utf-8", timeout=30, env=env)


def imported(root, views=VIEWS):
    src, project = root / "colmap", root / "project"
    project.mkdir()
    (src / "images").mkdir(parents=True)
    (src / "cameras.txt").write_text("1 PINHOLE 64 48 40 40 32 24\n", encoding="ascii")
    splits, poses = {}, []
    for i, (name, x, z) in enumerate(views, 1):
        Image.new("RGB", (64, 48), (i, 80, 91)).save(src / "images" / name)
        poses.append(f"{i} 1 0 0 0 {-x} 0 {-z} 1 {name}\n\n")
        splits["images/" + name] = "test" if name == "holdout.png" else "train"
    (src / "images.txt").write_text("".join(poses), encoding="utf-8")
    points = [(0., 1.), (.12, 1.), (0., 1.1), (.25, 1.1), (0., .1), (0., -.1)]
    (src / "points3D.txt").write_text("".join(
        f"{i} {x} 0 {z} 0 0 0 0\n" for i, (x, z) in enumerate(points, 1)), encoding="ascii")
    config = {"task": "import", "repositoryRoot": str(ROOT), "projectRoot": str(project),
              "datasetRoot": str(project / "datasets"), "scene": "small",
              "cameraInput": {"adapter": "colmap", "sourcePath": str(src), "posePolicy": "locked",
                              "splitByPath": splits}}
    job = root / "job.json"
    job.write_text(json.dumps(config), encoding="utf-8")
    before = snapshot(src)
    result = invoke(WORKER / "gsw_worker.py", "--task", "import", "--config", job)
    if result.returncode or before != snapshot(src):
        raise AssertionError((result.returncode, result.stdout, result.stderr))
    return project / "datasets/small"


def inspect(root, path, data, backend="3dgs", operation="inspect"):
    request = {"schema": "gsw.initialization_request/1", "input_data_identity": data["data_identity"],
               "backend": backend, "resolution": 1, "initialization": data["initialization"]}
    req = root / f"{operation}-{backend}-request.json"
    req.write_text(json.dumps(request), encoding="utf-8")
    report = root / f"{operation}-{backend}-result.json"
    args = [WORKER / "initialization.py", "--operation", operation, "--dataset", path,
            "--request", req, "--report", report, "--expected-identity", data["data_identity"]]
    if operation == "create-version":
        args.extend(["--output-directory", root / "version"])
    proc = invoke(*args)
    return proc, json.loads(report.read_bytes()) if report.exists() else None

class InitializationDiagnosticsTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def check(self, path, identity, exit_code, backend="3dgs", lang="en_US", resolution=1):
        before = snapshot(self.root)
        options = [] if lang == "ja_JP" else ["-I"]  # -I ignores PYTHONIOENCODING
        p = invoke(*options, TOOL, "--dataset", path, "--expected-identity", identity, "--backend", backend,
                   "--resolution", str(resolution), "--language", lang,
                   env=dict(os.environ, PYTHONIOENCODING="cp932"))
        self.assertEqual(p.returncode, exit_code, p.stdout + p.stderr)
        self.assertEqual(snapshot(self.root), before)
        self.assertNotIn(str(self.root), p.stdout)
        return json.loads(p.stdout)

    def test_all_rejections_and_existing_worker_contract(self):
        path = imported(self.root)
        data = admit_locked_dataset(path)["dataset"]
        before = snapshot(path)
        prepared = self.root / "prepared"
        with self.assertRaises(camera_dataset.CameraDatasetError) as exc:
            prepare_training_dataset(path, prepared)
        self.assertEqual(exc.exception.code, "camera_no_visible_initialization")
        self.assertEqual(exc.exception.detail, data["views"][1]["view_id"])
        self.assertFalse(prepared.exists())
        for backend in ("3dgs", "2dgs"):
            proc, report = inspect(self.root, path, data, backend)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertTrue(json.loads(proc.stdout)["success"])
            self.assertEqual(report["status"], "invalid")
            self.assertEqual(report["coverage"]["any_training_view"], 4)
            deny, published = inspect(self.root, path, data, backend, "create-version")
            self.assertEqual(deny.returncode, 2)
            self.assertEqual(json.loads(deny.stderr)["code"], "initialization_not_ready")
            self.assertIsNone(published)
            self.assertFalse((self.root / "version").exists())
            for lang, marker in (("en_US", "training"), ("zh_CN", "训练"), ("ja_JP", "学習")):
                result = self.check(path, data["data_identity"], 2, backend, lang)
                self.assertEqual(result["status"], "rejected")
                self.assertIn(marker, result["message"])
                self.assertEqual(result["near"], .2)
                self.assertEqual(result["depth_unit"], "numerical_training_units")
                self.assertEqual(result["rgb_basis"], "colmap_rgb_fields")
                self.assertEqual(result["measured_rgb"], "not_verified")
                self.assertEqual(result["masks"], "not_used_by_visibility_check")
                self.assertEqual(result["point_sha256"], report["point_sha256"])
                self.assertEqual(result["training_views"], 5)
                self.assertEqual((result["any_training_view"], result["point_count"]), (4, 6))
                self.assertEqual(result["rejected_count"], 4)
                rows = result["rejected_views"]
                self.assertEqual(rows[0]["code"], exc.exception.code)
                self.assertEqual([r["image_path"] for r in rows],
                                 ["images/" + v[0] for v in VIEWS[1:5]])
                self.assertEqual([r["view_id"] for r in rows],
                                 [r["view_id"] for r in report["coverage"]["per_view"] if not r["inside_image"]])
                self.assertEqual([(r["reason"], r["nonpositive_depth"], r["positive_excluded_by_near"],
                                   r["outside_after_near"]) for r in rows],
                                 [("outside", 1, 1, 4), ("outside", 1, 1, 4),
                                  ("near", 2, 4, 0), ("behind", 6, 0, 0)])
        self.assertEqual(snapshot(path), before)
        self.assertFalse(prepared.exists())

    def test_accepted_geometry_and_reopen_preserve_artifacts(self):
        path = imported(self.root, [VIEWS[0], ("second.png", .02, 0.), ("holdout.png", 0., 1.5)])
        data = admit_locked_dataset(path)["dataset"]
        before = snapshot(path)
        prepared = self.root / "prepared"
        first = prepare_training_dataset(path, prepared, resolution=2)
        outputs = snapshot(prepared)
        for backend in ("3dgs", "2dgs"):
            result = self.check(path / "camera_dataset.json", data["data_identity"], 0, backend, resolution=2)
            self.assertEqual(result["status"], "geometry_pass_only")
            self.assertFalse(result["training_verified"])
            self.assertEqual(result["rejected_views"], [])
            coverage = first["contract"]["clipping"]["initialization_coverage"]
            self.assertEqual([v["inside_image"] for v in coverage], [4, 4])
            self.assertEqual(result["any_training_view"], 4)
            self.assertEqual(result["point_sha256"], first["contract"]["initialization"]["point_sha256"])
        self.assertEqual(prepare_training_dataset(path, prepared, resolution=2)["contract"], first["contract"])
        reopened = load_prepared_training_dataset(first["manifestPath"], path)
        self.assertEqual(reopened["input_data_identity"], data["data_identity"])
        self.assertEqual(snapshot(path), before)
        self.assertEqual(snapshot(prepared), outputs)

    def test_identity_and_changed_image_are_not_geometry_results(self):
        path = imported(self.root)
        data = admit_locked_dataset(path)["dataset"]
        image = path / data["views"][0]["image_path"]
        old = image.read_bytes()
        wrong = self.check(path, "0" * 64, 3)
        self.assertEqual(wrong["error"], "camera_data_identity_mismatch")
        Image.new("RGB", (64, 48), (201, 13, 9)).save(image)
        changed = self.check(path, data["data_identity"], 3)
        self.assertEqual(changed["error"], "camera_image_hash_mismatch")
        self.assertNotIn("rejected_views", changed)
        image.write_bytes(old)
        self.assertEqual(self.check(path, data["data_identity"], 2)["rejected_count"], 4)

    def random_data(self, bounds):
        Image.new("RGB", (16, 12)).save(self.root / "view.png")
        doc = {"schema": camera_dataset.SCHEMA, "source": {"kind": "synthetic"},
               "scale": {"status": "arbitrary"}, "normalization": {"mode": "none"},
               "initialization": {"kind": "random", "seed": 0, "count": 4, "bounds": bounds},
               "views": [{"view_id": "front", "image_path": "view.png", "split": "train",
                          "pixel_coordinates": "pixel_border",
                          "K": [[20., 0., 8.], [0., 20., 6.], [0., 0., 1.]],
                          "c2w_opencv": [[1., 0., 0., 0.], [0., 1., 0., 0.],
                                         [0., 0., 1., 0.], [0., 0., 0., 1.]]}]}
        path = self.root / "camera_dataset.json"
        camera_dataset.write_camera_dataset(doc, path)
        data = camera_dataset.load_camera_dataset(path)
        camera_dataset.write_camera_dataset(data, path)
        return data["data_identity"]

    def test_uncertain_near_is_never_counted_twice(self):
        identity = self.random_data([[-.01, -.01, .200000001], [.01, .01, .200000002]])
        with self.assertRaisesRegex(camera_dataset.CameraDatasetError, "camera_no_forward_initialization"):
            prepare_training_dataset(self.root)
        result = self.check(self.root, identity, 2)
        self.assertEqual(result["rgb_basis"], "synthetic_neutral_gray")
        row, = result["rejected_views"]
        self.assertEqual(row["code"], "camera_no_forward_initialization")
        self.assertEqual(row["near_boundary_uncertain"], 4)
        self.assertEqual(row["positive_excluded_by_near"], 4)
        self.assertEqual(row["outside_after_near"], 0)
        self.assertEqual(result["any_training_view"], 0)

    def test_missing_bounds_are_unknown(self):
        identity = self.random_data(None)
        result = self.check(self.root, identity, 2)
        self.assertEqual(result["status"], "needs_input")
        self.assertEqual(result["errors"], ["initialization_bounds_required"])
        self.assertNotIn("any_training_view", result)
        self.assertNotIn("rejected_views", result)


if __name__ == "__main__":
    unittest.main()
