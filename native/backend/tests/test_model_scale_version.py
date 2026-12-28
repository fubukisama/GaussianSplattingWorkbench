"""Existing-model scale workflows through real PLY files and the public CLI."""

import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

import numpy as np
from PIL import Image
from plyfile import PlyData, PlyElement


class ModelScaleVersionTests(unittest.TestCase):
    def test_metric_output_removes_obsolete_crs_but_retains_source_declaration(self):
        ply = PlyData.read(str(self.model), mmap=False)
        ply.comments = ["CRS: EPSG:32654", "units mm", "retained survey note"]
        ply.write(str(self.model))
        before = self.model.read_bytes()
        code, inspection, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        code, result, log = self.cli("create-version", identity=inspection["inputDataIdentity"],
                                     destination=self.root / "local-metric")
        self.assertEqual(code, 0, log)
        output = Path(result["modelPath"])
        comments = PlyData.read(str(output)).comments
        self.assertFalse(any("EPSG" in value for value in comments))
        self.assertIn("retained survey note", comments)
        sidecar = json.loads(output.with_suffix(".camera-scale.json").read_text(encoding="utf-8"))
        self.assertEqual(sidecar["input_declared_crs"], "EPSG:32654")
        self.assertNotIn("output_crs", sidecar)
        self.assertEqual(self.model.read_bytes(), before)

    def test_metric_version_keeps_obj_info_crs_only_as_input_provenance(self):
        cases = (
            ("ascii", True, "<", [], ["CRS: EPSG:32654"], "EPSG:32654"),
            ("little", False, "<", [], ["EPSG:32654"], "EPSG:32654"),
            ("big", False, ">", [], ["coordinate_system=site-grid"], "coordinate_system=site-grid"),
            ("duplicate", False, ">", ["CRS: EPSG:32654"], ["EPSG:32654"], "EPSG:32654"),
            ("distinct", False, "<", ["CRS: EPSG:32654"], ["EPSG:32653"], "EPSG:32654; EPSG:32653"),
            ("undeclared", True, "<", [], [], ""),
        )
        vertices = PlyData.read(self.model, mmap=False)["vertex"].data.copy()
        for name, text, order, comments, info, expected in cases:
            with self.subTest(name=name):
                PlyData([PlyElement.describe(vertices, "vertex")], text=text, byte_order=order,
                        comments=comments, obj_info=info + ["units cm", "keep object note"]).write(self.model)
                original = self.model.read_bytes()
                code, inspected, log = self.cli("inspect")
                self.assertEqual(code, 0, log)
                destination = self.root / name
                code, result, log = self.cli("create-version", identity=inspected["inputDataIdentity"],
                                             destination=destination)
                self.assertEqual(code, 0, log)
                path = Path(result["modelPath"])
                ply = PlyData.read(path, mmap=False)
                self.assertEqual(ply.obj_info, ["keep object note"])
                self.assertEqual(ply.comments, ["units m", "gsw_coordinate_frame metric"])
                np.testing.assert_array_equal(ply["vertex"]["x"], 3 * vertices["x"])
                np.testing.assert_array_equal(ply["vertex"]["red"], vertices["red"])
                self.assertEqual(self.model.read_bytes(), original)
                self.assertEqual((destination / "source/original.ply").read_bytes(), original)
                sidecar = json.loads(path.with_suffix(".camera-scale.json").read_text(encoding="utf-8"))
                self.assertNotIn("output_crs", sidecar)
                self.assertEqual(sidecar["input_declared_crs"], expected)

    def setUp(self):
        base = Path(os.environ.get("GSW_CAMERA_P1_TEST_ROOT", tempfile.gettempdir())) / "gsw-model-scale-p1"
        base.mkdir(parents=True, exist_ok=True)
        self.temporary = tempfile.TemporaryDirectory(dir=base)
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name).resolve()
        self.repository = Path(__file__).resolve().parents[3]
        vertices = np.zeros(3, dtype=[("x", "f8"), ("y", "f8"), ("z", "f8"), ("red", "u1")])
        vertices["x"], vertices["y"], vertices["z"] = [1., 2., 1.], [2., 2., 3.], [3., 3., 3.]
        vertices["red"] = [10, 20, 30]
        self.model = self.root / "original model.ply"
        PlyData([PlyElement.describe(vertices, "vertex")]).write(self.model)

    def cli(self, operation, model=None, identity=None, destination=None, cancel=False, request=None, report=None):
        report = report or self.root / (operation + "-" + str(len(list(self.root.glob("*.json")))) + ".json")
        command = [sys.executable, "-B", str(self.repository / "native/worker/scale_constraints.py"),
                   "--operation", operation, "--model", str(model or self.model), "--report", str(report)]
        if operation != "inspect":
            request = request or {"schema": "gsw.scale_constraints/1", "input_data_identity": identity,
                       "input_frame": "source", "mode": "scale_only", "fit_tolerance_m": 1e-8,
                       "constraints": [{"id": "model-length", "kind": "distance", "role": "fit",
                           "source_a": [0., 0., 0.], "source_b": [2., 0., 0.], "reference_distance": 6.,
                           "reference_unit": "m", "reference_id": "ruler-A", "provenance": {"source": "generated"}}]}
            request_path = self.root / (report.stem + "-request.json")
            request_path.write_text(json.dumps(request), encoding="utf-8")
            command.extend(["--request", str(request_path), "--expected-identity", identity])
        if destination is not None:
            command.extend(["--output-directory", str(destination)])
        completed = subprocess.run(command, cwd=str(self.root), input="cancel\n" if cancel else "",
            capture_output=True, text=True, encoding="utf-8", timeout=30,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        lines = completed.stdout.splitlines()
        output = json.loads(lines[-1]) if lines else {}
        return completed.returncode, output, completed.stdout + completed.stderr

    def alignment_request(self, identity):
        rows = []
        for index, source in enumerate(([0., 0., 0.], [1., 0., 0.], [0., 1., 0.], [0., 0., 1.])):
            rows.append({"id": "control-" + str(index), "kind": "control", "role": "fit",
                "source_xyz": source, "reference_xyz": [10. - 2. * source[1], 20. + 2. * source[0], 30. + 2. * source[2]],
                "reference_unit": "m", "reference_id": "control-ref-" + str(index),
                "provenance": {"source": "generated"}})
        return {"schema": "gsw.scale_constraints/1", "input_data_identity": identity,
                "input_frame": "source", "mode": "sim3", "fit_tolerance_m": 1e-8, "constraints": rows}

    def gaussian(self, dimensions=3, sh=False):
        names = ["x", "y", "z", "opacity", "f_dc_0", "f_dc_1", "f_dc_2", "nx", "ny", "nz"]
        names += ["scale_" + str(index) for index in range(dimensions)]
        names += ["rot_" + str(index) for index in range(4)] + ["cov_" + str(index) for index in range(6)]
        if sh:
            names += ["f_rest_" + str(index) for index in range(9)]
        vertices = np.zeros(1, dtype=[(name, "f4") for name in names])
        for name, value in zip(("x", "y", "z"), (1., 2., 3.)):
            vertices[name] = value
        vertices["opacity"], vertices["rot_0"], vertices["nx"] = .7, 1., 1.
        vertices["f_dc_0"] = .3
        for index in range(dimensions):
            vertices["scale_" + str(index)] = -2. - index
        for index, value in enumerate((1., 0., 0., 4., 0., 9.)):
            vertices["cov_" + str(index)] = value
        if sh:
            vertices["f_rest_0"] = .123
        path = self.root / ("gaussian-" + str(dimensions) + ("-sh" if sh else "") + ".ply")
        PlyData([PlyElement.describe(vertices, "vertex")]).write(path)
        return path, vertices

    def test_mixed_case_gaussian_summary_keeps_raw_header_and_inspection_identity(self):
        from native.backend import model_scale_version as versions
        for dimensions, text in ((2, True), (3, False)):
            with self.subTest(dimensions=dimensions):
                model, data = self.gaussian(dimensions, sh=True)
                code, lower, log = self.cli("inspect", model)
                self.assertEqual(code, 0, log)
                self.assertEqual(lower["summary"]["gaussianDimensions"], dimensions)
                spellings = {"opacity": "Opacity"}
                if dimensions == 3:
                    spellings.update({k: k.upper() for k in data.dtype.names if k.startswith(("scale_", "rot_"))})
                data.dtype.names = tuple(spellings.get(k, k) for k in data.dtype.names)
                mixed = self.root / ("mixed-" + str(dimensions) + ".ply")
                PlyData([PlyElement.describe(data, "vertex")], text=text, byte_order=">").write(mixed)
                before = mixed.read_bytes()
                raw = versions.inspect_model_scale_input(mixed)
                code, actual, log = self.cli("inspect", mixed)
                self.assertEqual(code, 0, log)
                self.assertEqual(actual["summary"]["gaussianDimensions"], dimensions)
                self.assertEqual(actual["summary"]["modelGeometryAccuracy"], "not_measured")
                self.assertNotEqual(actual["inputDataIdentity"], lower["inputDataIdentity"])
                self.assertEqual(actual["inputDataIdentity"], raw["data_identity"])
                self.assertEqual(raw["model"]["header"]["gaussian_dimensions"], 0)
                self.assertEqual(json.loads(Path(actual["reportPath"]).read_bytes()), raw)
                self.assertEqual(mixed.read_bytes(), before)

    def test_summary_does_not_infer_gaussian_axes_from_ambiguous_mixed_fields(self):
        from native.backend import model_scale_version as versions
        fields = ["x", "y", "z", "Opacity", "scale_0", "Scale_1", "rot_0", "rot_1", "rot_2", "rot_3"]
        for index, (names, listed) in enumerate((
                (fields[:3] + ["Opacity", "scale_confidence", "rot_error", "scale_0"], None),
                (fields[:-1], None), (fields + ["ROT_0"], None), (fields + ["SCALE_3"], None),
                (fields, "rot_3"), (fields + ["SCALE_2"], "SCALE_2"))):
            with self.subTest(fields=names, listed=listed):
                model = self.root / ("unknown-" + str(index) + ".ply")
                data = np.zeros(1, dtype=[(k, "O" if k == listed else "f4") for k in names])
                if listed:
                    data[listed][0] = np.array([1], dtype=np.int32)
                PlyData([PlyElement.describe(data, "vertex")]).write(model)
                before = model.read_bytes()
                summary = versions.model_scale_input_summary(versions.inspect_model_scale_input(model))
                self.assertEqual(summary["gaussianDimensions"], 0)
                self.assertEqual(before, model.read_bytes())

    def test_mixed_gaussian_log_axes_keep_names_precision_and_attributes(self):
        for dimensions, mapping in ((2, {"opacity": "Opacity"}), (3, {"scale_2": "SCALE_2"}),
                                    (2, {"scale_1": "ScAlE_1"}), (3, {"scale_0": "Scale_0", "rot_3": "Rot_3"})):
            with self.subTest(dimensions=dimensions, mapping=mapping):
                path, base = self.gaussian(dimensions, sh=True)
                fields = [(k, "f8" if k == "scale_1" else "f4") for k in base.dtype.names]
                data = np.empty(1, dtype=fields + [("red", "u1"), ("green", "u1"), ("blue", "u1"), ("label", "i4")])
                for k in base.dtype.names:
                    data[k] = base[k]
                data["red"], data["green"], data["blue"], data["label"] = 1, 97, 255, 4321
                data["scale_0"], data["scale_1"] = -math.log(3.), -3.125000001
                data.dtype.names = tuple(mapping.get(k, k) for k in data.dtype.names)
                PlyData([PlyElement.describe(data, "vertex")], text=dimensions == 2, byte_order=">").write(path)
                original = path.read_bytes()
                code, inspected, log = self.cli("inspect", path)
                self.assertEqual(code, 0, log)
                dest = self.root / next(iter(mapping))
                code, result, log = self.cli("create-version", path, inspected["inputDataIdentity"], dest)
                self.assertEqual(code, 0, log)
                self.assertEqual(result["summary"]["gaussianDimensions"], dimensions)
                values = PlyData.read(result["modelPath"], mmap=False)["vertex"].data
                self.assertEqual(values.dtype.names, data.dtype.names)
                np.testing.assert_array_equal([values[k][0] for k in ("x", "y", "z")], [3., 6., 9.])
                for k in data.dtype.names:
                    if k in ("x", "y", "z") or k.startswith("cov_"):
                        continue
                    self.assertEqual(values.dtype[k].type, data.dtype[k].type)
                    expected = data[k][0]
                    if k.lower().startswith("scale_"):
                        expected = data.dtype[k].type(float(expected) + math.log(3.))
                    self.assertEqual(values[k][0], expected, k)
                self.assertEqual(path.read_bytes(), original)
                self.assertEqual((dest / "source/original.ply").read_bytes(), original)

    def test_mixed_rotation_uses_original_wxyz_names_or_keeps_directional_sh_unbaked(self):
        for sh in (False, True):
            with self.subTest(sh=sh):
                path, data = self.gaussian(3, sh=sh)
                data.dtype.names = tuple(k.upper() if k.startswith(("opacity", "rot_", "f_rest_")) else k for k in data.dtype.names)
                PlyData([PlyElement.describe(data, "vertex")]).write(path)
                original = path.read_bytes()
                code, inspected, log = self.cli("inspect", path)
                self.assertEqual(code, 0, log)
                identity = inspected["inputDataIdentity"]
                dest = self.root / f"rotate-mixed-{sh}"
                code, result, log = self.cli("create-version", path, identity, dest, request=self.alignment_request(identity))
                self.assertEqual(code, 0, log)
                self.assertEqual(result["summary"]["hasDirectionalSH"], sh)
                if sh:
                    self.assertEqual(result["summary"]["representation"], "transform_manifest")
                    self.assertFalse((dest / "scaled.ply").exists())
                else:
                    values = PlyData.read(result["modelPath"], mmap=False)["vertex"].data
                    np.testing.assert_allclose([values[f"ROT_{i}"][0] for i in range(4)],
                                               [math.sqrt(.5), 0., 0., math.sqrt(.5)], atol=1e-7)
                self.assertEqual((dest / "source/original.ply").read_bytes(), original)
                self.assertEqual(path.read_bytes(), original)

    def test_ambiguous_or_incomplete_mixed_gaussians_do_not_publish(self):
        for rename in ({"nx": "SCALE_0"}, {"ny": "ROT_0"}, {"rot_3": "unrelated"}, {"scale_1": "unrelated"},
                       {"opacity": "unrelated", "scale_0": "Scale_0"}):
            with self.subTest(rename=rename):
                path, data = self.gaussian(2)
                names = {"opacity": "Opacity", **rename}
                data.dtype.names = tuple(names.get(k, k) for k in data.dtype.names)
                PlyData([PlyElement.describe(data, "vertex")]).write(path)
                original = path.read_bytes()
                code, inspected, log = self.cli("inspect", path)
                self.assertEqual(code, 0, log)
                self.assertEqual(inspected["summary"]["gaussianDimensions"], 0)
                dest = self.root / ("ambiguous-" + next(iter(rename)))
                code, result, log = self.cli("create-version", path, inspected["inputDataIdentity"], dest)
                self.assertEqual(code, 2, log)
                self.assertEqual(result["code"], "model_scale_invalid_gaussian_scales")
                self.assertFalse(dest.exists())
                self.assertEqual(path.read_bytes(), original)

    def test_mixed_scale_unit_equivalence_and_inverse_preserve_prior_version(self):
        path, data = self.gaussian(2)
        data.dtype.names = tuple(k.upper() if k.startswith(("opacity", "rot_", "scale_")) else k for k in data.dtype.names)
        PlyData([PlyElement.describe(data, "vertex")]).write(path)
        original = path.read_bytes()

        def scale(source, distance, unit, name):
            code, inspected, log = self.cli("inspect", source)
            self.assertEqual(code, 0, log)
            identity = inspected["inputDataIdentity"]
            request = {"schema": "gsw.scale_constraints/1", "input_data_identity": identity,
                       "input_frame": "source", "mode": "scale_only", "fit_tolerance_m": 1e-8,
                       "constraints": [{"id": "edge", "kind": "distance", "role": "fit",
                           "source_a": [0., 0., 0.], "source_b": [2., 0., 0.], "reference_distance": distance,
                           "reference_unit": unit, "reference_id": "ruler", "provenance": {"source": "generated"}}]}
            code, result, log = self.cli("create-version", source, identity, self.root / name, request=request)
            self.assertEqual(code, 0, log)
            return Path(result["modelPath"])

        quarter = scale(path, .5, "m", "quarter")
        before = quarter.read_bytes()
        self.assertEqual(scale(path, 50., "cm", "equivalent").read_bytes(), before)
        small = PlyData.read(quarter, mmap=False)["vertex"].data
        restored = PlyData.read(scale(quarter, 8., "m", "restored"), mmap=False)["vertex"].data
        for k in ("SCALE_0", "SCALE_1"):
            self.assertEqual(small[k][0], np.float32(float(data[k][0]) + math.log(.25)))
        for k in data.dtype.names:
            np.testing.assert_allclose(restored[k], data[k], rtol=0., atol=3e-7)
        self.assertEqual(quarter.read_bytes(), before)
        self.assertEqual(path.read_bytes(), original)

    def metric_package(self, kind):
        from native.backend import camera_scale_export
        from native.backend.tests.test_camera_scale_export import CameraScaleExportTests
        from native.backend.tests.test_quality_mip_export import QualityMipExportTests
        from native.backend.tests.test_recorded_ply_export import RecordedPlyExportTests

        fixture = (QualityMipExportTests() if kind == "mip" else
                   RecordedPlyExportTests() if kind == "points" else CameraScaleExportTests())
        fixture.root = self.root
        if kind == "mip":
            source, _, _, _ = fixture.fixture()
        elif kind == "points":
            source, _, _ = fixture.point_fixture()
        else:
            source, _, record = fixture.fixture(kind)
            pose = np.eye(4)
            pose[:3, 3] = [5., 1., 2.]
            record["views"] = [dict(view_id="view", split="train", width=12, height=8,
                K=[[12., 0., 6.], [0., 12., 4.], [0., 0., 1.]], training_c2w_opencv=pose.tolist())]
            source.with_suffix(".camera-scale.json").write_text(json.dumps(record), encoding="utf-8")
        folder = self.root / ("移動 " + kind)
        folder.mkdir()
        model = folder / "座標.metric-m.ply"
        camera_scale_export.export_recorded_ply(source, model, mode="metric", representation="auto")
        return model

    def test_version_archives_the_bound_camera_under_its_recorded_name(self):
        from native.backend import camera_scale_export

        for kind in ("2dgs", "3dgs", "points"):
            with self.subTest(kind=kind):
                model = self.metric_package(kind)
                camera = model.with_suffix(".cameras.json")
                metadata = model.with_suffix(".camera-scale.json")
                before = [p.read_bytes() for p in (model, metadata, camera)]
                code, info, log = self.cli("inspect", model)
                self.assertEqual(code, 0, log)
                target = self.root / ("version-" + kind)
                code, result, log = self.cli("create-version", model, info["inputDataIdentity"], target)
                self.assertEqual(code, 0, log)
                self.assertEqual([p.read_bytes() for p in (model, metadata, camera)], before)
                model.parent.rename(self.root / ("retained-" + kind))
                moved = target.rename(self.root / ("移動済 " + kind))
                archived = moved / "source/original.ply"
                archived_camera = archived.parent / camera.name
                self.assertEqual([p.read_bytes() for p in (archived, archived.with_suffix(".camera-scale.json"),
                                                            archived_camera)], before)
                checked = camera_scale_export.inspect_coordinate_metadata(archived)
                self.assertEqual((checked["current_frame"], checked["current_unit"]), ("canonical", "m"))
                self.assertEqual(Path(checked["camera_path"]), archived_camera)
                restored = self.root / (kind + "-copy.ply")
                camera_scale_export.export_recorded_ply(archived, restored, mode="preserve", representation="auto")
                cameras = json.loads(archived_camera.read_bytes())
                self.assertEqual(json.loads(restored.with_suffix(".cameras.json").read_bytes())["views"], cameras["views"])
                self.assertEqual(cameras["camera_count"], 1)
                if kind != "points":
                    self.assertAlmostEqual(cameras["views"][0]["c2w_opencv"][0][3], .25)
                    self.assertAlmostEqual(PlyData.read(moved / "scaled.ply")["vertex"]["x"][0], .15)

    def test_version_refuses_missing_or_conflicting_camera_then_accepts_restored_file(self):
        from native.backend import camera_scale_export

        model = self.metric_package("3dgs")
        other = self.root / "centimetres.ply"
        camera_scale_export.export_recorded_ply(model, other, mode="metric", output_unit="cm")
        camera = model.with_suffix(".cameras.json")
        target = self.root / "retry"
        code, info, log = self.cli("inspect", model)
        self.assertEqual(code, 0, log)
        retained = camera.rename(self.root / camera.name)
        for reason in ("camera_scale_export_camera_reference_missing", "camera_scale_export_camera_hash_mismatch"):
            if reason.endswith("hash_mismatch"):
                shutil.copyfile(other.with_suffix(".cameras.json"), camera)
            before = {p: p.read_bytes() for p in model.parent.iterdir()}
            code, error, log = self.cli("create-version", model, info["inputDataIdentity"], target)
            self.assertEqual(code, 2, log)
            self.assertEqual(error["code"], reason)
            self.assertFalse(target.exists())
            self.assertEqual({p: p.read_bytes() for p in model.parent.iterdir()}, before)
        camera.rename(self.root / "retained-cm.json")
        retained.rename(camera)
        code, result, log = self.cli("create-version", model, info["inputDataIdentity"], target)
        self.assertEqual(code, 0, log)
        self.assertEqual((target / "source" / camera.name).read_bytes(), camera.read_bytes())

    def test_version_checks_archived_textures_against_the_coordinate_export(self):
        from native.backend import camera_scale_export
        from native.backend.tests.test_recorded_ply_export import RecordedPlyExportTests

        fixture = RecordedPlyExportTests()
        fixture.root = self.root
        source, _, _, _, contract = fixture.mesh_fixture()
        mesh = PlyData.read(source, mmap=False)
        mesh.comments = ["TextureFile first.png", "TextureFile second.png"]
        for name, color in (("first.png", "red"), ("second.png", "blue")):
            Image.new("RGB", (2, 2), color).save(self.root / name)
        mesh.write(source)
        contract["ply_sha256"] = fixture.hash(source)
        source.with_suffix(".camera-scale.json").write_text(json.dumps(contract), encoding="utf-8")
        model = self.root / "mesh.ply"
        receipt = camera_scale_export.export_recorded_ply(source, model, mode="metric", representation="mesh")
        first, second = [self.root / a["path"] for a in receipt["assets"]]
        saved = first.rename(self.root / "retained.png")
        shutil.copyfile(second, first)
        target = self.root / "archive"
        code, info, log = self.cli("inspect", model)
        self.assertEqual(code, 0, log)
        code, error, log = self.cli("create-version", model, info["inputDataIdentity"], target)
        self.assertEqual(code, 2, log)
        self.assertEqual(error["code"], "camera_scale_export_asset_hash_mismatch")
        self.assertFalse(target.exists())
        self.assertEqual(first.read_bytes(), second.read_bytes())
        first.rename(self.root / "other.png")
        saved.rename(first)
        code, info, log = self.cli("inspect", model)
        self.assertEqual(code, 0, log)
        code, result, log = self.cli("create-version", model, info["inputDataIdentity"], target)
        self.assertEqual(code, 0, log)
        archived = target.rename(self.root / "moved") / "source/original.ply"
        self.assertEqual(camera_scale_export.inspect_coordinate_metadata(archived)["current_unit"], "m")
        for asset in receipt["assets"]:
            self.assertEqual(fixture.hash(archived.parent / asset["path"]), asset["sha256"])

    def test_legacy_export_without_a_camera_reference_stays_portable(self):
        from native.backend import camera_scale_export

        model = self.metric_package("3dgs")
        legacy = self.root / "legacy.ply"
        legacy.write_bytes(model.read_bytes())
        record = json.loads(model.with_suffix(".camera-scale.json").read_bytes())
        digest = record["ply_sha256"]
        previous = dict(schema="gsw.coordinate_export/1", success=True, output_frame="canonical",
                        output_unit="m", input_sha256=digest, output_sha256=digest, ply_sha256=digest,
                        training_contract=record)
        legacy.with_suffix(".camera-scale.json").write_text(json.dumps(previous), encoding="utf-8")
        target = self.root / "legacy-version"
        code, info, log = self.cli("inspect", legacy)
        self.assertEqual(code, 0, log)
        code, result, log = self.cli("create-version", legacy, info["inputDataIdentity"], target)
        self.assertEqual(code, 0, log)
        archived = target / "source/original.ply"
        self.assertIsNone(camera_scale_export.inspect_coordinate_metadata(archived)["camera_path"])
        self.assertEqual(list(archived.parent.glob("*.cameras.json")), [])

    def test_model_reports_and_version_cannot_claim_reserved_quality_path(self):
        from native.backend import camera_scale_export

        model = self.metric_package("points")
        quality = model.with_suffix(".quality.json")
        source = {p: p.read_bytes() for p in model.parent.iterdir()}
        metadata = camera_scale_export.inspect_coordinate_metadata(model)
        code, inspection, log = self.cli("inspect", model)
        self.assertEqual(code, 0, log)
        identity = inspection["inputDataIdentity"]
        destination = self.root / "version"
        report = self.root / quality.name
        for operation, folder, output, error in (
                ("inspect", None, quality, "camera_scale_cannot_overwrite_input"),
                ("solve", None, quality, "camera_scale_cannot_overwrite_input"),
                ("create-version", destination, quality, "camera_scale_cannot_overwrite_input"),
                ("create-version", quality, report, "model_scale_unsafe_destination")):
            with self.subTest(operation=operation, output=output):
                code, result, log = self.cli(operation, model, identity, folder, report=output)
                self.assertEqual(code, 2, log)
                self.assertEqual(result["code"], error)
                self.assertFalse(destination.exists())
                self.assertFalse(report.exists())
                self.assertEqual({p: p.read_bytes() for p in model.parent.iterdir()}, source)
                self.assertEqual(camera_scale_export.inspect_coordinate_metadata(model), metadata)

        # A separate directory may contain a report with the same basename.
        code, result, log = self.cli("create-version", model, identity, destination, report=report)
        self.assertEqual(code, 0, log)
        self.assertEqual(result["reportSha256"], hashlib.sha256(report.read_bytes()).hexdigest())
        self.assertEqual((destination / "source/original.ply").read_bytes(), source[model])
        self.assertEqual({p: p.read_bytes() for p in model.parent.iterdir()}, source)
        self.assertEqual(camera_scale_export.inspect_coordinate_metadata(model), metadata)

    def test_model_output_cannot_claim_camera_path_needed_by_portable_projects(self):
        model = self.model
        source = model.read_bytes()
        code, inspected, log = self.cli("inspect", model)
        self.assertEqual(code, 0, log)
        identity = inspected["inputDataIdentity"]
        separate = self.root / "reports"
        separate.mkdir()
        for cameras in (model.with_suffix(".cameras.json"), model.parent / "cameras.json"):
            version = self.root / ("version-" + cameras.stem)
            report = separate / cameras.name
            for op, folder, output, error in (
                    ("inspect", None, cameras, "camera_scale_cannot_overwrite_input"),
                    ("solve", None, cameras, "camera_scale_cannot_overwrite_input"),
                    ("create-version", version, cameras, "camera_scale_cannot_overwrite_input"),
                    ("create-version", cameras, report, "model_scale_unsafe_destination")):
                with self.subTest(op=op, folder=folder, name=cameras.name):
                    code, result, log = self.cli(op, model, identity, folder, report=output)
                    self.assertEqual(code, 2, log)
                    self.assertEqual(result["code"], error)
                    self.assertFalse(cameras.exists())
                    self.assertFalse(version.exists())
                    self.assertFalse(report.exists())
                    self.assertEqual(model.read_bytes(), source)
            code, result, log = self.cli("create-version", model, identity, version, report=report)
            self.assertEqual(code, 0, log)
            self.assertEqual(result["reportSha256"], hashlib.sha256(report.read_bytes()).hexdigest())
            self.assertEqual((version / "source/original.ply").read_bytes(), source)
            self.assertFalse(cameras.exists())
            self.assertEqual(model.read_bytes(), source)

    def test_bound_model_does_not_reserve_the_legacy_camera_fallback(self):
        model = self.metric_package("points")
        source = {p: p.read_bytes() for p in model.parent.iterdir()}
        report = model.parent / "cameras.json"
        code, result, log = self.cli("inspect", model, report=report)
        self.assertEqual(code, 0, log)
        self.assertEqual(result["reportSha256"], hashlib.sha256(report.read_bytes()).hexdigest())
        self.assertEqual({p: p.read_bytes() for p in source}, source)

    def test_model_only_scale_does_not_create_a_full_mip_version_without_rebound_quality(self):
        from native.backend import camera_scale_export

        model = self.metric_package("mip")
        quality = model.with_suffix(".quality.json")
        code, info, log = self.cli("inspect", model)
        self.assertEqual(code, 0, log)
        target = self.root / "mip-version"
        for reason in ("model_scale_unsupported_sidecar", "quality_mip_sidecar_required"):
            if reason == "quality_mip_sidecar_required":
                quality.rename(self.root / quality.name)
            before = {p: p.read_bytes() for p in model.parent.iterdir()}
            code, error, log = self.cli("create-version", model, info["inputDataIdentity"], target)
            self.assertEqual(code, 2, log)
            self.assertEqual(error["code"], reason)
            self.assertFalse(target.exists())
            self.assertEqual({p: p.read_bytes() for p in model.parent.iterdir()}, before)
        (self.root / quality.name).rename(quality)
        copy = self.root / "mip-copy.ply"
        camera_scale_export.export_recorded_ply(model, copy, mode="preserve")
        self.assertEqual(camera_scale_export.inspect_coordinate_metadata(copy)["quality"]["representation"], "fused")

    def test_model_only_inspection_and_scale_version_need_no_fake_cameras_and_preserve_input(self):
        before = self.model.read_bytes()
        code, inspection, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        envelope = json.loads(Path(inspection["reportPath"]).read_text(encoding="utf-8"))
        self.assertEqual(envelope["schema"], "gsw.scale_input/1")
        self.assertEqual(envelope["kind"], "model")
        self.assertEqual(envelope["views"], [])
        self.assertEqual(envelope["data_identity"], inspection["inputDataIdentity"])
        self.assertEqual(envelope["model"]["sha256"], hashlib.sha256(before).hexdigest())
        self.assertNotIn("splits", envelope)
        destination = self.root / "new-model-version"
        code, result, log = self.cli("create-version", identity=envelope["data_identity"], destination=destination)
        self.assertEqual(code, 0, log)
        self.assertEqual(result["summary"]["representation"], "baked_model")
        output = Path(result["modelPath"])
        data = PlyData.read(output)["vertex"].data
        np.testing.assert_array_equal(data["x"], [3., 6., 3.])
        np.testing.assert_array_equal(data["y"], [6., 6., 9.])
        np.testing.assert_array_equal(data["z"], [9., 9., 9.])
        np.testing.assert_array_equal(data["red"], [10, 20, 30])
        sidecar = json.loads(output.with_suffix(".camera-scale.json").read_text(encoding="utf-8"))
        self.assertEqual(sidecar["schema"], "gsw.model_scale_export/1")
        self.assertEqual(sidecar["coordinate_frame"], "metric")
        self.assertEqual(sidecar["model_geometry_accuracy"], "not_measured")
        self.assertEqual(sidecar["ply_sha256"], hashlib.sha256(output.read_bytes()).hexdigest())
        self.assertEqual(sidecar["scale"]["status"], "constraint_derived")
        self.assertEqual(sidecar["input_model"]["sha256"], hashlib.sha256(before).hexdigest())
        self.assertEqual(self.model.read_bytes(), before)
        self.assertFalse(os.path.samefile(self.model, destination / "source/original.ply"))

    def test_both_gaussian_dimensions_rotate_scale_covariance_and_normals_with_wxyz_quaternions(self):
        for dimensions in (2, 3):
            with self.subTest(dimensions=dimensions):
                model, original = self.gaussian(dimensions)
                code, inspected, log = self.cli("inspect", model)
                self.assertEqual(code, 0, log)
                identity = inspected["inputDataIdentity"]
                code, result, log = self.cli("create-version", model, identity, self.root / ("rotated-" + str(dimensions)),
                                             request=self.alignment_request(identity))
                self.assertEqual(code, 0, log)
                vertices = PlyData.read(result["modelPath"])["vertex"].data
                np.testing.assert_allclose([vertices[name][0] for name in ("x", "y", "z")], [6., 22., 36.], atol=2e-13)
                np.testing.assert_allclose([vertices["rot_" + str(index)][0] for index in range(4)],
                                           [math.sqrt(.5), 0., 0., math.sqrt(.5)], atol=1e-7)
                np.testing.assert_allclose([vertices["cov_" + str(index)][0] for index in range(6)],
                                           [16., 0., 0., 4., 0., 36.], atol=2e-13)
                np.testing.assert_allclose([vertices[name][0] for name in ("nx", "ny", "nz")], [0., 1., 0.], atol=1e-14)
                for index in range(dimensions):
                    self.assertAlmostEqual(float(vertices["scale_" + str(index)][0]), -2. - index + math.log(2.), places=6)
                for name in ("opacity", "f_dc_0", "f_dc_1", "f_dc_2"):
                    self.assertEqual(vertices[name].tobytes(), original[name].tobytes())

    def test_model_rotation_does_not_truncate_integral_quaternions(self):
        for dimensions in (2, 3):
            with self.subTest(dimensions=dimensions):
                path, base = self.gaussian(dimensions)
                data = np.empty(1, dtype=[(k, "i2" if k.startswith("rot_") else "f4") for k in base.dtype.names])
                for name in data.dtype.names:
                    data[name] = base[name]
                PlyData([PlyElement.describe(data, "vertex")], byte_order=">").write(path)
                original = path.read_bytes()
                code, inspected, log = self.cli("inspect", path)
                self.assertEqual(code, 0, log)
                identity = inspected["inputDataIdentity"]
                for rotate in (False, True):
                    dest = self.root / f"integral-{dimensions}-{rotate}"
                    request = self.alignment_request(identity) if rotate else None
                    code, result, log = self.cli("create-version", path, identity, dest, request=request)
                    self.assertEqual(code, 0, log)
                    values = PlyData.read(result["modelPath"], mmap=False)["vertex"].data
                    keys = ["rot_" + str(i) for i in range(4)]
                    expected = [math.sqrt(.5), 0., 0., math.sqrt(.5)] if rotate else [1, 0, 0, 0]
                    np.testing.assert_allclose([values[k][0] for k in keys], expected, rtol=0, atol=1e-12)
                    for k in keys:
                        self.assertEqual(values.dtype[k].kind, "f" if rotate else "i")
                    self.assertEqual(values.dtype.names, data.dtype.names)
                    self.assertEqual((dest / "source/original.ply").read_bytes(), original)
                    self.assertEqual(path.read_bytes(), original)

    def test_model_scale_uses_full_precision_before_storing_log_scales(self):
        for dimensions in (2, 3):
            with self.subTest(dimensions=dimensions):
                path, data = self.gaussian(dimensions)
                data["scale_0"] = -math.log(2.)
                for i in range(4):
                    data["rot_" + str(i)] = i + 1
                PlyData([PlyElement.describe(data, "vertex")]).write(path)
                code, inspected, log = self.cli("inspect", path)
                self.assertEqual(code, 0, log)
                identity = inspected["inputDataIdentity"]
                dest = self.root / f"scale-{dimensions}"
                code, result, log = self.cli("create-version", path, identity, dest,
                                             request=self.alignment_request(identity))
                self.assertEqual(code, 0, log)
                values = PlyData.read(result["modelPath"], mmap=False)["vertex"].data
                scale = json.loads((dest / "transform.json").read_bytes())["transform"]["s"]
                expected = np.float32(float(data["scale_0"][0]) + math.log(scale))
                self.assertEqual(values["scale_0"][0], expected)
                expected_q = (np.array([-3., -1., 5., 5.]) / math.sqrt(60.)).astype("f4")
                np.testing.assert_array_equal([values["rot_" + str(i)][0] for i in range(4)], expected_q)

    def test_directional_sh_rotation_is_an_explicit_unbaked_manifest_not_a_model(self):
        model, _ = self.gaussian(sh=True)
        before = model.read_bytes()
        code, inspected, log = self.cli("inspect", model)
        self.assertEqual(code, 0, log)
        identity = inspected["inputDataIdentity"]
        destination = self.root / "unbaked-rotation"
        code, result, log = self.cli("create-version", model, identity, destination, request=self.alignment_request(identity))
        self.assertEqual(code, 0, log)
        self.assertEqual(result["summary"]["representation"], "transform_manifest")
        self.assertEqual(result["modelPath"], "")
        self.assertFalse((destination / "scaled.ply").exists())
        transform = json.loads((destination / "transform.json").read_text(encoding="utf-8"))
        self.assertFalse(transform["transform"]["applied"])
        self.assertEqual(transform["reason"], "directional_sh_rotation_unsupported")
        self.assertEqual((destination / "source/original.ply").read_bytes(), before)
        self.assertEqual(model.read_bytes(), before)

    def test_model_alignment_rotates_mixed_case_vertex_and_face_normals(self):
        vertices = np.zeros(3, dtype=[(k, "f4") for k in ("x", "y", "z", "nx", "Ny", "NZ")])
        vertices["x"], vertices["y"], vertices["z"] = 1, [0, 1, 0], [0, 0, 1]
        vertices["nx"] = 1.
        faces = np.zeros(1, dtype=[("vertex_indices", "O"), ("NZ", "f4"), ("NY", "f4"), ("NX", "f4")])
        faces["vertex_indices"][0] = np.array([0, 1, 2])
        faces["NX"] = 1.
        PlyData([PlyElement.describe(vertices, "vertex"), PlyElement.describe(faces, "face")]).write(self.model)
        before = self.model.read_bytes()
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        identity = inspected["inputDataIdentity"]
        destination = self.root / "aligned"
        code, result, log = self.cli("create-version", identity=identity, destination=destination,
                                     request=self.alignment_request(identity))
        self.assertEqual(code, 0, log)
        self.assertEqual(self.model.read_bytes(), before)
        self.assertEqual((destination / "source/original.ply").read_bytes(), before)
        output = PlyData.read(result["modelPath"], mmap=False)
        for element, fields in ((output["vertex"], ("nx", "Ny", "NZ")), (output["face"], ("NX", "NY", "NZ"))):
            values = np.column_stack([element[k] for k in fields])
            self.assertEqual(values.dtype.itemsize, 8)
            np.testing.assert_allclose(values, np.tile([0., 1., 0.], (element.count, 1)), rtol=0., atol=1.e-12)

    def test_ambiguous_face_normal_stops_rotation_and_allows_scale_only_retry(self):
        vertex = PlyData.read(self.model, mmap=False)["vertex"]
        face = np.zeros(1, dtype=[("vertex_indices", "O"), ("nx", "f4"), ("ny", "f4"), ("nz", "f4"), ("NZ", "f4")])
        face["vertex_indices"][0] = np.array([0, 1, 2])
        face["nz"], face["NZ"] = 1., .25
        PlyData([vertex, PlyElement.describe(face, "face")]).write(self.model)
        before = self.model.read_bytes()
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        identity = inspected["inputDataIdentity"]
        destination = self.root / "retry"
        code, result, log = self.cli("create-version", identity=identity, destination=destination,
                                     request=self.alignment_request(identity))
        self.assertEqual(code, 2, log)
        self.assertEqual(result["code"], "model_scale_incomplete_normals")
        self.assertFalse(destination.exists())
        code, result, log = self.cli("create-version", identity=identity, destination=destination)
        self.assertEqual(code, 0, log)
        saved = PlyData.read(result["modelPath"], mmap=False)["face"]
        for name in ("nx", "ny", "nz", "NZ"):
            np.testing.assert_array_equal(saved[name], face[name])
        self.assertEqual(self.model.read_bytes(), before)

    def test_sloped_point_and_mesh_tangent_frames_rotate_with_the_geometry(self):
        # Along the triangle edges T=(1,0,0), B=(0,3,4)/5. The alignment
        # rotates +90 degrees about Z, doubles lengths and translates points.
        fields = [(prefix + axis, kind) for prefix, kind in (("tangent_", "f4"), ("bitangent_", "f8"))
                  for axis in "xyz"]
        vertices = np.zeros(3, dtype=[(k, "f8") for k in ("x", "y", "z", "nx", "ny", "nz")] + fields)
        vertices["x"], vertices["y"], vertices["z"] = [1, 3, 1], [2, 2, 5], [3, 3, 7]
        vertices["ny"], vertices["nz"] = -.8, .6
        # Face directions are independent of the presence of face normals.
        faces = np.zeros(1, dtype=[("vertex_indices", "O"), ("texcoord", "O"), ("material_index", "u2")] + fields)
        faces["vertex_indices"][0] = np.array([0, 1, 2], dtype="i4")
        faces["texcoord"][0] = np.array([0., 0., 1., 0., 0., 1.], dtype="f4")
        faces["material_index"] = 320
        for data in (vertices, faces):
            data["tangent_x"], data["bitangent_y"], data["bitangent_z"] = 1., .6, .8
        for kind in ("points", "mesh"):
            elements = [PlyElement.describe(vertices, "vertex")]
            if kind == "mesh":
                elements.append(PlyElement.describe(faces, "face", val_types={"texcoord": "f4"}))
            path = self.root / (kind + ".ply")
            PlyData(elements).write(path)
            before = path.read_bytes()
            code, inspected, log = self.cli("inspect", path)
            self.assertEqual(code, 0, log)
            identity = inspected["inputDataIdentity"]
            dest = self.root / (kind + "-aligned")
            code, result, log = self.cli("create-version", path, identity, dest, request=self.alignment_request(identity))
            self.assertEqual(code, 0, log)
            self.assertEqual(path.read_bytes(), before)
            self.assertEqual((dest / "source/original.ply").read_bytes(), before)
            output = PlyData.read(result["modelPath"], mmap=False)
            xyz = np.column_stack([output["vertex"][key] for key in "xyz"])
            np.testing.assert_allclose(xyz, [[6, 22, 36], [6, 26, 36], [0, 22, 44]], rtol=0, atol=1.e-12)
            if kind == "mesh":
                for key in ("vertex_indices", "texcoord", "material_index"):
                    np.testing.assert_array_equal(output["face"][key][0], faces[key][0])
            for element in elements:
                with self.subTest(kind=kind, element=element.name):
                    data = output[element.name].data
                    for key, dtype in fields:
                        self.assertEqual(data.dtype[key].itemsize, np.dtype(dtype).itemsize)
                    tangent = np.column_stack([data["tangent_" + k] for k in "xyz"])
                    bitangent = np.column_stack([data["bitangent_" + k] for k in "xyz"])
                    np.testing.assert_allclose(tangent, np.tile([0., 1., 0.], (len(data), 1)), rtol=0, atol=1.e-12)
                    np.testing.assert_allclose(bitangent, np.tile([-.6, 0., .8], (len(data), 1)), rtol=0, atol=1.e-12)
                    if element.name == "vertex":
                        normal = np.column_stack([data[k] for k in ("nx", "ny", "nz")])
                        np.testing.assert_allclose(np.cross(tangent, bitangent), normal, rtol=0, atol=1.e-12)

    def test_scale_only_and_unrecognized_tangent_properties_keep_their_values(self):
        fields = [("tangent_" + axis, "f4") for axis in "xyz"]
        vertices = np.zeros(1, dtype=[(key, "f4") for key in "xyz"] + fields + [("bitangent_x", "f8")])
        vertices["tangent_y"], vertices["bitangent_x"] = 1., .125
        other = np.zeros(1, dtype=fields)
        other["tangent_z"], other["tangent_y"] = .2, -.5
        PlyData([PlyElement.describe(vertices, "vertex"), PlyElement.describe(other, "sample")]).write(self.model)
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        identity = inspected["inputDataIdentity"]
        for name, request in (("scale", None), ("align", self.alignment_request(identity))):
            code, result, log = self.cli("create-version", self.model, identity, self.root / name, request=request)
            self.assertEqual(code, 0, log)
            output = PlyData.read(result["modelPath"], mmap=False)
            np.testing.assert_array_equal(output["sample"].data, other)
            np.testing.assert_array_equal(output["vertex"]["bitangent_x"], vertices["bitangent_x"])
            if name == "scale":
                np.testing.assert_array_equal(output["vertex"].data, vertices)

    def test_invalid_rotated_tangents_do_not_publish_and_allow_retry(self):
        fields = [("tangent_" + axis, "f4") for axis in "xyz"]
        vertices = np.zeros(1, dtype=[(key, "f4") for key in "xyz"] + fields)
        target = self.root / "retry"
        for name, value in (("nonfinite", np.nan), ("overflow", np.finfo("f4").max), ("valid", .5)):
            path = self.root / (name + ".ply")
            vertices["tangent_x"], vertices["tangent_y"] = value, value
            PlyData([PlyElement.describe(vertices, "vertex")]).write(path)
            original = path.read_bytes()
            code, inspected, log = self.cli("inspect", path)
            self.assertEqual(code, 0, log)
            identity = inspected["inputDataIdentity"]
            request = self.alignment_request(identity)
            # Rotating by 45 degrees makes the y component sqrt(2) * value.
            for row in request["constraints"]:
                x, y, z = row["source_xyz"]
                row["reference_xyz"] = [(x - y) / math.sqrt(2.), (x + y) / math.sqrt(2.), z]
            code, result, log = self.cli("create-version", path, identity, target, request=request)
            self.assertEqual(path.read_bytes(), original)
            if name == "valid":
                self.assertEqual(code, 0, log)
                data = PlyData.read(result["modelPath"], mmap=False)["vertex"].data
                self.assertAlmostEqual(data["tangent_y"][0], math.sqrt(.5), places=6)
            else:
                self.assertEqual(code, 2, log)
                self.assertEqual(result["code"], "model_scale_nonfinite_geometry")
                self.assertFalse(target.exists())

    def test_mesh_faces_uv_and_owned_texture_survive_while_asset_bytes_bind_identity(self):
        vertices = PlyData.read(self.model)["vertex"].data.copy()
        faces = np.empty(1, dtype=[("vertex_indices", "O"), ("texcoord", "O"), ("material", "u1")])
        faces["vertex_indices"][0] = np.array([0, 1, 2], dtype="i4")
        faces["texcoord"][0] = np.array([0., 0., 1., 0., 0., 1.], dtype="f4")
        faces["material"] = 7
        texture = self.root / "nested/texture image.png"
        texture.parent.mkdir()
        Image.new("RGB", (4, 4), (120, 30, 50)).save(texture)
        texture_bytes = texture.read_bytes()
        PlyData([PlyElement.describe(vertices, "vertex"), PlyElement.describe(faces, "face")],
                comments=['TextureFile "nested/texture image.png"']).write(self.model)
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        identity = inspected["inputDataIdentity"]
        relocated = self.root / "relocated"
        (relocated / "nested").mkdir(parents=True)
        shutil.copyfile(self.model, relocated / "renamed.ply")
        shutil.copyfile(texture, relocated / "nested/texture image.png")
        code, moved, log = self.cli("inspect", relocated / "renamed.ply")
        self.assertEqual(code, 0, log)
        self.assertEqual(moved["inputDataIdentity"], identity)
        destination = self.root / "mesh-version"
        code, result, log = self.cli("create-version", identity=identity, destination=destination)
        self.assertEqual(code, 0, log)
        output = PlyData.read(result["modelPath"])
        np.testing.assert_array_equal(output["face"].data["vertex_indices"][0], [0, 1, 2])
        np.testing.assert_array_equal(output["face"].data["texcoord"][0], faces["texcoord"][0])
        np.testing.assert_array_equal(output["face"].data["material"], [7])
        comment = next(value for value in output.comments if value.startswith("TextureFile "))
        owned_texture = destination / comment[len("TextureFile "):]
        self.assertEqual(owned_texture.read_bytes(), texture_bytes)
        self.assertFalse(os.path.samefile(owned_texture, texture))
        self.assertEqual((destination / "source/nested/texture image.png").read_bytes(), texture_bytes)
        Image.new("RGB", (4, 4), (1, 2, 3)).save(texture)
        code, changed, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        self.assertNotEqual(changed["inputDataIdentity"], identity)
        code, error, log = self.cli("create-version", identity=identity, destination=self.root / "stale-texture")
        self.assertEqual(code, 2, log)
        self.assertEqual(error["code"], "model_scale_input_identity_mismatch")
        self.assertFalse((self.root / "stale-texture").exists())

    def test_mixed_position_names_stay_bound_to_the_inspected_header_and_scaled_version(self):
        data = np.zeros(2, dtype=[("Z", "i4"), ("label", "u2"), ("X", "f8"), ("y", "f4")])
        data["X"] = [-4500000.125, -4500000.125 + 1. / 1024]
        data["y"], data["Z"], data["label"] = 650000.25, -329, [513, 514]
        PlyData([PlyElement.describe(data, "vertex")], byte_order=">").write(self.model)
        before = self.model.read_bytes()
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        envelope = json.loads(Path(inspected["reportPath"]).read_bytes())
        header = envelope["model"]["header"]["elements"][0]["properties"]
        self.assertEqual(tuple(p["name"] for p in header), data.dtype.names)
        destination = self.root / "scaled"
        code, result, log = self.cli("create-version", identity=inspected["inputDataIdentity"], destination=destination)
        self.assertEqual(code, 0, log)
        path = Path(result["modelPath"])
        output = PlyData.read(path, mmap=False)["vertex"].data
        self.assertEqual(output.dtype.names, data.dtype.names)
        for name in ("X", "y", "Z"):
            self.assertEqual(output.dtype[name], np.dtype("f8"))
            np.testing.assert_array_equal(output[name], data[name].astype(np.float64) * 3.)
        np.testing.assert_array_equal(output["label"], data["label"])
        code, reopened, log = self.cli("inspect", path)
        self.assertEqual(code, 0, log)
        self.assertEqual(reopened["summary"]["modelSha256"], hashlib.sha256(path.read_bytes()).hexdigest())
        self.assertEqual(self.model.read_bytes(), before)
        self.assertEqual((destination / "source/original.ply").read_bytes(), before)

    def test_duplicate_coordinate_axis_does_not_issue_an_inspection_identity(self):
        for kind in ("f8", "O"):
            with self.subTest(kind=kind):
                data = np.zeros(1, dtype=[("x", "f8"), ("y", "f8"), ("z", "f8"), ("X", kind)])
                data["X"][0] = np.array([1]) if kind == "O" else 1.
                PlyData([PlyElement.describe(data, "vertex")]).write(self.model)
                before = {p: p.read_bytes() for p in self.root.iterdir()}
                code, result, log = self.cli("inspect")
                self.assertEqual(code, 2, log)
                self.assertEqual(result["code"], "model_scale_missing_xyz")
                self.assertNotIn("inputDataIdentity", result)
                self.assertEqual({p: p.read_bytes() for p in self.root.iterdir()}, before)

    def test_large_origin_keeps_submillimetre_detail_in_double_output(self):
        vertices = PlyData.read(self.model)["vertex"].data.copy()
        vertices["x"] = [1_000_000.001, 1_000_000.002, 1_000_000.003]
        PlyData([PlyElement.describe(vertices, "vertex")]).write(self.model)
        before = self.model.read_bytes()
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        code, result, log = self.cli("create-version", identity=inspected["inputDataIdentity"],
                                     destination=self.root / "large-origin")
        self.assertEqual(code, 0, log)
        output = PlyData.read(result["modelPath"])["vertex"].data
        self.assertEqual(output.dtype.fields["x"][0].itemsize, 8)
        np.testing.assert_allclose(output["x"], [3_000_000.003, 3_000_000.006, 3_000_000.009], rtol=0., atol=5e-10)
        self.assertEqual(self.model.read_bytes(), before)

    def test_baked_model_uses_archived_source_even_if_live_file_changes_and_reverts(self):
        from native.backend import model_scale_version as versions
        model = self.root / "source.ply"
        original = (b"ply\nformat ascii 1.0\nelement vertex 1\nproperty double x\nproperty double y\n"
                    b"property double z\nend_header\n2 3 4\n")
        model.write_bytes(original)
        identity = versions.inspect_model_scale_input(model)["data_identity"]
        def progress(event):
            if event["stage"] == "copy_model_asset":
                model.write_bytes(original.replace(b"2 3 4", b"8 3 4"))
            elif event["stage"] == "transform_model":
                model.write_bytes(original)
        destination = self.root / "snapshot"
        result = versions.create_scaled_model_version(model, self.alignment_request(identity), destination,
                                                      identity, progress=progress)
        vertex = PlyData.read(result["modelPath"])["vertex"].data[0]
        np.testing.assert_allclose([vertex[k] for k in ("x", "y", "z")], [4., 24., 38.], atol=1e-10, rtol=0.)
        self.assertEqual((destination / "source/original.ply").read_bytes(), original)
        self.assertEqual(model.read_bytes(), original)

    def test_cancel_during_actual_transform_removes_only_owned_staging(self):
        from native.backend import model_scale_version as model_versions
        envelope = model_versions.inspect_model_scale_input(self.model)
        request = self.alignment_request(envelope["data_identity"])
        original = self.model.read_bytes()
        cancelled = [False]
        def progress(value):
            if value["stage"] == "transform_model":
                cancelled[0] = True
        destination = self.root / "cancelled-version"
        with self.assertRaises(model_versions.ModelScaleVersionError) as raised:
            model_versions.create_scaled_model_version(self.model, request, destination, envelope["data_identity"],
                cancelled=lambda: cancelled[0], progress=progress)
        self.assertEqual(raised.exception.code, "model_scale_cancelled")
        self.assertFalse(destination.exists())
        self.assertFalse(list(self.root.glob(".*.preparing-model-*")))
        self.assertEqual(self.model.read_bytes(), original)

    def test_legal_deep_model_version_is_not_lengthened_by_staging(self):
        before = self.model.read_bytes()
        code, inspection, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        parent = self.root
        destination = parent / "version"
        while len(str(destination)) < 211:
            missing = 211 - len(str(destination))
            if missing == 1:
                destination = destination.with_name(destination.name + "p")
                break
            parent = parent / ("p" * min(30, missing - 1))
            destination = parent / "version"
        parent.mkdir(parents=True, exist_ok=True)
        final_descriptor = destination / "source/input_descriptor.json"
        old_stage = destination.with_name("." + destination.name + ".preparing-model-" + "a" * 32)
        self.assertLessEqual(len(str(final_descriptor)), 240)
        self.assertGreater(len(str(old_stage / "source/input_descriptor.json")), 260)
        code, result, log = self.cli("create-version", identity=inspection["inputDataIdentity"], destination=destination)
        self.assertEqual(code, 0, "final={} chars, old staging={} chars\n{}".format(len(str(final_descriptor)), len(str(old_stage / "source/input_descriptor.json")), log))
        self.assertTrue(final_descriptor.is_file())
        self.assertTrue(Path(result["modelPath"]).is_file())
        self.assertEqual(self.model.read_bytes(), before)
        self.assertEqual(set(parent.iterdir()), {destination})

    def test_sidecar_changes_are_identity_changes_and_stale_model_hash_is_refused(self):
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        code, result, log = self.cli("create-version", identity=inspected["inputDataIdentity"],
                                     destination=self.root / "first-version")
        self.assertEqual(code, 0, log)
        model = Path(result["modelPath"])
        code, initial, log = self.cli("inspect", model)
        self.assertEqual(code, 0, log)
        sidecar = model.with_suffix(".camera-scale.json")
        metadata = json.loads(sidecar.read_text(encoding="utf-8"))
        metadata["operator_note"] = "different reference provenance"
        sidecar.write_text(json.dumps(metadata), encoding="utf-8")
        code, changed, log = self.cli("inspect", model)
        self.assertEqual(code, 0, log)
        self.assertNotEqual(initial["inputDataIdentity"], changed["inputDataIdentity"])
        model.write_bytes(model.read_bytes() + b"\n")
        code, error, log = self.cli("inspect", model)
        self.assertEqual(code, 2, log)
        self.assertEqual(error["code"], "model_scale_sidecar_hash_mismatch")

    def test_texture_path_escape_is_refused_not_copied_from_outside_model_root(self):
        vertices = PlyData.read(self.model)["vertex"].data.copy()
        PlyData([PlyElement.describe(vertices, "vertex")], comments=["TextureFile ../outside.png"]).write(self.model)
        code, error, log = self.cli("inspect")
        self.assertEqual(code, 2, log)
        self.assertEqual(error["code"], "model_scale_texture_outside_source")

    def test_failed_independent_check_is_reported_but_never_bakes_a_model(self):
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        identity = inspected["inputDataIdentity"]
        request = self.alignment_request(identity)
        request["constraints"].append({"id": "independent-bad", "kind": "distance", "role": "check",
            "source_a": [0., 0., 0.], "source_b": [2., 0., 0.], "reference_distance": 5.,
            "reference_unit": "m", "reference_id": "separate-ruler", "independent_of_fit": True,
            "tolerance_m": .01, "provenance": {"source": "separate_generated_reference", "measurement_id": "independent-ruler"}})
        code, report, log = self.cli("solve", identity=identity, request=request)
        self.assertEqual(code, 0, log)
        solution = json.loads(Path(report["reportPath"]).read_text(encoding="utf-8"))
        self.assertEqual(solution["independent_checks"]["status"], "fail")
        code, error, log = self.cli("create-version", identity=identity, request=request,
                                    destination=self.root / "failed-model")
        self.assertEqual(code, 2, log)
        self.assertEqual(error["code"], "model_scale_independent_checks_failed")
        self.assertFalse((self.root / "failed-model").exists())

    def test_ascii_ply_and_repeated_owned_texture_references_do_not_lose_attributes(self):
        vertices = PlyData.read(self.model)["vertex"].data.copy()
        texture = self.root / "texture.png"
        Image.new("RGB", (2, 2), (5, 10, 15)).save(texture)
        PlyData([PlyElement.describe(vertices, "vertex")], text=True,
                comments=["TextureFile texture.png", "TextureFile texture.png"]).write(self.model)
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        code, result, log = self.cli("create-version", identity=inspected["inputDataIdentity"],
                                     destination=self.root / "ascii-textured")
        self.assertEqual(code, 0, log)
        result_ply = PlyData.read(result["modelPath"])
        np.testing.assert_array_equal(result_ply["vertex"].data["red"], vertices["red"])
        comments = [value for value in result_ply.comments if value.startswith("TextureFile ")]
        self.assertEqual(len(comments), 2)
        for comment in comments:
            self.assertEqual((Path(result["versionPath"]) / comment[12:]).read_bytes(), texture.read_bytes())

    def test_native_unit_comment_syntaxes_do_not_survive_baked_metric_output(self):
        vertices = PlyData.read(self.model)["vertex"].data.copy()
        declarations = ["units=mm", "unit:mm", "coordinate_unit=cm", "coordinate unit : millimeters"]
        for index, declaration in enumerate(declarations):
            with self.subTest(declaration=declaration):
                PlyData([PlyElement.describe(vertices, "vertex")], comments=[declaration, "keep original note"]).write(self.model)
                before = self.model.read_bytes()
                code, inspected, log = self.cli("inspect")
                self.assertEqual(code, 0, log)
                code, result, log = self.cli("create-version", identity=inspected["inputDataIdentity"],
                                           destination=self.root / ("unit-syntax-" + str(index)))
                self.assertEqual(code, 0, log)
                output = PlyData.read(result["modelPath"], mmap=False)
                self.assertNotIn(declaration, output.comments)
                self.assertIn("units m", output.comments)
                self.assertIn("keep original note", output.comments)
                self.assertEqual(self.model.read_bytes(), before)
                self.assertEqual((Path(result["versionPath"]) / "source/original.ply").read_bytes(), before)

    def test_element_texture_and_metadata_comments_rebind_in_the_original_global_order(self):
        vertices = PlyData.read(self.model)["vertex"].data.copy()
        faces = np.empty(1, dtype=[("vertex_indices", "O"), ("texcoord", "O")])
        faces["vertex_indices"][0] = np.array([0, 1, 2], dtype="i4")
        faces["texcoord"][0] = np.array([0., 0., 1., 0., 0., 1.], dtype="f4")
        texture = self.root / "nested/element texture.png"
        texture.parent.mkdir()
        Image.new("RGB", (3, 2), (120, 60, 30)).save(texture)
        texture_bytes = texture.read_bytes()
        vertex = PlyElement.describe(vertices, "vertex", comments=[
            '  TextureFile "nested/element texture.png"', "coordinate_unit=cm", "crs EPSG:32654", "keep vertex note"])
        face = PlyElement.describe(faces, "face", comments=[
            'TextureFile "nested/element texture.png"', "unit:mm", "coordinate_system=source-reference", "keep face note"])
        PlyData([vertex, face], comments=["keep global note"], obj_info=["units=mm", "keep object note"]).write(self.model)
        before = self.model.read_bytes()
        code, inspected, log = self.cli("inspect")
        self.assertEqual(code, 0, log)
        code, result, log = self.cli("create-version", identity=inspected["inputDataIdentity"], destination=self.root / "element-texture")
        self.assertEqual(code, 0, log)
        output = PlyData.read(result["modelPath"], mmap=False)
        self.assertEqual(output["vertex"].comments[-1], "keep vertex note")
        self.assertEqual(output["face"].comments[-1], "keep face note")
        for element in output.elements:
            comments = [value for value in element.comments if value.startswith("TextureFile ")]
            self.assertEqual(len(comments), 1)
            reference = comments[0][12:]
            self.assertTrue(reference.startswith("assets/"), reference)
            self.assertEqual((Path(result["modelPath"]).parent / reference).read_bytes(), texture_bytes)
            self.assertFalse(os.path.samefile(texture, Path(result["modelPath"]).parent / reference))
            self.assertFalse(any("EPSG" in item or "coordinate_system" in item or "unit" in item for item in element.comments))
        self.assertEqual(output.obj_info, ["keep object note"])
        np.testing.assert_array_equal(output["face"].data["vertex_indices"][0], faces["vertex_indices"][0])
        np.testing.assert_array_equal(output["face"].data["texcoord"][0], faces["texcoord"][0])
        self.assertIn("keep global note", output.comments)
        self.assertEqual(self.model.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
