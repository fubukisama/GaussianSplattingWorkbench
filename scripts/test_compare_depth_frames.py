"""CPU extraction fixtures, public command and analytical coordinate checks."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import numpy as np
from PIL import Image
from plyfile import PlyData, PlyElement

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native.backend import camera_dataset
from native.backend.gs_geometry import file_sha256
from native.worker.canonical_training import pinhole_projection, prepare_training_dataset
from native.worker.gs_geometry import extract_geometry
from native.worker.test_gs_geometry import PlaneRenderer


def products(root, backend="3dgs", offset=0, metric=True, large=False, shift=-4):
    """Use the production extraction transaction. Only the renderer is a CPU seam."""
    dataset, model = root / "dataset", root / "model"
    dataset.mkdir(parents=True)
    views = []
    for i, x in enumerate((-200., 200.)):
        name = str(i) + ".png"
        Image.new("RGB", (16, 12), (20 + i, 30, 40 + offset)).save(dataset / name)
        pose = np.eye(4)
        pose[:3, 3] = [x, 0., -4000.]
        views.append({"view_id": str(i), "image_path": name, "split": "train",
                      "K": [[12., 0., 7.25], [0., 13., 5.75], [0., 0., 1.]],
                      "pixel_coordinates": "pixel_border", "c2w_opencv": pose.tolist()})
    scale = ({"status": "source_declared", "source_unit": "mm", "meters_per_unit": .001,
              "evidence": [{"kind": "fixture_declaration"}]} if metric else
             {"status": "arbitrary", "source_unit": "unknown", "meters_per_unit": None})
    a = 1000000. if large else 10.
    transforms = {
        "source_to_canonical": {"s": .001, "R": [[0, -1, 0], [1, 0, 0], [0, 0, 1]], "t": [a, -2*a, 3*a]},
        "canonical_to_training": {"s": 2.5, "R": [[1, 0, 0], [0, 0, -1], [0, 1, 0]],
                                  "t": [3-2.5*a, shift+7.5*a, 5+5*a], "mode": "explicit"}}
    camera_dataset.write_camera_dataset({
        "schema": camera_dataset.SCHEMA, "source": {"kind": "generated_fixture"}, "pose_policy": "locked",
        "scale": scale, "transforms": transforms, "normalization": {"mode": "explicit"}, "views": views,
        "initialization": {"kind": "random", "frame": "source", "seed": 7, "count": 16,
                           "bounds": [[-100., -100., -100.], [100., 100., 100.]]}
    }, dataset / camera_dataset.MANIFEST_NAME)
    contract = prepare_training_dataset(dataset, model / ".gsw/camera-input", resolution=1)["contract"]
    contract.update(backend=backend, backend_identity={"kind": "CPU_fixture"}, loaded_cameras=[])
    for view in contract["views"]:
        projection = pinhole_projection(view["training_K"], *view["training_size"],
                                        contract["clipping"]["znear"], contract["clipping"]["zfar"])
        w2c = np.linalg.inv(np.asarray(view["training_c2w_opencv"]))
        contract["loaded_cameras"].append({
            "view_id": view["view_id"], "split": view["split"], "K": view["training_K"],
            "image_size": view["training_size"], "calibration_requires_grad": False,
            "world_view_transform_float32_transposed": w2c.astype(np.float32).T.tolist(),
            "projection_matrix_float32_transposed": np.asarray(projection, dtype=np.float32).T.tolist()})
    ply = model / "point_cloud/iteration_7/point_cloud.ply"
    ply.parent.mkdir(parents=True)
    names = ["x", "y", "z", "f_dc_0", "f_dc_1", "f_dc_2", "opacity", "scale_0", "scale_1",
             "rot_0", "rot_1", "rot_2", "rot_3"] + (["scale_2"] if backend == "3dgs" else [])
    values = np.zeros(2, dtype=[(name, "f4") for name in names])
    values["rot_0"] = 1.
    PlyData([PlyElement.describe(values, "vertex")]).write(ply)
    camera_dataset.write_camera_dataset(contract, model / "training-camera-contract.json")
    camera_dataset.write_camera_dataset(dict(contract, ply_sha256=file_sha256(ply)), ply.with_suffix(".camera-scale.json"))
    for frame in ("source", "canonical", "training"):
        result = extract_geometry({
            "schema": "gsw.gs_geometry_request/1", "model_directory": str(model), "dataset_path": str(dataset),
            "iteration": 7, "output_directory": str(root / frame), "coordinate_mode": frame, "alpha_threshold": .5,
            "depth_range": {"min": .2, "max": 10., "frame": "training"}, "max_points": 1000, "memory_budget_mb": 8
        }, root / (frame + ".json"), renderer_factory=lambda source: PlaneRenderer())
        if not result["success"]:
            raise AssertionError(result)


def xyz(path):
    vertex = PlyData.read(path, mmap=False)["vertex"]
    return np.column_stack([vertex[axis] for axis in "xyz"])


def command(layer, reference, frame, *extra, reject=False):
    script = Path(__file__).with_name("compare_depth_frames.py")
    run = subprocess.run([sys.executable, "-B", str(script), "--layer", str(layer / "manifest.json"),
                          "--reference", str(reference / "manifest.json"), "--target-frame", frame, *map(str, extra)],
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8", timeout=60)
    if run.returncode != (2 if reject else 0):
        raise AssertionError((run.returncode, run.stdout, run.stderr))
    result = json.loads(run.stdout)
    if result["success"] == reject:
        raise AssertionError(result)
    return result


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def snapshot(root):
    return {str(p.relative_to(root)): file_sha256(p) for p in root.rglob("*") if p.is_file()}


class DepthPairTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.a = self.root / "A 机位"
        products(self.a)

    def test_single_conversion_and_restored_project(self):
        for backend in ("3dgs", "2dgs"):
            root = self.a if backend == "3dgs" else self.root / "B"
            if backend == "2dgs":
                products(root, backend)
            before = snapshot(root)
            points = xyz(root / "source/point_cloud.ply")
            x, y, z = points.T
            answers = {"canonical": np.column_stack((10-.001*y, -20+.001*x, 30+.001*z)),
                       "training": np.column_stack((3-.0025*y, -4-.0025*z, 5+.0025*x)), "source": points}
            for src, target in (("source", "training"), ("source", "canonical"), ("canonical", "training"),
                                ("training", "source"), ("training", "canonical"), ("canonical", "source")):
                with self.subTest(backend=backend, src=src, target=target):
                    args = (root / src, root / target, target)
                    preview = command(*args)
                    self.assertFalse(preview["applied"] or preview["plan"]["transform"]["applied"])
                    token = preview["plan_sha256"]
                    dest = self.root / (backend + src + target)
                    result = command(*args, "--apply", token, "--output-directory", dest)
                    self.assertTrue(result["applied"])
                    project = read(Path(result["project"]))
                    objects = project["sceneCollection"]["objects"]
                    self.assertEqual([item["visible"] for item in objects], [True, False, True])
                    self.assertEqual(project["sceneCollection"]["activeId"], objects[0]["id"])
                    data = dest / project["rootPath"]
                    mapped = data / objects[2]["path"]
                    report = read(mapped.with_suffix(".camera-scale.json"))
                    self.assertEqual(report["applied_transform"], dict(preview["plan"]["transform"], applied=True))
                    self.assertEqual(len(report["export_operations"]), 1)
                    self.assertFalse(report["physical_scale_modified"])
                    self.assertEqual(report["current_frame"], target)
                    self.assertEqual(report["source_geometry_provenance"]["source_frame"], src)
                    np.testing.assert_allclose(xyz(mapped), answers[target], atol=1e-8, rtol=0)
                    np.testing.assert_allclose(xyz(mapped), xyz(root / target / "point_cloud.ply"), atol=1e-8, rtol=0)
                    if src == "source" and target == "training":
                        restored = command(*args, "--restore-original", token, "--output-directory",
                                           self.root / (backend + "-restored"))
                        self.assertFalse(restored["applied"])
                        original = Path(restored["project"])
                        rows = read(original)["sceneCollection"]["objects"]
                        self.assertEqual(rows, [objects[0], dict(objects[1], visible=True)])
                        for row, frame in zip(rows, (target, src)):
                            self.assertEqual(file_sha256(original.parent / "comparison.files" / row["path"]),
                                             file_sha256(root / frame / "point_cloud.ply"))
            self.assertEqual(snapshot(root), before)

    def test_reference_identity_unknown_units_and_replay(self):
        source, target = self.a / "source", self.a / "training"
        args = (source, target, "training")
        token = command(*args)["plan_sha256"]
        foreign = self.root / "foreign"
        products(foreign, offset=1)
        self.assertEqual(file_sha256(target / "point_cloud.ply"), file_sha256(foreign / "training/point_cloud.ply"))
        self.assertEqual(command(source, foreign / "training", "training", reject=True)["code"], "depth_pair_different_data")
        unknown = self.root / "unknown"
        products(unknown, metric=False)
        prior = snapshot(unknown)
        self.assertEqual(command(unknown / "source", unknown / "training", "training", reject=True)["code"],
                         "depth_pair_declared_metric_required")
        self.assertEqual(snapshot(unknown), prior)
        self.assertEqual(command(source, target, "canonical", reject=True)["code"], "depth_pair_wrong_target")
        self.assertEqual(command(target, target, "training", reject=True)["code"], "depth_pair_already_in_target")
        dest = self.root / "keep"
        dest.mkdir()
        (dest / "keep").write_bytes(b"keep")
        command(*args, "--apply", token, "--output-directory", dest, reject=True)
        self.assertEqual((dest / "keep").read_bytes(), b"keep")
        command(*args, "--apply", token, "--output-directory", source / "overlap", reject=True)
        self.assertFalse((source / "overlap").exists())
        path = target / "manifest.json"
        path.write_bytes(path.read_bytes() + b"\n")
        self.assertEqual(command(*args, "--apply", token, "--output-directory", self.root / "stale", reject=True)["code"],
                         "depth_pair_plan_changed")
        self.assertFalse((self.root / "stale").exists())

    def test_reference_can_use_a_different_sampling_stride(self):
        target = self.a / "thin"
        request = dict(read(self.a / "training/manifest.json")["request"], pixel_stride=2,
                       output_directory=str(target))
        self.assertTrue(extract_geometry(request, self.a / "thin.json",
                                        renderer_factory=lambda source: PlaneRenderer())["success"])
        args = (self.a / "source", target, "training")
        plan = command(*args)
        dest = self.root / "pair"
        command(*args, "--apply", plan["plan_sha256"], "--output-directory", dest)
        mapped = xyz(dest / "comparison.files/mapped-training.ply")
        self.assertEqual((len(mapped), len(xyz(target / "point_cloud.ply"))), (384, 96))
        np.testing.assert_allclose(mapped, xyz(self.a / "training/point_cloud.ply"), atol=1e-12, rtol=0)

    def test_conflicts_even_when_outer_hash_is_refreshed(self):
        source, reference = self.a / "source", self.a / "training"
        ring = (source, reference, "training")
        token = command(*ring)["plan_sha256"]
        metapath, path = source / "point_cloud.camera-scale.json", source / "manifest.json"
        meta, manifest = read(metapath), read(path)
        dest = self.root / "rejected"
        for key, value in (("meters_per_unit", None), ("scale_status", "arbitrary"), ("output_unit", "m"),
                           ("current_frame", "training"), ("gaussian_dimensions", 3), ("transform_applied", False),
                           ("applied_transform", dict(meta["applied_transform"], applied=False)),
                           ("applied_transform", dict(meta["applied_transform"], s=1.))):
            with self.subTest(key=key):
                metapath.write_text(json.dumps(dict(meta, **{key: value})), encoding="utf-8")
                manifest["geometry"]["coordinate_sidecar"]["sha256"] = file_sha256(metapath)
                path.write_text(json.dumps(manifest), encoding="utf-8")
                result = command(*ring, "--apply", token, "--output-directory", dest, reject=True)
                self.assertEqual(result["code"], "depth_pair_sidecar_contract")
                self.assertFalse(dest.exists())
        metapath.unlink()
        self.assertEqual(command(*ring, reject=True)["code"], "depth_pair_metadata_missing")


if __name__ == "__main__":
    unittest.main()
