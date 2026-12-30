"""Public independent-evaluation behavior, not training-fit assertions."""
import json
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import copy

import numpy as np

from native.backend import geometry_evaluation as evaluation
from native.backend.geometry_evaluation import GeometryEvaluationError, evaluate_geometry


def identity(frame="survey"):
    return {"s": 1., "R": [[1., 0., 0.], [0., 1., 0.], [0., 0., 1.]],
            "t": [0., 0., 0.], "input_frame": frame, "output_frame": "survey"}


def write_ply(path, points, faces=()):
    header = "ply\nformat ascii 1.0\nelement vertex {}\nproperty double x\nproperty double y\nproperty double z\n".format(len(points))
    if len(faces):
        header += "element face {}\nproperty list uchar int vertex_indices\n".format(len(faces))
    header += "end_header\n"
    body = "".join("{} {} {}\n".format(*point) for point in points)
    body += "".join("3 {} {} {}\n".format(*face) for face in faces)
    path.write_text(header + body, encoding="utf-8")


class GeometryEvaluationTests(unittest.TestCase):
    def test_cli_mixed_xyz_units_roles_and_replay_match_lowercase(self):
        worker = Path(__file__).resolve().parents[2] / "worker/geometry_evaluation.py"
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            query = root / "queries.ply"
            write_ply(query, [[.125, .25, .25], [.25, .25, .25]])
            for mesh, role in ((True, "candidate"), (False, "reference")):
                # Local X is zero after millimetre conversion and translation.
                # A float32 read would lose the 125 mm part of the large origin.
                yz = [(0, 0), (1000, 0), (0, 1000)] if mesh else [(250, 250)]
                face = "element face 1\nproperty list uchar int vertex_indices\nproperty ushort material_index\n"
                # Keep file and output paths distinct even on case-insensitive filesystems.
                for label, axes in (("lowercase", "xyz"), ("mixed-case", "XyZ")):
                    stem = role + "-" + label
                    path, config, output = root / (stem + ".ply"), root / (stem + ".json"), root / stem
                    rows = "".join(f"47 {z} -4500000125 4000000000 {y}\n" for y, z in yz)
                    path.write_text(f"ply\nformat ascii 1.0\nelement vertex {len(yz)}\nproperty uchar red\n"
                                    f"property int {axes[2]}\nproperty double {axes[0]}\nproperty uint tag\n"
                                    f"property float {axes[1]}\n" + (face if mesh else "") + "end_header\n" +
                                    rows + ("3 0 1 2 513\n" if mesh else ""), encoding="ascii")
                    pair = (path, query) if role == "candidate" else (query, path)
                    request = self._review_request(*pair)
                    request["coverage_threshold"] = .125
                    request[role]["unit"] = "mm"
                    request[role]["to_evaluation"].update(s=.001, t=[4500000.125, 0, 0])
                    config.write_text(json.dumps(request), encoding="utf-8")
                    before = {p: p.read_bytes() for p in (*pair, config)}
                    run = subprocess.run([sys.executable, "-B", str(worker), "--config", str(config),
                        "--mesh-search", "bvh" if mesh else "numpy", "--output-directory", str(output)],
                        input=b"", capture_output=True, timeout=30)
                    self.assertEqual(run.returncode, 0, run.stdout)
                    report = json.loads((output / "report.json").read_bytes())
                    self.assertEqual(report[role]["sha256"], hashlib.sha256(before[path]).hexdigest())
                    archive = output / "distances.npz"
                    with np.load(archive, allow_pickle=False) as arrays:
                        key = "reference_distances" if role == "candidate" else "candidate_distances"
                        np.testing.assert_array_equal(arrays[key], [.125, .25])
                        if role == "candidate":
                            np.testing.assert_array_equal(arrays["reference_covered"], [True, False])
                            self.assertEqual(report["completeness"]["reference_sample_count"], 2)
                    if axes == "xyz":
                        control = archive.read_bytes()
                    else:
                        self.assertEqual(archive.read_bytes(), control)
                        self._run_replay(output / "report.json", root / ("replay-" + role), *pair)
                    self.assertEqual({p: p.read_bytes() for p in before}, before)

    def test_cli_rejects_ambiguous_list_and_missing_axes_before_publication(self):
        worker = Path(__file__).resolve().parents[2] / "worker/geometry_evaluation.py"
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            point, query, config = root / "probe.ply", root / "query.ply", root / "request.json"
            write_ply(query, [[0, 0, 0]])
            # A singleton list is not a coordinate, even on NumPy versions
            # that allow conversion of length-one arrays to scalars.
            cases = ((("double X", "double x"), "1 0"), (("double x", "list uchar int X"), "0 1 0"),
                     (("list uchar double x",), "1 0"), (("double offset",), "0"))
            for index, (fields, row) in enumerate(cases):
                with self.subTest(fields=fields):
                    pair = (point, query) if index % 2 == 0 else (query, point)
                    config.write_text(json.dumps(self._review_request(*pair)), encoding="utf-8")
                    props = "".join("property " + name + "\n" for name in fields)
                    point.write_text("ply\nformat ascii 1.0\nelement vertex 1\n" + props +
                                     "property double y\nproperty double z\nend_header\n" + row + " 0 0\n",
                                     encoding="ascii")
                    before = {p: p.read_bytes() for p in (*pair, config)}
                    destination = root / ("target-" + str(index))
                    args = [sys.executable, "-B", str(worker), "--config", str(config),
                            "--output-directory", str(destination)]
                    run = subprocess.run(args, input=b"", capture_output=True, timeout=30)
                    self.assertEqual(run.returncode, 2, run.stdout)
                    self.assertEqual(json.loads(run.stdout)["code"], "geometry_invalid_ply_coordinates")
                    self.assertFalse(destination.exists())
                    self.assertEqual({p: p.read_bytes() for p in before}, before)
                    valid = root / "valid.ply"
                    write_ply(valid, [[1., 0., 0.]])
                    valid_pair = (valid, query) if pair[0] == point else (query, valid)
                    config.write_text(json.dumps(self._review_request(*valid_pair)), encoding="utf-8")
                    retry = subprocess.run(args, input=b"", capture_output=True, timeout=30)
                    self.assertEqual(retry.returncode, 0, retry.stdout)
                    self.assertEqual(point.read_bytes(), before[point])

    def test_cli_rotated_source_triangle_collinearity(self):
        script = Path(__file__).resolve().parents[2] / "worker/geometry_evaluation.py"
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            mesh, point, config = root / "mesh.ply", root / "point.ply", root / "request.json"
            write_ply(point, [[1, 0, 0]])
            for search in ("numpy", "bvh"):
                for role in ("candidate", "reference"):
                    with self.subTest(search=search, role=role):
                        inputs = (mesh, point) if role == "candidate" else (point, mesh)
                        request = self._review_request(*inputs)
                        for key in ("candidate", "reference"):
                            request[key]["to_evaluation"]["R"] = [[.6, -.8, 0], [.8, .6, 0], [0, 0, 1]]
                        config.write_text(json.dumps(request), encoding="utf-8")
                        dest = root / (search + role)
                        args = [sys.executable, "-B", str(script), "--config", str(config),
                                "--mesh-search", search, "--output-directory", str(dest)]
                        write_ply(mesh, [[0, 0, 0], [1, 0, 0], [3, 0, 0]], [[0, 1, 2]])
                        before = mesh.read_bytes()
                        failure = subprocess.run(args, input=b"", capture_output=True, timeout=30)
                        self.assertEqual(failure.returncode, 2, failure.stdout)
                        self.assertEqual(json.loads(failure.stdout)["code"], "geometry_degenerate_triangle")
                        self.assertFalse(dest.exists())
                        self.assertEqual(mesh.read_bytes(), before)

                        # Near cancellation in both products, but the determinant is exactly 2**-48.
                        write_ply(mesh, [[0, 0, 0], [1, 1, 0], [3, 3 + 2**-48, 0]], [[0, 1, 2]])
                        success = subprocess.run(args, input=b"", capture_output=True, timeout=30)
                        self.assertEqual(success.returncode, 0, success.stdout)
                        self.assertEqual(json.loads(success.stdout)["summary"], "measured")

    def test_skinny_triangle_interior_is_surface_not_nearest_edge(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate, reference = root / "sample.ply", root / "surface.ply"
            write_ply(candidate, [[7.5e7, .25, 0.]])
            write_ply(reference, [[0., 0., 0.], [1e8, 0., 0.], [1e8, 1., 0.]], [[0, 1, 2]])
            request = self._review_request(candidate, reference)
            output = evaluate_geometry(request, root / "result")
            report = json.loads(Path(output["reportPath"]).read_text(encoding="utf-8"))
            self.assertEqual(report["candidate_to_reference"]["statistics"]["rmse"], 0.)

    @staticmethod
    def _review_request(candidate, reference):
        return {"schema": "gsw.geometry_evaluation_request/1", "evaluation_frame": {"id": "survey", "unit": "m"},
            "candidate": {"path": str(candidate), "frame": "survey", "unit": "m", "to_evaluation": identity()},
            "reference": {"path": str(reference), "frame": "survey", "unit": "m", "to_evaluation": identity(),
                "provenance": {"role": "independent_reference", "source": "independent analytic fixture"}},
            "sampling": {"count": 4, "seed": 0}, "coverage_threshold": .01}

    def _run_replay(self, report, destination, candidate, reference=None, *, error=None, role="", pin=None):
        script = Path(__file__).resolve().parents[2] / "worker/geometry_evaluation.py"
        command = [sys.executable, "-B", str(script), "--replay-report", str(report),
                   "--report-sha256", pin or hashlib.sha256(report.read_bytes()).hexdigest(),
                   "--output-directory", str(destination)]
        for key, path in (("--candidate-input", candidate), ("--reference-input", reference)):
            if path is not None:
                command.extend([key, str(path)])
        existed = destination.exists()
        result = subprocess.run(command, input=b"cancel\n" if error == "geometry_evaluation_cancelled" else b"",
                                capture_output=True, timeout=30)
        receipt = json.loads(result.stdout)
        if error:
            self.assertEqual(result.returncode, 130 if error == "geometry_evaluation_cancelled" else 2)
            self.assertEqual(receipt, {"success": False, "code": error, "detail": role})
            self.assertEqual(destination.exists(), existed)
            return
        self.assertEqual(result.returncode, 0, receipt)
        self.assertTrue(receipt["success"] and receipt["replayInputsVerified"])
        old, new = (json.loads(path.read_text(encoding="utf-8")) for path in (report, destination / "report.json"))
        for key in ("sampling", "evaluation_frame", "roi", "candidate_to_reference", "reference_to_candidate",
                    "completeness", "dimensions", "alignment", "status", "artifacts"):
            self.assertEqual(old[key], new[key], key)
        with np.load(report.parent / "distances.npz") as before, np.load(destination / "distances.npz") as after:
            self.assertEqual(before.files, after.files)
            for key in before.files:
                np.testing.assert_array_equal(before[key], after[key])
        return new

    def test_report_replay_requires_explicit_matching_roles_after_move(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            original, moved = root / "original", root / "重新 导出"
            original.mkdir()
            corners = [(0, 0), (1, 0), (1, 1), (0, 1)]
            write_ply(original / "wall.ply", [(x, y, .125) for x, y in corners])
            write_ply(original / "control.ply", [(x, y, 0) for x, y in corners])
            request = self._review_request("wall.ply", "control.ply")
            request["coverage_threshold"] = .125
            evaluate_geometry(request, original / "result", base_directory=original)
            original.rename(moved)
            report = moved / "result/report.json"
            a = (moved / "wall.ply").rename(moved / "renamed.ply")
            b = (moved / "control.ply").rename(moved / "参考.ply")
            original.mkdir()
            # Legal exports under the previous names. The second control has
            # exactly the old coordinates but a different byte representation.
            other_a, other_b = original / "wall.ply", original / "control.ply"
            write_ply(other_a, [(x, y, .25) for x, y in corners])
            write_ply(other_b, [(x, y, 0.) for x, y in corners])
            snapshot = {p: p.read_bytes() for p in (report, report.parent / "distances.npz", a, b, other_a, other_b)}
            for left, right, why, role in (
                    (other_a, b, "input_mismatch", "candidate"), (a, other_b, "input_mismatch", "reference"),
                    (b, a, "input_mismatch", "candidate"), (a, None, "input_unavailable", "reference"),
                    (a, moved / "control.ply", "input_unavailable", "reference")):
                self._run_replay(report, root / "unused", left, right, error="geometry_replay_" + why, role=role)
            self._run_replay(report, root / "unused", a, b, error="geometry_evaluation_cancelled")
            old = json.loads(report.read_text(encoding="utf-8"))
            old["reference"].pop("sha256")
            legacy = root / "legacy.json"
            legacy.write_text(json.dumps(old), encoding="utf-8")
            self._run_replay(legacy, root / "unused", a, b, error="geometry_replay_identity_unknown")
            self._run_replay(report, root / "unused", a, b, error="geometry_replay_report_changed",
                             pin=hashlib.sha256(legacy.read_bytes()).hexdigest())
            for name in ("first", "second"):
                new = self._run_replay(report, root / name, a, b)
                self.assertEqual(new["candidate_to_reference"]["statistics"]["rmse"], .125)
                self.assertEqual(new["completeness"]["covered_count"], 4)
                for key, path in (("candidate", a), ("reference", b)):
                    self.assertEqual(new[key]["sha256"], hashlib.sha256(path.read_bytes()).hexdigest())
                    self.assertEqual(new["request"][key]["sha256"], new[key]["sha256"])
                    self.assertEqual(Path(new["request"][key]["path"]), path)
            self._run_replay(report, report.parent, a, b, error="geometry_fresh_output_directory_required")
            for path, data in snapshot.items():
                self.assertEqual(path.read_bytes(), data)

    def test_report_replay_retains_mesh_search_and_sampling(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            a, b = root / "roof.ply", root / "survey.ply"
            write_ply(a, [[0., 0., .125], [1., 0., .125], [1., 1., .125], [0., 1., .125]], [[0, 1, 2], [0, 2, 3]])
            write_ply(b, [[.25, .25, 0.], [.75, .25, 0.], [.75, .75, 0.], [.25, .75, 0.]])
            request = self._review_request(a, b)
            request["sampling"] = {"count": 17, "seed": 2**32 - 1}
            request["roi"] = {"frame": "survey", "unit": "m", "min": [0, 0, 0], "max": [.5, 1, .125]}
            evaluate_geometry(request, root / "original", mesh_search="bvh")
            report = root / "original/report.json"
            new = self._run_replay(report, root / "again", a, b)
            self.assertEqual(new["reference_to_candidate"]["definition"], "point_to_triangle_surface_unsigned_float64_bvh_v1")
            self.assertEqual(new["sampling"]["reference_outside_roi"], 2)

    def test_binary_triangle_lists_keep_order_across_batches_and_reject_invalid_tail(self):
        # A strip with a final partial batch. Keep every corner and its winding.
        import struct
        cells = 8193
        points = [(x, y, .125) for x in range(cells + 1) for y in (0, 1)]
        triangles = [(i, i + 2, i + 1) if i % 2 == 0 else (i, i + 1, i + 2)
                     for i in range(2 * cells)]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "strip.ply"
            role = {"path": path.name, "frame": "survey", "unit": "m", "to_evaluation": identity()}
            frame = {"id": "survey", "unit": "m"}
            for endian, order, index, fmt, name in (
                    ("little", "<", "int", "i", "vertex_indices"),
                    ("big", ">", "ushort", "H", "vertex_index")):
                header = (f"ply\nformat binary_{endian}_endian 1.0\nelement vertex {len(points)}\n"
                          "property double x\nproperty double y\nproperty double z\n"
                          f"element face {len(triangles)}\nproperty list uchar {index} {name}\n"
                          "property uchar material_index\nend_header\n").encode("ascii")
                vertex = struct.Struct(order + "ddd")
                face = struct.Struct(order + "B3" + fmt + "B")
                body = (header + b"".join(vertex.pack(*p) for p in points)
                        + b"".join(face.pack(3, *t, 7) for t in triangles[:-1]))
                original = body + face.pack(3, *triangles[-1], 7)
                path.write_bytes(original)
                data = evaluation._load(role, frame, root, None)
                np.testing.assert_array_equal(data["faces"], triangles)
                np.testing.assert_array_equal(data["points"], points)
                self.assertEqual(data["faces"].dtype, np.int64)
                self.assertEqual(data["points"].dtype, np.float64)
                self.assertEqual(path.read_bytes(), original)
                quad = struct.pack(order + "B4" + fmt + "B", 4, 0, 2, 3, 1, 7)
                for tail, code in ((face.pack(3, 0, 1, len(points), 7), "geometry_invalid_ply_indices"),
                                   (quad, "geometry_triangle_mesh_required")):
                    path.write_bytes(body + tail)
                    with self.assertRaisesRegex(GeometryEvaluationError, code):
                        evaluation._load(role, frame, root, None)
                    self.assertEqual(path.read_bytes(), body + tail)

    def test_fractional_mesh_indices_unknown_sampling_and_self_reference_are_refused(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate, reference = root / "sample.ply", root / "surface.ply"
            write_ply(candidate, [[0., 0., 0.]])
            write_ply(reference, [[0., 0., 0.], [1., 0., 0.], [0., 1., 0.]], [[0, 1, 2]])
            request = self._review_request(candidate, reference)
            request["sampling"]["outlier_filter"] = {"drop_fraction": .9}
            with self.assertRaisesRegex(GeometryEvaluationError, "geometry_unsupported_sampling_options"):
                evaluate_geometry(request, root / "ignored-filter")
            request["sampling"].pop("outlier_filter")
            request["reference"]["path"] = str(candidate)
            with self.assertRaisesRegex(GeometryEvaluationError, "geometry_reference_is_candidate"):
                evaluate_geometry(request, root / "self-reference")
            alias = root / "hardlink.ply"
            os.link(candidate, alias)
            request["reference"]["path"] = str(alias)
            with self.assertRaisesRegex(GeometryEvaluationError, "geometry_reference_is_candidate"):
                evaluate_geometry(request, root / "aliased-reference")
            request["reference"]["path"] = str(reference)
            reference.write_text("ply\nformat ascii 1.0\nelement vertex 3\nproperty double x\nproperty double y\nproperty double z\n"
                "element face 1\nproperty list uchar float vertex_indices\nend_header\n0 0 0\n1 0 0\n0 1 0\n3 0 1.9 2\n", encoding="utf-8")
            with self.assertRaisesRegex(GeometryEvaluationError, "geometry_invalid_ply_indices"):
                evaluate_geometry(request, root / "fractional-indices")

    def test_nested_transform_geometry_roi_and_dimension_controls_are_not_ignored(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate, reference = root / "sample.ply", root / "surface.ply"
            write_ply(candidate, [[0., 0., 0.]])
            write_ply(reference, [[0., 0., 0.], [1., 0., 0.], [0., 1., 0.]], [[0, 1, 2]])
            base = self._review_request(candidate, reference)
            cases = []
            item = copy.deepcopy(base); item["candidate"]["to_evaluation"]["auto_scale_fit"] = True; cases.append(item)
            item = copy.deepcopy(base); item["candidate"]["smoothing_iterations"] = 10; cases.append(item)
            item = copy.deepcopy(base); item["evaluation_frame"]["auto_units"] = True; cases.append(item)
            item = copy.deepcopy(base); item["roi"] = {"min": [0, 0, 0], "max": [1, 1, 1],
                "frame": "survey", "unit": "m", "clip_targets": True}; cases.append(item)
            item = copy.deepcopy(base); item["dimensions"] = [{"id": "x", "kind": "axis_extent", "axis": [1, 0, 0],
                "trim_extremes": True}]; cases.append(item)
            item = copy.deepcopy(base); item["candidate"]["to_evaluation"]["t"] = ["1", 0, 0]; cases.append(item)
            for index, item in enumerate(cases):
                with self.subTest(index=index), self.assertRaises(GeometryEvaluationError):
                    evaluate_geometry(item, root / ("invalid-" + str(index)))

    def test_equivalent_units_and_large_origin_preserve_known_frame_measurements(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            physical = np.asarray([[0., 0., 2.25], [2., 0., 2.25], [2., 3., 2.25], [0., 3., 2.25]])
            cases = (("m", 1., 0.), ("mm", .001, 0.), ("mm", .001, 1e9))
            for index, (unit, factor, origin) in enumerate(cases):
                path = root / ("candidate-{}.ply".format(index))
                write_ply(path, physical / factor + origin, [[0, 1, 2], [0, 2, 3]])
                transform = identity("input")
                transform.update(s=factor, t=[-origin * factor] * 3)
                request = {"schema": "gsw.geometry_evaluation_request/1",
                    "evaluation_frame": {"id": "survey", "unit": "m"},
                    "candidate": {"path": str(path), "frame": "input", "unit": unit, "to_evaluation": transform},
                    "reference": {"kind": "plane_patch", "origin": [0., 0., 2.], "axis_u": [1., 0., 0.],
                        "axis_v": [0., 1., 0.], "range_u": [0., 2.], "range_v": [0., 3.],
                        "frame": "survey", "unit": "m", "to_evaluation": identity(),
                        "provenance": {"role": "independent_reference", "source": "analytic"}},
                    "sampling": {"count": 16, "seed": 8, "reference_grid_shape": [4, 4]}, "coverage_threshold": .1}
                output = evaluate_geometry(request, root / ("result-{}".format(index)))
                report = json.loads(Path(output["reportPath"]).read_text(encoding="utf-8"))
                self.assertAlmostEqual(report["candidate_to_reference"]["statistics"]["rmse"], .25, places=8)
                self.assertAlmostEqual(report["reference_to_candidate"]["statistics"]["rmse"], .25, places=8)
                self.assertEqual(report["completeness"]["missing_count"], 16)
                self.assertEqual(report["candidate"]["transform"]["scale_relative_to_unit_conversion"], 1.)

    def _measure_fixture(self, root, request):
        def digest(path):
            return hashlib.sha256(path.read_bytes()).hexdigest()

        config = root / "request.json"
        config.write_text(json.dumps(request), encoding="utf-8")
        inputs = {p: digest(p) for p in [config, *root.glob("*.ply")]}
        worker = Path(__file__).resolve().parents[2] / "worker/geometry_evaluation.py"
        result = subprocess.run([sys.executable, "-B", str(worker), "--config", str(config),
                                 "--output-directory", str(root / "result")],
                                input=b"", capture_output=True, timeout=15)
        self.assertEqual(result.returncode, 0, (result.stdout, result.stderr))
        self.assertEqual(inputs, {p: digest(p) for p in inputs})
        report = json.loads((root / "result/report.json").read_bytes())
        arrays = root / "result/distances.npz"
        self.assertEqual(digest(arrays), report["artifacts"]["distances"]["sha256"])
        with np.load(arrays, allow_pickle=False) as data:
            return report, dict(data)

    def test_sampling_roles_keep_repeated_rows_and_distinct_denominators(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate, reference = root / "one.ply", root / "four.ply"
            write_ply(candidate, [(0, 0, 0)])
            write_ply(reference, [(0, 0, 0)] * 3 + [(0, 0, 2)])
            report, arrays = self._measure_fixture(root, self._review_request(candidate, reference))
            self.assertEqual(report["candidate_to_reference"]["statistics"]["sample_count"], 1)
            self.assertEqual(report["reference_to_candidate"]["statistics"]["sample_count"], 4)
            self.assertEqual(report["completeness"]["reference_sample_count"], 4)
            self.assertEqual(report["completeness"]["coverage_fraction"], .75)
            np.testing.assert_array_equal(arrays["reference_distances"], [0., 0., 0., 2.])
            for role in ("candidate", "reference"):
                details = report["sampling"]["by_role"][role]
                self.assertEqual(details["method"], "all_point_rows")
                self.assertEqual(details["weighting"], "equal_per_selected_row_including_duplicate_coordinates")
                self.assertIsNone(details["seed_used"])

    def test_sampling_roles_record_actual_seeds_before_roi(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate, reference = root / "forward.ply", root / "backward.ply"
            rows = [(i, 0, 0) for i in range(8)]
            write_ply(candidate, rows)
            write_ply(reference, rows[::-1])
            request = self._review_request(candidate, reference)
            request["sampling"]["count"] = 3
            request["roi"] = {"frame": "survey", "unit": "m", "min": [1, -1, -1], "max": [5, 1, 1]}
            report, arrays = self._measure_fixture(root, request)
            # Drawn row indices [6, 2, 1] and [1, 0, 5] precede the closed ROI filter.
            np.testing.assert_array_equal(arrays["candidate_points"][:, 0], [2, 1])
            np.testing.assert_array_equal(arrays["reference_points"][:, 0], [2])
            self.assertEqual(report["completeness"]["reference_sample_count"], 1)
            for role, seed in (("candidate", 0), ("reference", 0x6A09E667)):
                details = report["sampling"]["by_role"][role]
                self.assertEqual(details["method"], "point_rows_without_replacement")
                self.assertEqual(details["weighting"], "equal_per_selected_row_including_duplicate_coordinates")
                self.assertEqual(details["seed_used"], seed)

    def test_sampling_roles_distinguish_mesh_random_patch_and_fixed_grid(self):
        for grid in (False, True):
            with self.subTest(grid=grid), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                triangle = root / "triangle.ply"
                write_ply(triangle, [(0, 0, 0), (1, 0, 0), (0, 1, 0)], [(0, 1, 2)])
                request = self._review_request(triangle, None)
                reference = request["reference"]
                del reference["path"]
                reference.update(kind="plane_patch", origin=[0, 0, 0], axis_u=[1, 0, 0], axis_v=[0, 1, 0],
                                 range_u=[0, 1], range_v=[0, 1])
                seed = 2**32 - 1
                request["sampling"]["seed"] = seed
                if grid:
                    request["sampling"]["reference_grid_shape"] = [2, 2]
                report, _ = self._measure_fixture(root, request)
                roles = report["sampling"]["by_role"]
                self.assertEqual(roles["candidate"]["method"], "triangle_area_weighted_uniform_barycentric")
                self.assertEqual(roles["candidate"]["seed_used"], seed)
                self.assertEqual(roles["reference"]["method"],
                                 "analytic_patch_cell_centres" if grid else "uniform_analytic_patch")
                self.assertEqual(roles["reference"]["seed_used"], None if grid else seed ^ 0x6A09E667)

    def test_mesh_sampling_keeps_constant_face_axes_at_closed_threshold(self):
        # Each inner sample projects inside the larger triangle. All stored
        # coordinates and the separation are binary-exact, including at scale.
        gap = 1 / 512
        for offset, axis in ((0., 2), (6123456.25, 2), (-4310987.75, 0), (6123456.25, 1)):
            with self.subTest(offset=offset, axis=axis), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                paths = root / "outer.ply", root / "inner.ply"
                for path, height, xy in ((paths[0], offset, [(-8, -8), (18, -8), (-8, 20)]),
                                         (paths[1], offset + gap, [(0, 0), (6, 0), (1, 4)])):
                    rows = [[x + offset, y - offset] for x, y in xy]
                    for row in rows:
                        row.insert(axis, height)
                    write_ply(path, rows, [(0, 1, 2)])
                request = self._review_request(*paths)
                request.update(sampling={"count": 64, "seed": 42}, coverage_threshold=gap)
                report, data = self._measure_fixture(root, request)
                self.assertEqual(report["completeness"]["covered_count"], 64)
                self.assertEqual(report["completeness"]["reference_sample_count"], 64)
                np.testing.assert_array_equal(data["candidate_points"][:, axis], offset)
                np.testing.assert_array_equal(data["reference_points"][:, axis], offset + gap)
                np.testing.assert_array_equal(data["reference_distances"], gap)
                np.testing.assert_array_equal(data["reference_covered"], True)

    def test_oblique_patch_threshold_survives_shared_rigid_transform(self):
        # A displacement along x has normal component 4/5 x. All input
        # displacements, offsets and the threshold are exactly representable.
        axes = identity()["R"]
        turn = [[0, -1, 0], [1, 0, 0], [0, 0, 1]]
        cases = (("m", 1, axes, [0, 0, 0]), ("cm", 100, axes, [500000, 5500000, 100]),
                 ("mm", 1000, axes, [100000, 200000, 30]), ("mm", 1000, turn, [500000, 5500000, 100]))
        expected = np.array([1., 2., 4.]) / 64
        for unit, factor, rotation, offset in cases:
            for limit in (np.nextafter(1/32, 0.), 1/32, np.nextafter(1/32, 1.)):
                with self.subTest(unit=unit, t=offset, threshold=limit), tempfile.TemporaryDirectory() as temp:
                    root = Path(temp)
                    write_ply(root / "ref.ply", [(x * factor, 0, 0) for x in (5/256, 5/128, 5/64)])
                    request = self._review_request("", "ref.ply")
                    del request["candidate"]["path"]
                    request["candidate"].update(kind="plane_patch", origin=[0, 0, 0],
                        axis_u=[.6, 0, .8], axis_v=[0, 1, 0], range_u=[-factor, factor], range_v=[-factor, factor])
                    for role in ("candidate", "reference"):
                        request[role]["unit"] = unit
                        request[role]["to_evaluation"].update(s=1/factor, R=rotation, t=offset)
                    request.update(coverage_threshold=float(limit), quantiles=[.25, .5, .75])
                    report, data = self._measure_fixture(root, request)
                    self.assertEqual(report["completeness"]["covered_count"], 1 if limit < 1/32 else 2)
                    np.testing.assert_array_equal(data["reference_covered"], expected <= limit)
                    np.testing.assert_array_equal(data["reference_distances"], expected)
                    stats = report["reference_to_candidate"]["statistics"]
                    self.assertEqual((stats["finite_count"], stats["missing_or_nonfinite_count"]), (3, 0))
                    self.assertEqual((stats["mean"], stats["median"], stats["rmse"]), (7/192, 1/32, float(np.sqrt(7))/64))
                    self.assertEqual([q["value"] for q in stats["quantiles"]], [3/128, 1/32, 3/64])

    def test_scaled_rotated_plane_centre_matches_identical_ply_point(self):
        for unit, factor in (("m", 1), ("cm", 100), ("mm", 1000)):
            with self.subTest(unit=unit), tempfile.TemporaryDirectory() as temp:
                root = Path(temp)
                origin = [500000 * factor, 5000000 * factor, 100 * factor]
                write_ply(root / "point.ply", [origin])
                request = self._review_request("point.ply", "")
                del request["reference"]["path"]
                request["reference"].update(kind="plane_patch", origin=origin,
                    axis_u=[1, 0, 0], axis_v=[0, 0, 1], range_u=[-factor, factor], range_v=[-factor, factor])
                for role in ("candidate", "reference"):
                    request[role]["unit"] = unit
                    request[role]["to_evaluation"].update(s=1/factor,
                        R=[[.6, -.8, 0], [.8, .6, 0], [0, 0, 1]], t=[3700000, -3400000, -100])
                request["sampling"].update(count=1, reference_grid_shape=[1, 1])
                report, data = self._measure_fixture(root, request)
                np.testing.assert_array_equal(data["candidate_points"], data["reference_points"])
                for role in ("candidate", "reference"):
                    np.testing.assert_array_equal(data[role + "_distances"], [0.])
                self.assertEqual(report["completeness"]["covered_count"], 1)

    def test_point_pairs_use_the_same_closed_threshold_in_all_units(self):
        distances = np.array([1., 2., 4.]) / 64
        for unit, factor in (("m", 1), ("cm", 100), ("mm", 1000)):
            with self.subTest(unit=unit), tempfile.TemporaryDirectory() as temp:
                root = Path(temp)
                write_ply(root / "a.ply", [(0, i * factor, 0) for i in range(3)])
                write_ply(root / "b.ply", [(float(d * factor), i * factor, 0) for i, d in enumerate(distances)])
                request = self._review_request("a.ply", "b.ply")
                for role in ("candidate", "reference"):
                    request[role]["unit"] = unit
                    request[role]["to_evaluation"].update(s=1/factor,
                        R=[[0, -1, 0], [1, 0, 0], [0, 0, 1]], t=[500000, 5500000, 100])
                request["coverage_threshold"] = 1/32
                report, data = self._measure_fixture(root, request)
                for role in ("candidate", "reference"):
                    np.testing.assert_array_equal(data[role + "_distances"], distances)
                np.testing.assert_array_equal(data["reference_covered"], [True, True, False])
                self.assertEqual(report["completeness"]["covered_count"], 2)

    def test_translated_patch_still_clamps_edge_and_corner(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            write_ply(root / "ref.ply", [(1.5, 0, 2), (1.5, 2, 2), (-1.5, -2, -2), (0, 0, 0)])
            request = self._review_request("", "ref.ply")
            del request["candidate"]["path"]
            request["candidate"].update(kind="plane_patch", origin=[0, 0, 0],
                axis_u=[.6, 0, .8], axis_v=[0, 1, 0], range_u=[-1, 1], range_v=[-1, 1])
            for role in ("candidate", "reference"):
                request[role]["to_evaluation"]["t"] = [500000, 5500000, 100]
            request["coverage_threshold"] = 1.5
            report, data = self._measure_fixture(root, request)
            np.testing.assert_array_equal(data["reference_distances"], [1.5, np.sqrt(3.25), np.sqrt(3.25), 0.])
            self.assertEqual(report["completeness"]["covered_count"], 2)

    def test_patch_transform_requires_finite_geometry_before_publication(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / "result"
            request = self._review_request("", "")
            for role in ("candidate", "reference"):
                del request[role]["path"]
                request[role].update(kind="plane_patch", origin=[0, 0, 0],
                    axis_u=[1, 0, 0], axis_v=[0, 1, 0], range_u=[-1, 1], range_v=[-1, 1])
            patch = request["candidate"]
            patch["to_evaluation"]["s"] = 2
            large = 2.**1023
            for field, values in (("origin", [large, 0, 0]), ("range_u", [0, large])):
                with self.subTest(field=field):
                    bad = copy.deepcopy(request)
                    bad["candidate"][field] = values
                    rejected = output.parent / field
                    with self.assertRaises(GeometryEvaluationError) as caught:
                        evaluate_geometry(bad, rejected)
                    self.assertEqual(caught.exception.code, "geometry_transform_numeric_range")
                    self.assertFalse(rejected.exists())
            # Rotation can still give finite components when the intermediate
            # scaled x alone would overflow. Keep that previously valid input.
            patch["origin"] = [large, 0, 0]
            patch["to_evaluation"].update(R=[[.6, -.8, 0], [.8, .6, 0], [0, 0, 1]],
                                          t=[-1.2 * large, -1.6 * large, 0])
            request["sampling"].update(count=1, reference_grid_shape=[1, 1])
            result = evaluate_geometry(request, output)
            with np.load(result["distancesPath"], allow_pickle=False) as data:
                np.testing.assert_array_equal(data["reference_distances"], [0.])

    def test_report_quantiles_use_one_batch_without_reordering_archived_distances(self):
        values = np.array([3., 0., 2., 3., 1., 5., 4.])
        original = values.tobytes()
        values.setflags(write=False)
        probabilities = [.95, 0., 1., .5, .9, .99]
        expected = [float(np.quantile(values, q)) for q in probabilities]
        with mock.patch.object(np, "quantile", wraps=np.quantile) as compute:
            stats = evaluation._statistics(values, probabilities)
        self.assertEqual(stats["quantiles"],
                         [{"probability": q, "value": v} for q, v in zip(probabilities, expected)])
        self.assertEqual(values.tobytes(), original)
        self.assertEqual(compute.call_count, 1)
        self.assertTrue(np.shares_memory(compute.call_args.args[0], values))

    def test_report_quantiles_keep_missing_counts_order_and_extremes(self):
        probabilities = [i / 512 for i in range(512, -1, -1)]
        for values in (np.array([]), np.array([np.inf, np.nan]), np.array([2.]),
                       np.array([0., np.inf, 2.**-537, np.nan, 3.5, 1.e154]),
                       np.arange(11., dtype=np.float64)[::-2]):
            with self.subTest(count=len(values)):
                original = values.tobytes()
                finite = values[np.isfinite(values)]
                stats = evaluation._statistics(values, probabilities)
                self.assertEqual(stats["finite_count"], len(finite))
                self.assertEqual(stats["missing_or_nonfinite_count"], len(values) - len(finite))
                self.assertEqual(stats["quantiles"], [
                    {"probability": q, "value": float(np.quantile(finite, q)) if len(finite) else None}
                    for q in probabilities])
                self.assertEqual(values.tobytes(), original)

    def test_rmse_stays_finite_for_extreme_finite_distances(self):
        tiny = 2.**-537
        for pair, expected in (((1.e154, 1.e154), 1.e154), ((tiny, 0.), tiny * np.sqrt(.5))):
            with self.subTest(pair=pair):
                stats = evaluation._statistics(np.array([*pair, np.inf]), [.5])
                self.assertEqual((stats["finite_count"], stats["missing_or_nonfinite_count"]), (2, 1))
                self.assertEqual(stats["rmse"], expected)

    def test_distant_plane_origin_preserves_edge_near_zero(self):
        # This patch spans x = [-1, 0]. Subtracting its faraway origin
        # first would make these two distinct x coordinates identical.
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            write_ply(root / "ref.ply", [(.01, 0, 0), (float(np.nextafter(.01, 1.)), 0, 0)])
            request = self._review_request("", "ref.ply")
            del request["candidate"]["path"]
            request["candidate"].update(kind="plane_patch", origin=[500000, 0, 0],
                axis_u=[1, 0, 0], axis_v=[0, 1, 0], range_u=[-500001, -500000], range_v=[-1, 1])
            report, data = self._measure_fixture(root, request)
            np.testing.assert_array_equal(data["reference_distances"], [.01, np.nextafter(.01, 1.)])
            np.testing.assert_array_equal(data["reference_covered"], [True, False])
            self.assertEqual(report["completeness"]["covered_count"], 1)

    def test_empty_reconstruction_reports_all_reference_samples_missing_not_zero_error(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            empty = root / "empty.ply"
            write_ply(empty, [])
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"path": str(empty), "frame": "survey", "unit": "m", "to_evaluation": identity()},
                "reference": {"kind": "plane_patch", "origin": [0., 0., 0.], "axis_u": [1., 0., 0.],
                    "axis_v": [0., 1., 0.], "range_u": [0., 1.], "range_v": [0., 1.],
                    "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "analytic"}},
                "sampling": {"count": 16, "seed": 8}, "coverage_threshold": .1}
            output = evaluate_geometry(request, root / "result")
            report = json.loads(Path(output["reportPath"]).read_text(encoding="utf-8"))
            self.assertEqual(report["status"], "no_reconstruction")
            self.assertEqual(report["completeness"]["missing_count"], 16)
            self.assertEqual(report["reference_to_candidate"]["statistics"]["missing_or_nonfinite_count"], 16)
            self.assertIsNone(report["reference_to_candidate"]["statistics"]["rmse"])
            with self.assertRaisesRegex(GeometryEvaluationError, "fresh_output_directory_required"):
                evaluate_geometry(request, root / "result")

    def test_depth_geometry_manifest_binds_actual_points_and_declared_frame(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            product = root / "geometry"
            product.mkdir()
            cloud = product / "depth-cloud.ply"
            write_ply(cloud, [[-.25, -.25, 1.], [.25, -.25, 1.], [-.25, .25, 1.], [.25, .25, 1.]])
            geometry = {"kind": "depth_point_cloud", "path": cloud.name,
                "sha256": hashlib.sha256(cloud.read_bytes()).hexdigest(), "point_count": 4,
                "frame": "canonical", "frame_id": "fixture-data/canonical", "unit": "m", "meters_per_unit": 1.,
                "scale_status": "source_declared", "fusion": "none", "surface_semantics": "appearance_proxy_not_material_boundary"}
            manifest = product / "manifest.json"
            manifest.write_text(json.dumps({"schema": "gsw.gs_geometry/1", "geometry": geometry,
                "source": {"data_identity": "a" * 64, "backend": "3dgs"}, "frames": {"note": "fixture-known-frame"}}), encoding="utf-8")
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"manifest_path": str(manifest), "to_evaluation": identity("fixture-data/canonical")},
                "reference": {"kind": "plane_patch", "origin": [0., 0., 1.], "axis_u": [1., 0., 0.],
                    "axis_v": [0., 1., 0.], "range_u": [-.5, .5], "range_v": [-.5, .5],
                    "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "analytic"}},
                "sampling": {"count": 4, "seed": 0}, "coverage_threshold": .1}
            output = evaluate_geometry(request, root / "result")
            report = json.loads(Path(output["reportPath"]).read_text(encoding="utf-8"))
            self.assertEqual(report["candidate"]["geometry_manifest"]["geometry"]["surface_semantics"], "appearance_proxy_not_material_boundary")
            self.assertEqual(report["candidate"]["frame"], "fixture-data/canonical")
            self.assertEqual(report["candidate_to_reference"]["statistics"]["sample_count"], 4)
            moved = root / "relocated"
            moved.mkdir()
            renamed = moved / "renamed.json"
            renamed.write_bytes(manifest.read_bytes())
            original = Path(output["reportPath"])
            self._run_replay(original, root / "unused", renamed,
                             error="geometry_replay_input_unavailable", role="candidate")
            target = moved / cloud.name
            write_ply(target, [[-.25, -.25, 1.25], [.25, -.25, 1.25], [-.25, .25, 1.25], [.25, .25, 1.25]])
            self._run_replay(original, root / "unused", renamed,
                             error="geometry_replay_input_mismatch", role="candidate")
            target.rename(moved / "other.ply")
            target.write_bytes(cloud.read_bytes())
            other = moved / manifest.name
            other.write_text(json.dumps(json.loads(renamed.read_bytes()), indent=2), encoding="utf-8")
            self._run_replay(original, root / "unused", other, error="geometry_replay_input_mismatch", role="candidate")
            new = self._run_replay(original, root / "again", renamed)
            self.assertEqual(new["candidate"]["geometry_manifest"]["sha256"], hashlib.sha256(manifest.read_bytes()).hexdigest())
            self.assertEqual(new["reference"]["definition"], request["reference"])
            alternate = moved / "2dgs.json"
            product_2d = json.loads(renamed.read_bytes())
            product_2d["source"]["backend"] = "2dgs"
            alternate.write_text(json.dumps(product_2d), encoding="utf-8")
            self._run_replay(original, root / "unused", alternate, error="geometry_replay_input_mismatch", role="candidate")
            request_2d = copy.deepcopy(request)
            request_2d["candidate"]["manifest_path"] = str(alternate)
            result_2d = evaluate_geometry(request_2d, root / "result-2dgs")
            replay_2d = self._run_replay(Path(result_2d["reportPath"]), root / "again-2dgs", alternate)
            self.assertEqual(replay_2d["candidate"]["geometry_manifest"]["source"]["backend"], "2dgs")
            self.assertEqual(new["artifacts"], replay_2d["artifacts"])
            cloud.write_bytes(cloud.read_bytes() + b"\n")
            with self.assertRaisesRegex(GeometryEvaluationError, "input_hash_mismatch"):
                evaluate_geometry(request, root / "tampered")
            self.assertFalse((root / "tampered").exists())

    def test_free_scale_fit_is_diagnostic_and_never_replaces_original_scale_result(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            reference = root / "reference.ply"
            candidate = root / "candidate.ply"
            expected = np.asarray([[0., 0., 1.], [2., 0., 1.], [2., 1., 1.], [0., 1., 1.]])
            write_ply(reference, expected, [[0, 1, 2], [0, 2, 3]])
            write_ply(candidate, expected * 2. + [5., -3., 2.], [[0, 1, 2], [0, 2, 3]])
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"path": str(candidate), "frame": "survey", "unit": "m", "to_evaluation": identity()},
                "reference": {"path": str(reference), "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "independent-anchors"}},
                "sampling": {"count": 64, "seed": 12}, "coverage_threshold": .02,
                "dimensions": [{"id": "width", "kind": "axis_extent", "axis": [1., 0., 0.]}],
                "diagnostic_registration": {"kind": "similarity", "candidate_indices": [0, 1, 2, 3],
                    "reference_indices": [0, 1, 2, 3],
                    "region": {"min": [-1., -4., 0.], "max": [10., 3., 5.], "frame": "survey", "unit": "m"}}}
            output = evaluate_geometry(request, root / "result")
            report = json.loads(Path(output["reportPath"]).read_text(encoding="utf-8"))
            self.assertEqual(report["dimensions"][0]["relative_bias"], 1.)
            self.assertGreater(report["candidate_to_reference"]["statistics"]["rmse"], 1.)
            diagnostic = report["diagnostic_registration"]
            self.assertAlmostEqual(diagnostic["transform"]["s"], .5, places=12)
            self.assertEqual(diagnostic["degrees_of_freedom"], 7)
            self.assertTrue(diagnostic["main_result_unchanged"])
            self.assertLess(diagnostic["after"]["candidate_to_reference"]["statistics"]["rmse"], 1e-10)
            self.assertFalse(report["physical_model_accuracy_certified"])

    def test_cancel_staged_report_before_publication_and_retry(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            a, b = root / "a.ply", root / "b.ply"
            write_ply(a, [[0., 0., .125], [1., 0., .125], [0., 1., .125]], [[0, 1, 2]])
            write_ply(b, [[0., 0., 0.], [1., 0., 0.], [0., 1., 0.]], [[0, 1, 2]])
            request = self._review_request(a, b)
            for dimensions in (0, 180):
                with self.subTest(dimensions=dimensions):
                    request["dimensions"] = [{"id": f"幅-{i}", "axis": [1, i, 0], "kind": "axis_extent"}
                                             for i in range(dimensions)]
                    control = root / f"control-{dimensions}"
                    evaluate_geometry(request, control)
                    original = {p: p.read_bytes() for p in (a, b, control / "report.json", control / "distances.npz")}
                    parent = root / f"outputs-{dimensions}"
                    parent.mkdir()
                    dest = parent / "result"

                    def cancel_during_write():
                        # A small report may stay buffered until close. Observe
                        # only our staging area, without timing or process hooks.
                        return any((p / "report.json").is_file() and (p / "report.json").stat().st_size
                                   for p in parent.iterdir() if p != dest)

                    with self.assertRaisesRegex(GeometryEvaluationError, "geometry_evaluation_cancelled"):
                        evaluate_geometry(request, dest, cancelled=cancel_during_write)
                    self.assertEqual(list(parent.iterdir()), [])
                    evaluate_geometry(request, dest)
                    for filename in ("report.json", "distances.npz"):
                        self.assertEqual((dest / filename).read_bytes(), original[control / filename])
                    self.assertEqual({p: p.read_bytes() for p in original}, original)

    def test_cli_finishes_with_open_control_pipe_and_cancel_preserves_existing_data(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate = root / "candidate.ply"
            write_ply(candidate, [[0., 0., .2]])
            source_bytes = candidate.read_bytes()
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"path": "candidate.ply", "frame": "survey", "unit": "m", "to_evaluation": identity()},
                "reference": {"kind": "plane_patch", "origin": [0., 0., 0.], "axis_u": [1., 0., 0.],
                    "axis_v": [0., 1., 0.], "range_u": [-1., 1.], "range_v": [-1., 1.],
                    "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "analytic"}},
                "sampling": {"count": 4, "seed": 0}, "coverage_threshold": .01}
            config = root / "request.json"
            config.write_text(json.dumps(request), encoding="utf-8")
            script = Path(__file__).resolve().parents[2] / "worker/geometry_evaluation.py"
            command = [sys.executable, "-B", str(script), "--config", str(config), "--output-directory", str(root / "result")]
            environment = dict(os.environ, PYTHONUTF8="1", PYTHONDONTWRITEBYTECODE="1")
            with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                  env=environment) as process:
                try:
                    self.assertEqual(process.wait(timeout=15), 0, process.stderr.read().decode())
                finally:
                    process.stdin.close()
                report = json.loads(process.stdout.read())
                self.assertTrue(report["success"])
            command[-1] = str(root / "cancelled")
            cancelled = subprocess.run(command, input=b"cancel\n", stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                       timeout=15, env=environment)
            self.assertEqual(cancelled.returncode, 130, cancelled.stderr.decode())
            self.assertEqual(json.loads(cancelled.stdout)["code"], "geometry_evaluation_cancelled")
            self.assertFalse((root / "cancelled").exists())
            self.assertTrue((root / "result/report.json").is_file())
            self.assertEqual(candidate.read_bytes(), source_bytes)

    def test_native_mixed_case_gaussian_centres_are_refused_in_either_role(self):
        from plyfile import PlyData, PlyElement
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            ordinary, raw = root / "surface.ply", root / "raw.ply"
            write_ply(ordinary, [[0., 0., 0.]])
            for dim in (2, 3):
                names = ["x", "y", "z", "Opacity", "scale_0", "scale_1"]
                if dim == 3:
                    names += ["SCALE_2"]
                names += ["Rot_" + str(i) for i in range(4)] + ["f_dc_" + str(i) for i in range(3)]
                data = np.zeros(1, dtype=[(name, "f4") for name in names])
                data["Rot_0"] = 1.
                PlyData([PlyElement.describe(data, "vertex")], text=dim == 2).write(raw)
                before = raw.read_bytes()
                for role in ("candidate", "reference"):
                    with self.subTest(dim=dim, role=role):
                        request = self._review_request(ordinary, ordinary)
                        request[role].update(path=str(raw), kind="points")
                        output = root / (role + str(dim))
                        with self.assertRaisesRegex(GeometryEvaluationError, "geometry_gaussian_centres_not_surface"):
                            evaluate_geometry(request, output)
                        self.assertFalse(output.exists())
                        self.assertEqual(raw.read_bytes(), before)

    def test_similar_survey_fields_and_list_properties_do_not_make_a_splat(self):
        from plyfile import PlyData, PlyElement
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            reference = root / "reference.ply"
            write_ply(reference, [[0., 0., 0.]])
            fields = ["x", "y", "z", "Opacity", "scale_0", "scale_1", "rot_0", "rot_1", "rot_2",
                      "scale_confidence", "rot_error", "f_rest_residual"]
            for label, extra in (("partial", []), ("rotation_list", [("rot_3", "O")]),
                                 ("scale_list", [("rot_3", "f4"), ("scale_2", "O")])):
                with self.subTest(label=label):
                    data = np.zeros(1, dtype=[(name, "f4") for name in fields] + extra)
                    for key, kind in extra:
                        if kind == "O":
                            data[key][0] = np.array([1, 2], dtype=np.int32)
                    path = root / (label + ".ply")
                    PlyData([PlyElement.describe(data, "vertex")]).write(path)
                    before = path.read_bytes()
                    result = evaluate_geometry(self._review_request(path, reference), root / label)
                    report = json.loads(Path(result["reportPath"]).read_text(encoding="utf-8"))
                    self.assertEqual(report["candidate"]["kind"], "points")
                    self.assertEqual(path.read_bytes(), before)

    def test_raw_gaussian_centres_are_not_silently_treated_as_surface_geometry(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate = root / "gaussians.ply"
            candidate.write_text("ply\nformat ascii 1.0\nelement vertex 1\nproperty double x\nproperty double y\nproperty double z\n"
                "property float opacity\nproperty float f_dc_0\nproperty float scale_0\nend_header\n0 0 1 2 .1 -4\n", encoding="utf-8")
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"path": str(candidate), "frame": "survey", "unit": "m", "to_evaluation": identity()},
                "reference": {"kind": "plane_patch", "origin": [0., 0., 0.], "axis_u": [1., 0., 0.],
                    "axis_v": [0., 1., 0.], "range_u": [-1., 1.], "range_v": [-1., 1.],
                    "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "analytic"}},
                "sampling": {"count": 4, "seed": 0}, "coverage_threshold": .01}
            with self.assertRaisesRegex(GeometryEvaluationError, "gaussian_centres_not_surface"):
                evaluate_geometry(request, root / "result")
            self.assertFalse((root / "result").exists())

    def test_unknown_controls_or_unknown_metric_units_are_not_silently_accepted(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate = root / "point.ply"
            write_ply(candidate, [[0., 0., .1]])
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"path": str(candidate), "frame": "survey", "unit": "m", "to_evaluation": identity()},
                "reference": {"kind": "plane_patch", "origin": [0., 0., 0.], "axis_u": [1., 0., 0.],
                    "axis_v": [0., 1., 0.], "range_u": [-1., 1.], "range_v": [-1., 1.],
                    "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "analytic"}},
                "sampling": {"count": 4, "seed": 0}, "coverage_threshold": .01,
                "silently_fit_scale": True}
            with self.assertRaisesRegex(GeometryEvaluationError, "unsupported_evaluation_options"):
                evaluate_geometry(request, root / "unknown-control")
            self.assertFalse((root / "unknown-control").exists())
            del request["silently_fit_scale"]
            request["candidate"]["unit"] = "unknown"
            with self.assertRaisesRegex(GeometryEvaluationError, "unknown_or_incompatible_units"):
                evaluate_geometry(request, root / "unknown-unit")
            self.assertFalse((root / "unknown-unit").exists())

    def test_queries_without_roi_reuse_samples_and_preserve_ties(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            a, b = root / "candidate.ply", root / "reference.ply"
            write_ply(a, [(x, 0., 0.) for x in (0., 2., 0., 1.)])
            write_ply(b, [(x, 0., 0.) for x in (-.25, 1., 3., 1.)])
            request = self._review_request(a, b)
            request["coverage_threshold"] = .25
            sampled = []
            sample = evaluation._sample

            def remember(*args):
                points, details = sample(*args)
                sampled.append((points, points.tobytes()))
                return points, details

            with mock.patch.object(evaluation, "_sample", remember), mock.patch.object(
                    evaluation, "_distances", wraps=evaluation._distances) as searches:
                evaluate_geometry(request, root / "full")
            self.assertEqual(searches.call_count, 2)
            report = json.loads((root / "full/report.json").read_bytes())
            self.assertEqual(report["completeness"]["reference_sample_count"], 4)
            self.assertEqual(report["completeness"]["covered_count"], 3)
            with np.load(root / "full/distances.npz", allow_pickle=False) as data:
                # The second candidate is tied between x=1 and x=3. Repeated rows stay separate.
                np.testing.assert_array_equal(data["candidate_distances"], [.25, 1., .25, 0.])
                np.testing.assert_array_equal(data["reference_distances"], [.25, 0., 1., 0.])
                for i, role in enumerate(("candidate", "reference")):
                    points, original = sampled[i]
                    self.assertEqual(report["sampling"][role + "_outside_roi"], 0)
                    self.assertEqual(points.tobytes(), original)
                    np.testing.assert_array_equal(data[role + "_points"], points)
                    self.assertIs(searches.call_args_list[i].args[0], points)

    def test_explicit_roi_keeps_closed_queries_and_unclipped_nearest_targets(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            a, b = root / "candidate.ply", root / "reference.ply"
            write_ply(a, [(x, 0., 0.) for x in (0., 2., 0., 1.)])
            write_ply(b, [(x, 0., 0.) for x in (-.25, 1., 3., 1.)])
            request = self._review_request(a, b)
            request["roi"] = dict(frame="survey", unit="m", min=[0, -1, -1], max=[1, 1, 1])
            report, data = self._measure_fixture(root, request)
            self.assertEqual(report["sampling"]["candidate_outside_roi"], 1)
            self.assertEqual(report["sampling"]["reference_outside_roi"], 2)
            self.assertEqual(report["completeness"]["reference_sample_count"], 2)
            np.testing.assert_array_equal(data["candidate_points"][:, 0], [0., 0., 1.])
            np.testing.assert_array_equal(data["reference_points"][:, 0], [1., 1.])
            # The nearest target at x=-.25 is outside the query box.
            np.testing.assert_array_equal(data["candidate_distances"], [.25, .25, 0.])
            np.testing.assert_array_equal(data["reference_distances"], [0., 0.])

    def test_explicit_roi_retains_missing_reference_region(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate = root / "partial.ply"
            write_ply(candidate, [[0., 0., 0.], [.5, 0., 0.], [.5, 1., 0.], [0., 1., 0.]], [[0, 1, 2], [0, 2, 3]])
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"path": str(candidate), "frame": "survey", "unit": "m", "to_evaluation": identity()},
                "reference": {"kind": "plane_patch", "origin": [0., 0., 0.], "axis_u": [1., 0., 0.],
                    "axis_v": [0., 1., 0.], "range_u": [0., 1.], "range_v": [0., 1.],
                    "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "whole-plane"}},
                "sampling": {"count": 32, "seed": 4, "reference_grid_shape": [8, 4]}, "coverage_threshold": .01,
                "roi": {"min": [.5, 0., -.01], "max": [1., 1., .01], "frame": "survey", "unit": "m"}}
            output = evaluate_geometry(request, root / "result")
            report = json.loads(Path(output["reportPath"]).read_text(encoding="utf-8"))
            self.assertEqual(report["roi"]["definition"], "query_samples_in_closed_aabb_targets_not_clipped")
            self.assertEqual(report["candidate_to_reference"]["statistics"]["sample_count"], 0)
            self.assertIsNone(report["candidate_to_reference"]["statistics"]["mean"])
            self.assertEqual(report["completeness"]["reference_sample_count"], 16)
            self.assertEqual(report["completeness"]["missing_count"], 16)
            self.assertEqual(report["sampling"]["reference_outside_roi"], 16)

    def test_missing_half_plane_is_not_hidden_by_zero_one_way_error(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate = root / "half.ply"
            write_ply(candidate, [[0., 0., 0.], [.5, 0., 0.], [.5, 1., 0.], [0., 1., 0.]], [[0, 1, 2], [0, 2, 3]])
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"path": str(candidate), "frame": "survey", "unit": "m", "to_evaluation": identity()},
                "reference": {"kind": "plane_patch", "origin": [0., 0., 0.], "axis_u": [1., 0., 0.],
                    "axis_v": [0., 1., 0.], "range_u": [0., 1.], "range_v": [0., 1.],
                    "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "whole-plane"}},
                "sampling": {"count": 16, "seed": 19, "reference_grid_shape": [4, 4]}, "coverage_threshold": .01}
            output = evaluate_geometry(request, root / "result")
            report = json.loads(Path(output["reportPath"]).read_text(encoding="utf-8"))
            self.assertEqual(report["sampling"]["reference_grid_shape"], [4, 4])
            self.assertAlmostEqual(report["candidate_to_reference"]["statistics"]["rmse"], 0., places=12)
            self.assertEqual(report["completeness"]["covered_count"], 8)
            self.assertEqual(report["completeness"]["missing_count"], 8)
            self.assertEqual(report["completeness"]["coverage_fraction"], .5)
            self.assertGreater(report["reference_to_candidate"]["statistics"]["rmse"], .1)
            with np.load(output["distancesPath"], allow_pickle=False) as samples:
                self.assertEqual(np.count_nonzero(~samples["reference_covered"]), 8)

    def test_explicit_dimension_keeps_original_scale_bias_visible(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate = root / "scale.ply"
            reference = root / "reference.ply"
            write_ply(candidate, [[10., 2., 0.], [15.5, 2., 0.], [15.5, 5., 0.], [10., 5., 0.]], [[0, 1, 2], [0, 2, 3]])
            write_ply(reference, [[10., 2., 0.], [15., 2., 0.], [15., 5., 0.], [10., 5., 0.]], [[0, 1, 2], [0, 2, 3]])
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"path": str(candidate), "frame": "survey", "unit": "m", "to_evaluation": identity()},
                "reference": {"path": str(reference), "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "known-plane"}},
                "sampling": {"count": 32, "seed": 1}, "coverage_threshold": .02,
                "dimensions": [{"id": "span", "kind": "axis_extent", "axis": [1., 0., 0.]}]}
            output = evaluate_geometry(request, root / "result")
            report = json.loads(Path(output["reportPath"]).read_text(encoding="utf-8"))
            measurement = report["dimensions"][0]
            self.assertEqual(measurement["id"], "span")
            self.assertEqual(measurement["candidate_value"], 5.5)
            self.assertEqual(measurement["reference_value"], 5.)
            self.assertEqual(measurement["signed_bias"], .5)
            self.assertAlmostEqual(measurement["relative_bias"], .1)
            self.assertEqual(report["alignment"]["main"], "explicit_recorded_known_transforms")

    def test_known_plane_offset_reports_both_directions_and_missing_surface(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            candidate = root / "candidate.ply"
            write_ply(candidate, [[-1., 4., 2.25], [4., 4., 2.25],
                                  [4., 7., 2.25], [-1., 7., 2.25]], [[0, 1, 2], [0, 2, 3]])
            request = {"schema": "gsw.geometry_evaluation_request/1",
                "evaluation_frame": {"id": "survey", "unit": "m"},
                "candidate": {"path": str(candidate), "frame": "survey", "unit": "m",
                              "to_evaluation": identity()},
                "reference": {"kind": "plane_patch", "origin": [-1., 4., 2.],
                    "axis_u": [1., 0., 0.], "axis_v": [0., 1., 0.],
                    "range_u": [0., 5.], "range_v": [0., 3.],
                    "frame": "survey", "unit": "m", "to_evaluation": identity(),
                    "provenance": {"role": "independent_reference", "source": "analytic-plane"}},
                "sampling": {"count": 256, "seed": 7}, "coverage_threshold": .1,
                "quantiles": [0., .5, .9, .95, 1.]}
            result = evaluate_geometry(request, root / "result")
            report = json.loads(Path(result["reportPath"]).read_text(encoding="utf-8"))
            for direction in ("candidate_to_reference", "reference_to_candidate"):
                stats = report[direction]["statistics"]
                self.assertEqual(stats["sample_count"], 256)
                self.assertAlmostEqual(stats["mean"], .25, places=6)
                self.assertAlmostEqual(stats["median"], .25, places=6)
                self.assertAlmostEqual(stats["rmse"], .25, places=6)
            self.assertEqual(report["completeness"]["covered_count"], 0)
            self.assertEqual(report["completeness"]["missing_count"], 256)
            self.assertEqual(report["completeness"]["coverage_fraction"], 0.)
            self.assertFalse(report["physical_model_accuracy_certified"])
            with np.load(result["distancesPath"], allow_pickle=False) as arrays:
                self.assertEqual(arrays["reference_covered"].sum(), 0)
                np.testing.assert_allclose(arrays["candidate_distances"], .25, atol=1e-6)


class MeshSearchTests(unittest.TestCase):
    @staticmethod
    def mesh(triangles):
        vertices = np.asarray(triangles, dtype=np.float64).reshape(-1, 3)
        return {"kind": "mesh", "points": vertices, "faces": np.arange(len(vertices)).reshape(-1, 3)}

    def test_exact_interior_edges_vertices_ties_skinny_and_empty(self):
        triangle = [[0., 0., 0.], [2., 0., 0.], [0., 2., 0.]]
        # Many nearer box centers/vertices must not displace the real surface.
        decoys = np.repeat([[[.4, .4, -.05], [.6, .4, -.05], [.4, .6, -.05]]], 31, axis=0)
        g = self.mesh(np.vstack(([triangle, triangle[::-1]], decoys)))
        q = np.array([[.5, .5, .125], [1., -3., 4.], [-3., -4., 0.], [0., 2., 0.], [1., 1., .25]])
        d, method = evaluation._distances(q, g, None, "bvh")
        self.assertEqual(method, "point_to_triangle_surface_unsigned_float64_bvh_v1")
        np.testing.assert_array_equal(d, [.125, 5., 5., 0., .25])
        skinny = self.mesh([[[0., 0., 0.], [1e8, 0., 0.], [1e8, 1., 0.]]] + [triangle] * 19)
        q = np.array([[7.5e7, .25, 0.], [7.5e7, .25, .125]])
        np.testing.assert_array_equal(evaluation._distances(q, skinny, None, "bvh")[0], [0., .125])
        self.assertEqual(evaluation._distances(q[:0], g, None, "bvh")[1], "no_query_samples")
        d, method = evaluation._distances(q, self.mesh([]), None, "bvh")
        self.assertEqual(method, "empty_target")
        self.assertTrue(np.isposinf(d).all())

    def test_random_mesh_parity_with_odd_leaf_sizes_and_large_origin(self):
        rng = np.random.RandomState(470219)
        for count, factor, offset in ((9, 1.e-12, 0.), (31, 1., 1.e10), (257, 1.e7, 0.), (67, 1., 0.)):
            with self.subTest(count=count):
                tri = rng.normal(size=(count, 1, 3)) + rng.normal(scale=.05, size=(count, 3, 3))
                tri[[0, -1]] = tri[3]
                q = np.vstack((rng.normal(size=(177, 3)), tri[::9, 0], tri[3]))
                q = q * factor + offset
                g = self.mesh(tri * factor + offset)
                expected, name = evaluation._distances(q, g, None)
                self.assertEqual(name, "point_to_triangle_surface_unsigned_float64")
                actual, _ = evaluation._distances(q, g, None, "bvh")
                np.testing.assert_array_equal(expected, actual)
                self.assertEqual(evaluation._statistics(actual, [.95]), evaluation._statistics(expected, [.95]))
                for threshold in (expected, np.nextafter(expected, 0.), np.nextafter(expected, np.inf)):
                    np.testing.assert_array_equal(actual <= threshold, expected <= threshold)

    def test_search_budget_and_cancellation_stop_without_partial_distances(self):
        mesh = self.mesh([[[0., 0., 0.], [1., 0., 0.], [0., 1., 0.]]] * 33)
        q = np.zeros((17, 3))
        for key in ("FACES", "BOXES", "BATCHES", "PAIRS"):
            with self.subTest(key=key), mock.patch.object(evaluation, "_BVH_MAX_" + key, 1):
                with self.assertRaisesRegex(GeometryEvaluationError, "geometry_distance_resource_limit") as error:
                    evaluation._distances(q, mesh, None, "bvh")
                self.assertEqual(error.exception.detail, "mesh_bvh_" + key.lower())
        calls = []

        def cancel():
            calls.append(True)
            return len(calls) == 12
        with self.assertRaisesRegex(GeometryEvaluationError, "geometry_evaluation_cancelled"):
            evaluation._distances(q, mesh, cancel, "bvh")

    def test_cli_boundary_roi_and_degenerate_input(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            a, b = root / "candidate.ply", root / "reference.ply"
            write_ply(a, [[-5., -5., 0.], [10., -5., 0.], [-5., 10., 0.]], [[0, 1, 2]] * 17)
            heights = [np.nextafter(.125, 0.), .125, np.nextafter(.125, np.inf)]
            write_ply(b, [[0., 0., float(z)] for z in heights] + [[1., 1., 1.]])
            request = GeometryEvaluationTests._review_request(a, b)
            # All mesh vertices and even the mesh plane are outside the ROI.
            request.update(coverage_threshold=.125, roi={"min": [-.1, -.1, .1], "max": [.1, .1, .2],
                                                         "frame": "survey", "unit": "m"})
            config = root / "request.json"
            config.write_text(json.dumps(request), encoding="utf-8")
            worker = Path(__file__).resolve().parents[2] / "worker/geometry_evaluation.py"
            args = [sys.executable, "-B", str(worker), "--config", str(config),
                    "--mesh-search", "bvh", "--output-directory", str(root / "测量")]
            result = subprocess.run(args, input=b"", capture_output=True, timeout=20)
            self.assertEqual(result.returncode, 0, result.stdout)
            receipt = json.loads(result.stdout)
            report = json.loads(Path(receipt["reportPath"]).read_text(encoding="utf-8"))
            self.assertEqual(report["request"], request)
            self.assertEqual(report["sampling"]["reference_outside_roi"], 1)
            self.assertEqual(report["completeness"]["reference_sample_count"], 3)
            self.assertEqual(report["completeness"]["covered_count"], 2)
            self.assertTrue(report["reference_to_candidate"]["definition"].endswith("_bvh_v1"))
            with np.load(receipt["distancesPath"], allow_pickle=False) as arrays:
                np.testing.assert_array_equal(arrays["reference_distances"], heights)
                np.testing.assert_array_equal(arrays["reference_covered"], [True, True, False])
            write_ply(a, [[0., 0., 0.], [1., 1., 1.], [2., 2., 2.]], [[0, 1, 2]])
            args[-1] = str(root / "bad")
            failed = subprocess.run(args, input=b"", capture_output=True, timeout=20)
            self.assertEqual(failed.returncode, 2)
            self.assertEqual(json.loads(failed.stdout)["code"], "geometry_degenerate_triangle")
            self.assertFalse(Path(args[-1]).exists())


if __name__ == "__main__":
    unittest.main()
