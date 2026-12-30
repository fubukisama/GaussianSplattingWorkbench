"""Synthetic pinhole cameras with independent projection and exchange oracles."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

from PIL import Image

from native.backend import camera_dataset as cd
from native.backend.camera_admission import admit_locked_dataset
from native.worker import camera_import, metashape_xml


ZERO = "<b2>0</b2><k1>0</k1><k2>-0</k2><k3>0e-8</k3><k4>0</k4><p1>0</p1><p2>0</p2>"
CHUNK = """<transform><rotation locked="false">0 0 1 0 1 0 -1 0 0</rotation>
<translation locked="false">100 -20 5</translation><scale locked="true">2.5</scale></transform>"""
XML = ("""<?xml version="1.0" encoding="UTF-8"?>
<document version="2.0.0"><chunk label="Chunk 1" enabled="true">
<sensors next_id="8">
  <sensor id="7" label="A" type="frame"><resolution width="101" height="79"/>
    <property name="focal_length" value="35"/>
    <calibration type="frame" class="adjusted"><resolution width="101" height="79"/>
      <f>80</f><cx>1.75</cx><cy>-1.25</cy><b1>4.25</b1>{zero}</calibration></sensor>
  <sensor id="3" label="B" type="frame"><resolution width="96" height="81"/>
    <calibration type="frame" class="adjusted"><resolution width="96" height="81"/>
      <f>65</f><cx>-.75</cx><cy>.125</cy><b1>-.5</b1>{zero}</calibration></sensor>
</sensors>
<cameras next_id="13" next_group_id="0">
  <camera id="0" label="left/same.png" sensor_id="7" enabled="true">
    <transform>0 -1 0 1  1 0 0 2  0 0 1 3  0 0 0 1</transform><orientation>1</orientation></camera>
  <camera id="12" label="右/same.png" sensor_id="3">
    <transform>1 0 0 2  0 1 0 3  0 0 1 1  0 0 0 1</transform></camera>
  <camera id="2" label="third/view 3.png" sensor_id="7">
    <transform>1 0 0 1.5  0 1 0 3  0 0 1 1  0 0 0 1</transform></camera>
</cameras>{chunk}</chunk></document>""").format(zero=ZERO, chunk=CHUNK)

SPLITS = {"images/left/same.png": "train", "images/右/same.png": "val", "images/third/view 3.png": "test"}
BOUNDS = {"kind": "random", "frame": "source", "count": 32, "seed": 7,
          "bounds": [[1.25, 2.75, 6.75], [1.75, 3.25, 7.25]]}
INTERNAL = [1.5, 3., 7.]
LOCAL = [117.5, -12.5, 1.25]
EXPECTED = [(73.3125, 28.25, 4.), (41.875, 40.625, 6.), (52.25, 38.25, 6.)]


def fixture(root):
    root = Path(root)
    for index, name in enumerate(SPLITS):
        (root / name).parent.mkdir(parents=True, exist_ok=True)
        Image.new("RGB", ((101, 79), (96, 81), (101, 79))[index], (index, 80, 55)).save(root / name)
    xml = root / "cameras.xml"
    xml.write_bytes(XML.encode())
    # The ID spaces and directions in the two exchange formats are different.
    model = root / "sparse/0"
    model.mkdir(parents=True)
    (model / "cameras.txt").write_bytes(
        b"5 PINHOLE 101 79 84.25 80 52.25 38.25\n1 PINHOLE 96 81 64.5 65 47.25 40.625\n")
    (model / "images.txt").write_bytes((
        "4 0.7071067811865476 0 0 -0.7071067811865476 -2 1 -3 5 left/same.png\n\n"
        "1 1 0 0 0 -2 -3 -1 1 右/same.png\n\n"
        "9 1 0 0 0 -1.5 -3 -1 5 third/view 3.png\n\n").encode())
    poses = [[[0,-1,0,1],[1,0,0,2],[0,0,1,3],[0,0,0,1]],
             [[1,0,0,2],[0,1,0,3],[0,0,1,1],[0,0,0,1]],
             [[1,0,0,1.5],[0,1,0,3],[0,0,1,1],[0,0,0,1]]]
    # Generic JSON uses OpenCV integer pixel centers (including the -.5).
    views = [{"image_path": path, "c2w_opencv": pose, "split": SPLITS[path],
              "K": [[64.5,0,46.75],[0,65,40.125],[0,0,1]] if index == 1 else
                   [[84.25,0,51.75],[0,80,37.75],[0,0,1]], "pixel_coordinates": "opencv_integer"}
             for index, (path, pose) in enumerate(zip(SPLITS, poses))]
    cd.write_camera_dataset({"schema": cd.SCHEMA, "views": views}, root / "generic.json")
    return xml


def hashes(root):
    return {path.relative_to(root).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
            for path in root.rglob("*") if path.is_file()}


class MetashapeExportTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.source = self.root / "calibration"
        self.xml = fixture(self.source)
        self.project = self.root / "project"
        self.project.mkdir()
        self.final = self.project / "datasets/capture"
        self.input = {"sourcePath": str(self.xml), "adapter": "metashape_xml_local",
                      "posePolicy": "locked", "splitByPath": SPLITS, "initialization": BOUNDS}
        self.config = {"task": "import", "repositoryRoot": str(Path(__file__).resolve().parents[2]),
                       "projectRoot": str(self.project), "datasetRoot": str(self.final.parent),
                       "scene": "capture", "cameraInput": self.input}

    def run_job(self, expected=0, control=b""):
        config = self.root / "job.json"
        config.write_bytes(json.dumps(self.config).encode())
        result = subprocess.run([sys.executable, "-B", str(Path(self.config["repositoryRoot"]) /
                                 "native/worker/gsw_worker.py"), "--task", "import", "--config", str(config)],
                                cwd=str(self.root), input=control, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=30)
        log = result.stdout.decode("utf-8", "replace")
        self.assertEqual(result.returncode, expected, log)
        if expected == 0:
            self.assertIn("[worker-camera-dataset]", log)
        return log

    def load(self, local=False):
        return metashape_xml.load_export(self.xml, "metashape_xml_local" if local else "metashape_xml",
                                         {"pose_policy": "locked", "split_by_path": SPLITS})

    def test_projection_and_pose_agree_with_text_and_integer_center_json(self):
        data, local = self.load(), self.load(True)
        colmap = cd.load_camera_dataset(self.source, "colmap", {"split_by_path": SPLITS})
        generic = cd.load_camera_dataset(self.source / "generic.json", "generic_json")
        self.assertEqual(local["views"][0]["c2w_opencv"],
                         [[0,0,1,107.5],[1,0,0,-15],[0,1,0,2.5],[0,0,0,1]])
        self.assertEqual(cd.apply_sim3(local["transforms"]["source_to_canonical"], [INTERNAL]), [LOCAL])
        self.assertEqual(cd.apply_sim3(data["transforms"]["source_to_canonical"], [INTERNAL]), [INTERNAL])
        self.assertEqual([v["source_camera_id"] for v in data["views"]], ["7", "3", "7"])
        self.assertEqual([v["source_image_id"] for v in data["views"]], ["0", "12", "2"])
        for other in (data, local, colmap, generic):
            self.assertEqual(other["splits"], data["splits"])
            for reference, view, expected in zip(data["views"], other["views"], EXPECTED):
                for field in ("image_path", "sha256", "width", "height", "split", "view_id", "K"):
                    self.assertEqual(view[field], reference[field])
                for row1, row2 in zip(view["source_c2w_opencv"], reference["source_c2w_opencv"]):
                    for a, b in zip(row1, row2):
                        self.assertAlmostEqual(a, b, places=12)
                point = LOCAL if other is local else INTERNAL
                u, v, z = cd.project_points(view, [point])[0]
                self.assertAlmostEqual(u, expected[0], places=11)
                self.assertAlmostEqual(v, expected[1], places=11)
                self.assertAlmostEqual(z, expected[2] * (2.5 if other is local else 1.), places=11)
                self.assertAlmostEqual(cd.project_points(view, [point], "opencv_integer")[0][0], u - .5)
        self.assertEqual(len({v["data_identity"] for v in (data, local, colmap, generic)}), 4)
        self.assertFalse(data["source"]["chunk_transform_applied"])
        self.assertTrue(local["source"]["chunk_transform_applied"])

    def test_cli_move_reopen_locked_and_both_cpu_contracts(self):
        from native.backend import initialization
        from native.worker.canonical_training import prepare_training_dataset, load_prepared_training_dataset
        before = hashes(self.source)
        self.run_job()
        self.assertEqual(hashes(self.source), before)
        info = json.loads((self.final / "camera_dataset_info.json").read_bytes())
        self.assertEqual(info["counts"], {"train": 1, "val": 1, "test": 1})
        archive = self.final / "source/camera_input/cameras.xml"
        self.assertEqual(archive.read_bytes(), self.xml.read_bytes())
        self.assertFalse(os.path.samefile(archive, self.xml))
        for name in SPLITS:
            self.assertFalse(os.path.samefile(self.source / name, self.final / name))
            self.assertEqual((self.source / name).read_bytes(), (self.final / name).read_bytes())
        self.assertFalse((self.final / "sparse").exists())
        moved = self.root / "relocated"
        self.final.rename(moved)
        self.source.rename(self.root / "original-offline")
        dataset = admit_locked_dataset(moved, info["dataIdentity"])["dataset"]
        self.assertEqual(dataset["pose_policy"], "locked")
        self.assertEqual(dataset["source"]["files"], [{"path": "cameras.xml", "sha256": before["cameras.xml"]}])
        self.assertIsNone(dataset["source"]["crs"])
        self.assertIsNone(dataset["scale"]["meters_per_unit"])
        self.assertEqual(dataset["scale"]["status"], "arbitrary")
        self.assertEqual(dataset, cd.load_camera_dataset(moved / cd.MANIFEST_NAME))
        self.assertEqual(cd.project_points(dataset["views"][0], [LOCAL]), [[73.3125, 28.25, 10.]])
        with self.assertRaisesRegex(cd.CameraDatasetError, "camera_locked_colmap_conflict"):
            admit_locked_dataset(moved, run_colmap=True)
        for backend in ("2dgs", "3dgs"):
            report = initialization.inspect_initialization(dataset, moved, {
                "schema": initialization.REQUEST_SCHEMA, "input_data_identity": dataset["data_identity"],
                "backend": backend, "resolution": 1, "initialization": dataset["initialization"]})
            self.assertEqual(report["status"], "ready")
            self.assertEqual([row["view_id"] for row in report["coverage"]["per_view"]], dataset["splits"]["train"])
        prepared = prepare_training_dataset(moved, self.root / "cpu", resolution=1)
        reopened = load_prepared_training_dataset(prepared["manifestPath"], moved)
        self.assertEqual(reopened["input_data_identity"], info["dataIdentity"])
        self.assertEqual(reopened["splits"], dataset["splits"])
        self.assertEqual(reopened["views"][0]["training_K"], dataset["views"][0]["K"])
        (moved / "images/left/same.png").write_bytes((moved / "images/third/view 3.png").read_bytes())
        with self.assertRaisesRegex(cd.CameraDatasetError, "camera_image_hash_mismatch"):
            admit_locked_dataset(moved, info["dataIdentity"])

    def test_explicit_colmap_split_and_legacy_identity(self):
        self.input.update(sourcePath=str(self.source / "sparse/0/cameras.txt"), adapter="colmap")
        del self.input["initialization"]
        self.run_job()
        result = cd.load_camera_dataset(self.final)
        self.assertEqual(result, cd.load_camera_dataset(self.source, "colmap",
                                                        {"split_by_path": SPLITS, "pose_policy": "locked"}))
        self.config["scene"] = "legacy"
        del self.input["splitByPath"]
        self.run_job()
        self.assertEqual(cd.load_camera_dataset(self.final.parent / "legacy"),
                         cd.load_camera_dataset(self.source, "colmap"))

    def test_reimport_offline_exchange_uses_only_verified_archives(self):
        for adapter, source, calibration in (("colmap", self.source / "sparse/0/cameras.txt", "sparse/0/cameras.txt"),
                                             ("metashape_xml", self.xml, "cameras.xml")):
            with self.subTest(adapter=adapter):
                self.config.update(scene=adapter, cameraInput=dict(self.input, adapter=adapter, sourcePath=str(source)))
                self.run_job()
                managed = self.final.parent / adapter
                expected = cd.load_camera_dataset(managed)
                self.config.update(scene="copy-" + adapter,
                                   cameraInput={"sourcePath": str(managed / cd.MANIFEST_NAME),
                                                "adapter": "generic_json", "posePolicy": "locked"})
                self.run_job()
                copied = self.final.parent / self.config["scene"]
                self.assertEqual(admit_locked_dataset(copied)["dataset"], expected)
                archived = Path("source/camera_input") / calibration
                self.assertEqual((managed / archived).read_bytes(), (copied / archived).read_bytes())
                self.config["scene"] = "bad-" + adapter
                wrong = managed / calibration
                wrong.parent.mkdir(exist_ok=True, parents=True)
                wrong.write_bytes(b"conflicting primary")
                self.assertIn("Source bytes changed", self.run_job(1))
                wrong.unlink()
                (managed / archived).write_bytes(b"damaged archive")
                self.assertIn("Source bytes changed", self.run_job(1))
                self.assertFalse((self.final.parent / self.config["scene"]).exists())

    def test_local_transform_may_not_collapse_camera_baselines(self):
        self.xml.write_bytes(XML.replace("100 -20 5", "1e25 1e25 1e25").encode())
        with self.assertRaisesRegex(cd.CameraDatasetError, "camera_numeric_range_exceeded"):
            self.load(True)
        self.assertEqual(len(self.load()["views"]), 3)

    def test_internal_only_without_transform_and_no_automatic_xml(self):
        self.xml.write_bytes(XML.replace(CHUNK, "").encode())
        self.assertIsNone(self.load()["source"]["chunk_transform"])
        with self.assertRaisesRegex(cd.CameraDatasetError, "camera_metashape_local_required"):
            self.load(True)
        with self.assertRaises(cd.CameraDatasetError):
            cd.load_camera_dataset(self.xml)
        self.input.update(adapter="metashape_xml")
        del self.input["splitByPath"]
        self.run_job()
        self.assertEqual(len(admit_locked_dataset(self.final)["dataset"]["splits"]["train"]), 3)

    def test_reject_incomplete_or_complex_calibration_and_frame(self):
        cases = [('version="2.0.0"', 'version="1.2.0"'), ('type="frame"', 'type="fisheye"'),
                 ('class="adjusted"', 'class="initial"'), ('<cx>1.75</cx>', ''),
                 ('<f>80</f>', '<f>0</f>'), ('<f>80</f>', '<f>NaN</f>'),
                 ('<f>80</f>', '<f>80</f><f>81</f>'), ('<b1>4.25</b1>', ''),
                 ('<k1>0</k1>', '<k1>1e-999</k1>'), ('<k1>0</k1>', '<k1>1e-19</k1>'),
                 ('<k3>0e-8</k3>', '<k3>0</k3><k3>0</k3>'), ('<b2>0</b2>', '<b2>1e-30</b2>'),
                 ('<p1>0</p1>', '<p1>1</p1>'), ('<p2>0</p2>', '<p2>0</p2><p3>0</p3>'),
                 ('</sensor>', '<rolling_shutter>1</rolling_shutter></sensor>'),
                 ('width="101"', 'width="103"'), ('sensor_id="7"', 'sensor_id="6"'),
                 ('id="3"', 'id="7"'), ('id="12"', 'id="0"'), ('id="12"', 'id="12" master_id="0"'),
                 ('id="12"', 'id="12" enabled="false"'), ('<orientation>1', '<orientation>6'),
                 ('</camera>', '<calibration/></camera>'), ('</camera>', '<reference/></camera>'),
                 ('</chunk>', '<reference>EPSG:4326</reference></chunk>'),
                 ('</document>', '<chunk/></document>'), ('</chunk>', CHUNK+'</chunk>'),
                 ('<scale locked="true">2.5', '<scale locked="true">-1'),
                 ('<scale locked="true">2.5</scale>', ''), ('100 -20 5', '100 inf 5'),
                 ('0 0 1 0 1 0 -1 0 0', '0 0 1 0 1 0 1 0 0'),
                 ('0 -1 0 1', '0 -1.000001 0 1'), ('0 0 0 1</transform>', '0 0 0 2</transform>'),
                 ('<document ', '<!DOCTYPE document><document '), ('</chunk>', '')]
        for term in ("b2", "k1", "k2", "k3", "k4", "p1", "p2"):
            cases.append((re.search("<"+term+">[^<]*</"+term+">", ZERO).group(), ""))
        for before, after in cases:
            with self.subTest(before=before, after=after):
                self.assertIn(before, XML)
                self.xml.write_bytes(XML.replace(before, after, 1).encode())
                with self.assertRaises(cd.CameraDatasetError):
                    self.load()

    def test_paths_no_inference_alias_rotation_or_wrong_size(self):
        for path in ("../same.png", "/left/same.png", ".. /same.png", "AUX.png", "left\\same.png", "left/same",
                     "left//same.png", "left/./same.png", "third/view 3.png", "same.png"):
            with self.subTest(path=path), self.assertRaises(cd.CameraDatasetError):
                self.xml.write_bytes(XML.replace("left/same.png", path).encode())
                self.load()
        self.xml.write_bytes(XML.encode())
        image = self.source / "images/left/same.png"
        original = image.read_bytes()
        image.unlink()
        with self.assertRaisesRegex(cd.CameraDatasetError, "camera_missing_image"):
            self.load()
        self.assertFalse(image.exists())
        image.write_bytes(original[:52])
        with self.assertRaisesRegex(cd.CameraDatasetError, "camera_metashape_image"):
            self.load()
        Image.new("RGB", (99, 79)).save(image)
        with self.assertRaisesRegex(cd.CameraDatasetError, "camera_image_dimensions_mismatch"):
            self.load()
        if hasattr(Image, "Exif"):
            exif = Image.Exif()
            exif[274] = 6
            Image.new("RGB", (101, 79)).save(image, exif=exif)
            with self.assertRaisesRegex(cd.CameraDatasetError, "camera_metashape_image"):
                self.load()
        if os.name != "nt":
            image.unlink()
            image.symlink_to(self.source / "images/third/view 3.png")
            with self.assertRaises(cd.CameraDatasetError):
                self.load()

    def test_refusal_and_cancellation_are_transactional(self):
        self.final.mkdir(parents=True)
        (self.final / "keep.txt").write_bytes(b"previous data")
        previous = hashes(self.final)
        self.config["overwrite"] = True
        valid = self.input.copy()
        for change, code in [
                ({"splitByPath": {"images/left/same.png": "train"}}, "camera_split_membership_mismatch"),
                ({"splitByPath": dict(SPLITS, typo="test")}, "camera_split_membership_mismatch"),
                ({"splitByPath": {"x": "holdout"}}, "camera_invalid_split"),
                ({"scale": {"status": "source_declared", "source_unit": "m",
                            "evidence": [{"kind": "guess"}]}}, "camera_conflicting_units"),
                ({"posePolicy": "solve"}, "posePolicy=locked"),
                ({"sourcePath": str(self.source)}, "camera_metashape_xml_file_required")]:
            self.config["cameraInput"] = dict(valid, **change)
            self.assertIn(code, self.run_job(1))
            self.assertEqual(hashes(self.final), previous)
        self.config["cameraInput"] = valid
        self.xml.write_bytes(XML.replace("<k4>0</k4>", "").encode())
        self.assertIn("camera_metashape_pinhole_required", self.run_job(1))
        self.xml.write_bytes(XML.encode())
        self.assertIn("cancel", self.run_job(130, b"cancel\n"))
        self.assertEqual(hashes(self.final), previous)
        self.assertFalse(any("staging-" in p.name for p in self.final.parent.iterdir()))

    @unittest.skipUnless(os.environ.get("GSW_CAMERA_IMPORT_EDITOR"), "Qt import target supplied by CTest")
    def test_qt_three_locales_to_worker(self):
        plan = self.root / "dialog.json"
        driver = subprocess.run([os.environ["GSW_CAMERA_IMPORT_EDITOR"], "--camera-import-plan",
                                 str(self.xml), self.config["repositoryRoot"], str(self.project), str(plan)],
                                cwd=str(self.root), stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
        self.assertEqual(driver.returncode, 0, (driver.stdout, driver.stderr))
        rows = [json.loads(line) for line in driver.stdout.splitlines() if line.startswith(b"{")]
        self.assertEqual({(row["adapter"], row["language"]) for row in rows},
                         {(a, lang) for a in ("metashape_xml", "metashape_xml_local") for lang in ("en_US", "zh_CN", "ja_JP")})
        for row in rows:
            print(json.dumps(row, ensure_ascii=False))
        config = json.loads(plan.read_bytes())
        self.assertEqual(config["cameraInput"]["adapter"], "metashape_xml_local")
        self.assertEqual(config["cameraInput"]["posePolicy"], "locked")
        self.assertEqual(config["files"], [])
        process = subprocess.run([sys.executable, "-B", str(Path(config["repositoryRoot"]) /
                                  "native/worker/gsw_worker.py"), "--task", "import", "--config", str(plan)],
                                 cwd=str(self.root), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, timeout=30)
        self.assertEqual(process.returncode, 0, process.stdout)
        # Complete the same transaction as MainWindow::recoverDatasetImport.
        completed = subprocess.run([sys.executable, "-B", str(Path(config["repositoryRoot"]) /
                                    "native/worker/gsw_worker.py"), "--task", "import-recovery", "--config", str(plan)],
                                   cwd=str(self.root), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, timeout=30)
        self.assertEqual(completed.returncode, 0, completed.stdout)
        report = next(row for row in completed.stdout.splitlines() if row.startswith(b"[worker-recovery] "))
        self.assertTrue(json.loads(report.split(b" ", 1)[1])["committed"])
        self.assertFalse((self.final.parent / ".capture.import-transaction.json").exists())
        data = admit_locked_dataset(self.final)["dataset"]
        self.assertEqual(len(data["splits"]["train"]), 3)
        self.assertEqual(cd.project_points(data["views"][0], [LOCAL]), [[73.3125, 28.25, 10.]])

    def test_different_image_after_decode_is_refused(self):
        read = metashape_xml._image

        def after_decode(root, label, size, cancelled):
            relative, digest = read(root, label, size, cancelled)
            Image.new("RGB", size, (88, 55, 22)).save(root / relative)
            return relative, digest

        with mock.patch.object(metashape_xml, "_image", after_decode):
            with self.assertRaisesRegex(cd.CameraDatasetError, "camera_image_hash_mismatch"):
                self.load()

    def test_archive_is_bound_to_parsed_bytes(self):
        self.final.parent.mkdir(parents=True)
        service = camera_import.CameraImportService(self.config)
        read = metashape_xml._read

        def change_after_parse(path, cancelled):
            doc = read(path, cancelled)
            self.xml.write_bytes(XML.replace("<f>80</f>", "<f>81</f>").encode())
            return doc

        with mock.patch.object(metashape_xml, "_read", change_after_parse):
            with self.assertRaisesRegex(ValueError, "Source bytes changed"):
                service.save_path_dataset({"scene": "stage", "import_job_id": "owned"})
        self.assertFalse(self.final.exists())
