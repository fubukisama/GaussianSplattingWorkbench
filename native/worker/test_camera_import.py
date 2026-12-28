"""Known-camera import through the owned worker CLI and real transactions."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import shutil
import sys
import tempfile
import unittest

from PIL import Image

from native.backend.camera_dataset import load_camera_dataset, project_points


class CameraImportTests(unittest.TestCase):
    def setUp(self):
        base = Path("D:/Codex/qa-camera-import-p0")
        base.mkdir(parents=True, exist_ok=True)
        self.temporary = tempfile.TemporaryDirectory(dir=base)
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name).resolve()
        self.repository = Path(__file__).resolve().parents[2]
        self.source = self.root / "source"
        self.source.mkdir()
        self.project = self.root / "project"
        self.project.mkdir()
        self.final = self.project / "datasets" / "capture"
        for index, split in enumerate(("train", "val", "test")):
            path = self.source / split / "same.png"
            path.parent.mkdir()
            Image.new("RGB", (12 + index, 8 + index), (10 + index, 20, 30)).save(path)
            pose = [[1., 0., 0., float(index)], [0., 1., 0., 0.],
                    [0., 0., 1., 0.], [0., 0., 0., 1.]]
            (self.source / ("transforms_" + split + ".json")).write_text(json.dumps({
                "camera_angle_x": .7, "frames": [{"file_path": split + "/same", "transform_matrix": pose}]}),
                encoding="utf-8")
        # Incidental/broken SfM must never supersede explicit fixed cameras.
        (self.source / "sparse/0").mkdir(parents=True)
        (self.source / "sparse/0/cameras.bin").write_bytes(b"not a reconstruction")

    def config(self, **extra):
        config = {"task": "import", "repositoryRoot": str(self.repository),
                  "projectRoot": str(self.project), "datasetRoot": str(self.project / "datasets"),
                  "scene": "capture", "cameraInput": {"adapter": "blender_transforms",
                  "sourcePath": str(self.source), "posePolicy": "locked"}}
        config.update(extra)
        path = self.root / "job.json"
        path.write_text(json.dumps(config), encoding="utf-8")
        return path

    def worker(self, path, task="import", cancel=False):
        process = subprocess.Popen([sys.executable, "-B", str(self.repository / "native/worker/gsw_worker.py"),
                                    "--task", task, "--config", str(path)], cwd=str(self.root),
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   text=True, encoding="utf-8", errors="replace",
                                   creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        self.addCleanup(lambda: process.kill() if process.poll() is None else None)
        if cancel:
            process.stdin.write("cancel\n")
            process.stdin.flush()
        # Keep stdin open. A finished import must not wait for the desktop to
        # close its control pipe before the worker exits.
        process.wait(timeout=30)
        process.stdin.close()
        stdout, stderr = process.stdout.read(), process.stderr.read()
        process.stdout.close()
        process.stderr.close()
        return process.returncode, stdout + stderr

    def test_metadata_collision_does_not_publish_over_verified_image_or_old_dataset(self):
        # Blender explicitly references an image decoded by content. The file
        # must not be replaced by the managed summary after image validation.
        image = self.source / "camera_dataset_info.json"
        original = (self.source / "train/same.png").read_bytes()
        image.write_bytes(original)
        manifest = self.source / "transforms_train.json"
        doc = json.loads(manifest.read_text(encoding="utf-8"))
        doc["frames"][0]["file_path"] = image.name
        manifest.write_text(json.dumps(doc), encoding="utf-8")
        self.final.mkdir(parents=True)
        marker = self.final / "old-project-data.txt"
        marker.write_bytes(b"keep")
        code, log = self.worker(self.config(overwrite=True))
        self.assertEqual(code, 1, log)
        self.assertIn("camera_invalid_output_path", log)
        self.assertEqual(marker.read_bytes(), b"keep")
        self.assertEqual(image.read_bytes(), original)
        self.assertFalse((self.final / "camera_dataset.json").exists())

    def test_overwrite_protects_files_referenced_by_an_external_camera_manifest(self):
        from native.backend.camera_admission import admit_locked_dataset

        root = self.final.parent
        for conflict in ("left", "right", "points", "empty", "calibration", None):
            with self.subTest(conflict=conflict):
                scene = "capture_" + (conflict or "safe")
                old = root / scene
                old.mkdir(parents=True)
                marker = old / "original.txt"
                marker.write_bytes(b"keep")
                # Similar directory prefixes and identical basenames are legal.
                sibling = root / (scene + "_other")
                inside = "points" if conflict == "empty" else conflict
                paths = {key: (old if key == inside else sibling) / name for key, name in (
                    ("left", "左 照片/同名.png"), ("right", "右 画像/同名.png"),
                    ("points", "初期 点.txt"), ("calibration", "校正.json"))}
                for path in paths.values():
                    path.parent.mkdir(parents=True, exist_ok=True)
                for index, key in enumerate(("left", "right")):
                    Image.new("RGB", (12, 8), (index, 20, 30)).save(paths[key])
                empty = conflict == "empty"
                paths["points"].write_bytes(b"# Number of points: 0\n" if empty else b"1 0 0 2 255 0 0 0\n")
                paths["calibration"].write_bytes(b'{"f":14}')
                names = {key: path.relative_to(root).as_posix() for key, path in paths.items()}
                manifest = root / (scene + " 相机.json")
                manifest.write_text(json.dumps({
                    "schema": "gsw.camera_dataset/1",
                    "views": [{"image_path": names[key], "K": [[14, 0, 6], [0, 15, 4], [0, 0, 1]],
                               "c2w_opencv": [[1, 0, 0, i], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]}
                              for i, key in enumerate(("left", "right"))],
                    "initialization": {"kind": "sfm_sparse" if empty else "external_point_cloud",
                                       "format": "colmap_txt", "path": names["points"]},
                    "source": {"files": [{"path": names["calibration"],
                                          "sha256": hashlib.sha256(paths["calibration"].read_bytes()).hexdigest()}]}
                }, ensure_ascii=False), encoding="utf-8")
                settings = {"sourcePath": str(manifest), "adapter": "generic_json", "posePolicy": "locked"}
                expected = load_camera_dataset(manifest)
                originals = {path: path.read_bytes() for path in [manifest, *paths.values()]}
                code, log = self.worker(self.config(scene=scene, cameraInput=settings, overwrite=True))
                if conflict:
                    self.assertEqual(code, 1, log)
                    self.assertIn("camera_invalid_output_path", log)
                    self.assertIn(names[inside], log)
                    self.assertNotIn("[worker-camera-dataset]", log)
                    self.assertEqual(marker.read_bytes(), b"keep")
                    self.assertFalse((old / "camera_dataset.json").exists())
                    scene += "_retry"
                    code, log = self.worker(self.config(scene=scene, cameraInput=settings))
                self.assertEqual(code, 0, log)
                self.assertEqual(admit_locked_dataset(root / scene, expected["data_identity"])["dataset"], expected)
                for path, original in originals.items():
                    self.assertEqual(path.read_bytes(), original)

    def test_managed_names_are_compared_per_directory_without_renaming(self):
        from native.backend.camera_dataset import CameraDatasetError
        from native.worker.camera_import import _claim_output
        paths = {}

        def claim(name):
            _claim_output(paths, name, "camera_invalid_output_path")

        for name in ("照片/同名.png", "旅の写真/同名.png", "Album/A.png", "café.png",
                     "source/metadata_manifest.json", "sub/metadata_manifest.json",
                     "Straße.png", "STRASSE.png", "COM10.png", "子/CONCERT.png"):
            claim(name)
        for name in ("Album/a.png", "album/B.png", "cafe\u0301.png", "source/METADATA_MANIFEST.JSON",
                     "source/metadata_manifest.json/photo.png", "Album", "A./b.png", "A /b.png",
                     "NUL.png", "aux/one.png", "COM¹.txt", "lpt9", "x?.png", "a:b", "../x"):
            with self.subTest(name=name), self.assertRaises(CameraDatasetError):
                claim(name)

    def test_locked_import_copies_nested_holdouts_independently_and_preserves_source_bytes(self):
        source_hashes = {path.relative_to(self.source).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                         for path in self.source.rglob("*") if path.is_file()}
        code, log = self.worker(self.config())
        self.assertEqual(code, 0, log)
        dataset = load_camera_dataset(self.final)
        self.assertEqual({key: len(value) for key, value in dataset["splits"].items()},
                         {"train": 1, "val": 1, "test": 1})
        self.assertEqual(dataset["pose_policy"], "locked")
        for view in dataset["views"]:
            destination = self.final / view["image_path"]
            source = self.source / view["image_path"]
            self.assertEqual(destination.read_bytes(), source.read_bytes())
            self.assertFalse(os.path.samefile(source, destination))
        info = json.loads((self.final / "camera_dataset_info.json").read_text(encoding="utf-8"))
        self.assertEqual(info["counts"], {"train": 1, "val": 1, "test": 1})
        self.assertEqual(info["dataIdentity"], dataset["data_identity"])
        self.assertEqual(info["posePolicy"], "locked")
        self.assertIn("[worker-camera-dataset]", log)
        self.assertEqual(source_hashes, {path.relative_to(self.source).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                                       for path in self.source.rglob("*") if path.is_file()})
        self.assertFalse((self.final / "sparse").exists())

    def test_orientation_warning_is_once_per_import_and_only_in_summary(self):
        warning = "camera_exif_orientation_check_decoded_pixels"
        for scene, tags in (("upright", (1, None, None)), ("mixed", (1, 3, 6))):
            with self.subTest(scene=scene):
                images = {}
                for index, (split, tag) in enumerate(zip(("train", "val", "test"), tags)):
                    path = self.source / split / "same.png"
                    if tag:
                        exif = Image.Exif()
                        exif[274] = tag
                        Image.new("RGB", (12 + index, 8 + index), (index, 20, 30)).save(path, exif=exif)
                    images[path.relative_to(self.source)] = path.read_bytes()
                code, log = self.worker(self.config(scene=scene))
                self.assertEqual(code, 0, log)
                final = self.final.parent / scene
                info = json.loads((final / "camera_dataset_info.json").read_bytes())
                dataset = load_camera_dataset(final)
                expected = [warning] if scene == "mixed" else []
                self.assertEqual(info["warnings"], expected)
                self.assertEqual(log.count(warning), len(expected))
                self.assertEqual(log.count("Warning: Check EXIF orientation"), len(expected))
                self.assertEqual(dataset["warnings"], [])
                self.assertTrue(info["independentTest"])
                self.assertEqual(info["dataIdentity"], dataset["data_identity"])
                for name, original in images.items():
                    self.assertEqual((self.source / name).read_bytes(), original)
                    self.assertEqual((final / name).read_bytes(), original)

    def test_high_bit_depth_advisory_preserves_originals_and_separate_orientation_warning(self):
        depth = "camera_high_bit_depth_check_training_pixels"
        orientation = "camera_exif_orientation_check_decoded_pixels"
        for scene, rotated in (("first", 0), ("last", 2)):
            with self.subTest(scene=scene):
                originals = {}
                for i, split in enumerate(("train", "val", "test")):
                    path = self.source / split / "same.png"
                    size = (12 + i, 8 + i)
                    if i == rotated:
                        exif = Image.Exif()
                        exif[274] = 3
                        Image.new("RGB", size, (20, 45, 17)).save(path, exif=exif)
                    else:
                        Image.new("I;16", size, 4625 + i).save(path)
                    originals[path.relative_to(self.source)] = path.read_bytes()
                code, log = self.worker(self.config(scene=scene))
                self.assertEqual(code, 0, log)
                final = self.final.parent / scene
                info = json.loads((final / "camera_dataset_info.json").read_bytes())
                data = load_camera_dataset(final)
                self.assertEqual(info["warnings"], [orientation, depth])
                self.assertEqual(log.count(depth), 1)
                self.assertEqual(log.count("Warning: High bit depth"), 1)
                self.assertEqual(data["warnings"], [])
                self.assertTrue(info["independentTest"])
                self.assertEqual(data["data_identity"], info["dataIdentity"])
                for name, original in originals.items():
                    self.assertEqual((self.source / name).read_bytes(), original)
                    self.assertEqual((final / name).read_bytes(), original)

    def test_orientation_advisory_preserves_duplicate_holdout_diagnostic(self):
        exif = Image.Exif()
        exif[274] = 3
        image = self.source / "train/same.png"
        Image.new("RGB", (12, 8)).save(image, exif=exif)
        (self.source / "test/same.png").write_bytes(image.read_bytes())
        code, log = self.worker(self.config())
        self.assertEqual(code, 0, log)
        dataset = load_camera_dataset(self.final)
        info = json.loads((self.final / "camera_dataset_info.json").read_bytes())
        duplicate = "camera_cross_split_duplicate_content"
        self.assertEqual([item["code"] for item in dataset["warnings"]], [duplicate])
        self.assertEqual(info["warnings"], [duplicate, "camera_exif_orientation_check_decoded_pixels"])
        self.assertFalse(info["independentTest"])
        self.assertFalse(dataset["independent_test"])

    def calibrated_json(self, name, width=12):
        source = self.source / name
        view = {"image_path": "train/same.png", "width": width, "height": 8,
                "K": [[8., 0., 2.5], [0., 12., 1.5], [0., 0., 1.]],
                "pixel_coordinates": "opencv_integer",
                "w2c_opencv": [[0., -1., 0., 4.], [1., 0., 0., -2.],
                               [0., 0., 1., -6.], [0., 0., 0., 1.]]}
        source.write_text(json.dumps({"schema": "gsw.camera_dataset/1", "views": [view]}), encoding="utf-8")
        return source

    def test_auto_uses_selected_camera_schema_before_blender_names(self):
        for scene in ("calibrated", "train"):
            with self.subTest(scene=scene):
                source = self.calibrated_json("transforms_" + scene + ".json")
                raw = source.read_bytes()
                code, log = self.worker(self.config(scene=scene, cameraInput={
                    "adapter": "auto", "posePolicy": "locked", "sourcePath": str(source)}))
                self.assertEqual(code, 0, log)
                final = self.final.parent / scene
                reopened = load_camera_dataset(final)
                self.assertEqual(reopened["source"]["adapter"], "generic_json")
                self.assertEqual(len(reopened["views"]), 1)
                view = reopened["views"][0]
                self.assertEqual(view["K"], [[8., 0., 3.], [0., 12., 2.], [0., 0., 1.]])
                self.assertEqual(view["c2w_opencv"], [[0., 1., 0., 2.], [-1., 0., 0., 4.],
                                                       [0., 0., 1., 6.], [0., 0., 0., 1.]])
                self.assertEqual(project_points(view, [[3., 3., 10.]]), [[5., 5., 4.]])
                archive = final / "source/camera_input"
                self.assertEqual([p.name for p in archive.iterdir()], [source.name])
                self.assertEqual((archive / source.name).read_bytes(), raw)
                self.assertEqual(source.read_bytes(), raw)

    def test_invalid_selected_calibration_cannot_replace_dataset_with_neighboring_views(self):
        source = self.calibrated_json("transforms_calibrated.json", width=15)
        self.final.mkdir(parents=True)
        marker = self.final / "old.txt"
        marker.write_bytes(b"keep")
        code, log = self.worker(self.config(overwrite=True, cameraInput={
            "adapter": "auto", "posePolicy": "locked", "sourcePath": str(source)}))
        self.assertEqual(code, 1, log)
        self.assertIn("camera_image_dimensions_mismatch", log)
        self.assertEqual(marker.read_bytes(), b"keep")
        self.assertFalse((self.final / "camera_dataset.json").exists())

    def test_unrelated_json_cannot_select_neighboring_blender_splits(self):
        source = self.source / "transforms_backup.json"
        source.write_text('{"frames":[]}', encoding="utf-8")
        for adapter in ("auto", "blender_transforms"):
            with self.subTest(adapter=adapter):
                code, log = self.worker(self.config(scene=adapter, cameraInput={
                    "adapter": adapter, "posePolicy": "locked", "sourcePath": str(source)}))
                self.assertEqual(code, 1, log)
                self.assertIn("camera_invalid_manifest", log)
                self.assertFalse((self.final.parent / adapter).exists())

    def test_auto_recognizes_the_three_real_blender_splits(self):
        expected = load_camera_dataset(self.source, adapter="blender_transforms")
        for split in ("train", "val", "test"):
            with self.subTest(split=split):
                source = self.source / ("transforms_" + split + ".json")
                code, log = self.worker(self.config(scene=split, cameraInput={
                    "adapter": "auto", "posePolicy": "locked", "sourcePath": str(source)}))
                self.assertEqual(code, 0, log)
                self.assertEqual(load_camera_dataset(self.final.parent / split)["views"], expected["views"])

    def test_selected_generic_manifest_is_archived_byte_for_byte(self):
        source = self.source / "selected.json"
        document = {"schema": "gsw.camera_dataset/1", "views": [{
            "image_path": "train/same.png", "K": [[14., 0., 6.], [0., 15., 4.], [0., 0., 1.]],
            "c2w_opencv": [[1., 0., 0., 0.], [0., 1., 0., 0.], [0., 0., 1., 0.], [0., 0., 0., 1.]],
        }]}
        raw = json.dumps(document).encode() + b" " * (1024 * 1024)
        source.write_bytes(raw)
        code, log = self.worker(self.config(cameraInput={
            "adapter": "generic_json", "posePolicy": "locked", "sourcePath": str(source)}))
        self.assertEqual(code, 0, log)
        archived = self.final / "source/camera_input/selected.json"
        self.assertEqual(archived.read_bytes(), raw)
        self.assertFalse(os.path.samefile(source, archived))
        metadata = json.loads((self.final / "source/metadata_manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(metadata["cameraSources"][0]["sha256"], hashlib.sha256(raw).hexdigest())

    def _check_managed_reimport(self, source, adapter):
        from native.backend.camera_admission import admit_locked_dataset

        def contents(root):
            return {p.relative_to(root): p.read_bytes() for p in root.rglob("*") if p.is_file()}

        inputs = contents(self.source)
        code, log = self.worker(self.config(cameraInput={
            "adapter": adapter, "posePolicy": "locked", "sourcePath": str(source)}))
        self.assertEqual(code, 0, log)
        self.assertEqual(contents(self.source), inputs)
        self.source.rename(self.root / "offline")
        managed = self.root / "移動 先"
        self.final.rename(managed)
        before = contents(managed)
        expected = load_camera_dataset(managed)
        self.assertEqual(expected["source"]["adapter"], adapter)
        calibration = expected["source"]["files"]
        self.assertTrue(calibration)
        for selection, mode in ((managed / "camera_dataset.json", "auto"), (managed, "generic_json")):
            with self.subTest(mode=mode):
                code, log = self.worker(self.config(scene=mode, cameraInput={
                    "adapter": mode, "posePolicy": "locked", "sourcePath": str(selection)}))
                self.assertEqual(code, 0, log)
                copy = self.final.parent / mode
                self.assertEqual(admit_locked_dataset(copy, expected["data_identity"])["dataset"], expected)
                for entry in calibration:
                    archived = Path("source/camera_input") / entry["path"]
                    self.assertEqual((copy / archived).read_bytes(), inputs[Path(entry["path"])])
                    self.assertFalse(os.path.samefile(managed / archived, copy / archived))
                for view in expected["views"]:
                    image = Path(view["image_path"])
                    self.assertEqual((copy / image).read_bytes(), inputs[image])
                    self.assertFalse(os.path.samefile(managed / image, copy / image))
                self.assertEqual(contents(managed), before)

        # A present but changed primary must not be masked by a good archive.
        # A missing primary still requires the archive's original byte digest.
        primary = managed / calibration[0]["path"]
        archived = managed / "source/camera_input" / calibration[0]["path"]
        raw = archived.read_bytes()
        self.final.mkdir()
        marker = self.final / "previous.txt"
        marker.write_bytes(b"keep")
        for conflict in (primary, archived):
            with self.subTest(conflict=conflict.relative_to(managed)):
                conflict.write_bytes(raw + b"\n")
                code, log = self.worker(self.config(overwrite=True, cameraInput={
                    "adapter": "auto", "posePolicy": "locked", "sourcePath": str(managed / "camera_dataset.json")}))
                self.assertEqual(code, 1, log)
                self.assertIn("Source bytes changed", log)
                self.assertEqual(contents(self.final), {Path("previous.txt"): b"keep"})
                self.assertEqual(conflict.read_bytes(), raw + b"\n")
            if conflict == primary:
                primary.unlink()
            else:
                archived.write_bytes(raw)
        self.assertEqual(contents(managed), before)
        self.assertEqual(contents(self.root / "offline"), inputs)

    def test_reimport_managed_blender_splits_without_original_calibration_directory(self):
        self._check_managed_reimport(self.source / "transforms_train.json", "blender_transforms")

    def test_metric_camera_lens_declarations_before_publication(self):
        source = self.source / "cameras_metric.json"
        image = self.source / "train/same.png"
        original = image.read_bytes()
        view = {"file_name": "train/same.png", "K": [[20, 0, 6], [0, 21, 4], [0, 0, 1]],
                "camera_to_world_blender_m": [[1, 0, 0, 0], [0, 1, 0, 0],
                                              [0, 0, 1, 0], [0, 0, 0, 1]]}
        self.final.mkdir(parents=True)
        marker = self.final / "previous.txt"
        marker.write_bytes(b"keep")
        for adapter, selected in (("auto", source), ("research_json", self.source)):
            for lens, error in (({"undistorted": False}, "camera_unsupported_distortion"),
                                ({"distortion": [.125, 0, 0, 0, 0]}, "camera_unsupported_distortion"),
                                ({"projection_model": "OPENCV"}, "camera_unsupported_projection"),
                                ({"projection_model": "PINHOLE", "undistorted": True,
                                  "distortion": [0, 0, 0, 0, 0]}, None), ({}, None)):
                with self.subTest(adapter=adapter, lens=lens):
                    raw = json.dumps({"conventions": {"units": "meters", "pixels": "pixel_border"},
                                      "cameras": [dict(view, **lens)]}).encode()
                    source.write_bytes(raw)
                    scene = "capture" if error else adapter + ("-zero" if lens else "-legacy")
                    code, log = self.worker(self.config(scene=scene, overwrite=bool(error), cameraInput={
                        "adapter": adapter, "posePolicy": "locked", "sourcePath": str(selected)}))
                    self.assertEqual(source.read_bytes(), raw)
                    self.assertEqual(image.read_bytes(), original)
                    self.assertEqual(code, 1 if error else 0, log)
                    if error:
                        self.assertIn(error, log)
                        self.assertEqual(list(self.final.iterdir()), [marker])
                        self.assertEqual(marker.read_bytes(), b"keep")
                    else:
                        target = self.final.parent / scene
                        expected = load_camera_dataset(source, adapter="research_json")
                        self.assertEqual(load_camera_dataset(target), expected)
                        self.assertEqual((target / "source/camera_input" / source.name).read_bytes(), raw)
                        self.assertEqual((target / "train/same.png").read_bytes(), original)

    def test_reimport_managed_camera_export_without_original_calibration_directory(self):
        source = self.source / "相机 外部.json"
        source.write_text(json.dumps({
            "conventions": {"units": "meters", "pixels": "pixel_border"},
            "cameras": [{"file_name": "train/same.png", "split": "train",
                         "K": [[20., 0., 6.], [0., 21., 4.], [0., 0., 1.]],
                         "camera_to_world_blender_m": [[1., 0., 0., 0.], [0., 1., 0., 0.],
                                                       [0., 0., 1., 0.], [0., 0., 0., 1.]]}]}), encoding="utf-8")
        self._check_managed_reimport(source, "research_json")

    def test_reimport_managed_trajectory_and_pose_table_without_original_directory(self):
        source = self.source / "trajectory_dataset.json"
        (self.source / "poses.txt").write_text("1 1 2 3 0 0 0 1\n", encoding="utf-8")
        source.write_text(json.dumps({
            "schema": "gsw.trajectory_dataset/1",
            "trajectory": {"path": "poses.txt", "format": "tum", "pose_convention": "c2w",
                           "camera_axes": "opencv", "source_unit": "m", "quaternion_norm_tolerance": .0001},
            "images": [{"image_path": "train/same.png", "timestamp_s": "1", "view_id": "a", "split": "train"}],
            "association": {"mode": "exact", "max_difference_s": "0", "missing": "reject"},
            "calibration": {"K": [[20., 0., 3.], [0., 30., 2.], [0., 0., 1.]],
                            "width": 12, "height": 8, "pixel_coordinates": "opencv_integer",
                            "projection_model": "PINHOLE", "undistorted": True, "distortion": []}}), encoding="utf-8")
        self._check_managed_reimport(source, "trajectory_dataset")

    def test_managed_copy_can_move_roots_without_changing_camera_identity(self):
        code, log = self.worker(self.config())
        self.assertEqual(code, 0, log)
        before = load_camera_dataset(self.final)
        moved = self.root / "relocated/project/datasets/capture"
        shutil.copytree(self.final, moved)
        # The archived source calibration can remain traceable to the original
        # selection, but normalized input identity is independent of its root.
        reopened = load_camera_dataset(moved)
        self.assertEqual(reopened["data_identity"], before["data_identity"])
        mapping = json.loads((moved / "source/metadata_manifest.json").read_text(encoding="utf-8"))
        self.assertEqual([entry["viewId"] for entry in mapping["files"]],
                         [view["view_id"] for view in reopened["views"]])
        self.assertEqual(mapping["dataIdentity"], before["data_identity"])
        for key in ("pose_policy", "splits", "transforms"):
            changed = json.loads(json.dumps(reopened))
            if key == "pose_policy":
                changed[key] = "solve"
            elif key == "splits":
                changed[key]["train"].append(changed[key]["test"][0])
            else:
                changed[key]["canonical_to_training"]["s"] = 2.
            (moved / "camera_dataset.json").write_text(json.dumps(changed), encoding="utf-8")
            with self.subTest(key=key), self.assertRaises(ValueError):
                load_camera_dataset(moved)

    def test_cancel_keeps_old_dataset_and_worker_exits_with_control_pipe_open(self):
        self.final.mkdir(parents=True)
        marker = self.final / "old-project-data.txt"
        marker.write_bytes(b"do not replace")
        code, log = self.worker(self.config(overwrite=True), cancel=True)
        self.assertEqual(code, 130, log)
        self.assertEqual(marker.read_bytes(), b"do not replace")
        self.assertIn('"state":"cancelled"', log)
        code, log = self.worker(self.root / "job.json", task="import-recovery")
        self.assertEqual(code, 0, log)
        self.assertEqual(marker.read_bytes(), b"do not replace")
        self.assertFalse(any(path.name.startswith("gsw-import-") for path in self.final.parent.iterdir()))

    def test_failed_locked_input_does_not_publish_or_replace_existing_dataset(self):
        self.final.mkdir(parents=True)
        marker = self.final / "old-project-data.txt"
        marker.write_bytes(b"keep")
        (self.source / "test/same.png").unlink()
        code, log = self.worker(self.config(overwrite=True))
        self.assertEqual(code, 1, log)
        self.assertIn("camera_missing_image", log)
        self.assertEqual(marker.read_bytes(), b"keep")
        self.assertFalse((self.final / "camera_dataset.json").exists())

    def test_malformed_explicit_camera_mode_cannot_fall_back_to_media_import(self):
        path = self.config(cameraInput={}, files=[{"path": str(self.source / "train/same.png")}])
        code, log = self.worker(path)
        self.assertEqual(code, 1, log)
        self.assertIn("cameraInput must be a nonempty object", log)
        self.assertFalse(self.final.exists())


if __name__ == "__main__":
    unittest.main()
