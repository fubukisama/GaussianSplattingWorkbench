"""Real synthetic COLMAP import and desktop worker protocol. No training."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from native.backend.camera_admission import admit_locked_dataset
from native.backend.initialization import inspect_initialization
from native.worker.initialization import _projection_reason, _training_view_diagnostics
from scripts.test_check_training_initialization import VIEWS, WORKER, imported, inspect, snapshot


class InspectorReportTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def test_all_training_rows_are_bound_to_ids_without_replacing_statistics(self):
        path = imported(self.root)
        data = admit_locked_dataset(path)["dataset"]
        source = snapshot(self.root / "project")
        for backend in ("3dgs", "2dgs"):
            proc, report = inspect(self.root, path, data, backend)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertTrue(json.loads(proc.stdout)["success"])
            self.assertEqual(report["status"], "invalid")
            details = report.pop("training_view_diagnostics")
            self.assertEqual(report, inspect_initialization(data, path, report["request"]))
            self.assertEqual(len(details), 5)
            self.assertEqual({v["image_path"]: v["reason"] for v in details.values()},
                             {"images/正面.png": "inside", "images/left A.png": "outside",
                              "images/右 B.png": "outside", "images/near.png": "near",
                              "images/behind.png": "behind"})
            for view in data["views"]:
                if view["split"] == "train":
                    self.assertEqual(details[view["view_id"]]["image_path"], view["image_path"])
                else:
                    self.assertNotIn(view["view_id"], details)
            reversed_views = dict(data, views=list(reversed(data["views"])))
            self.assertEqual(_training_view_diagnostics(reversed_views, report), details)
        self.assertEqual(snapshot(self.root / "project"), source)

    def test_ready_inspection_hints_do_not_enter_version_or_archive(self):
        path = imported(self.root, [VIEWS[0], ("second.png", .02, 0.), ("holdout.png", 0., 1.5)])
        data = admit_locked_dataset(path)["dataset"]
        before = snapshot(path)
        proc, report = inspect(self.root, path, data)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(report["status"], "ready")
        details = report.pop("training_view_diagnostics")
        self.assertEqual([v["reason"] for v in details.values()], ["inside", "inside"])
        proc, created = inspect(self.root, path, data, operation="create-version")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertNotIn("training_view_diagnostics", created)
        dest = self.root / "version"
        fresh = admit_locked_dataset(dest, created["created_data_identity"])["dataset"]
        record = fresh["initialization_derivation"]["report_manifest"]
        archived = json.loads((dest / record["path"]).read_bytes())
        self.assertNotIn("training_view_diagnostics", archived)
        self.assertEqual(archived["coverage"], report["coverage"])
        self.assertEqual(archived["point_sha256"], report["point_sha256"])
        self.assertEqual(snapshot(path), before)

    def test_missing_bounds_and_incomplete_counts_do_not_label_cameras_as_behind(self):
        path = imported(self.root)
        data = admit_locked_dataset(path)["dataset"]
        missing = dict(data, initialization={"kind": "random", "count": 4, "seed": 0,
                                            "frame": "source", "priors": []})
        proc, report = inspect(self.root, path, missing)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(report["status"], "needs_input")
        self.assertNotIn("training_view_diagnostics", report)
        self.assertNotIn("coverage", report)
        for count in (0, None, 3, True):
            self.assertEqual(_projection_reason({"initial_points": 2, "positive_depth": count,
                                               "forward_past_backend_near": 1, "inside_image": 0}), "unknown")
        self.assertEqual(_projection_reason({}), "unknown")

    def test_identity_cancel_retry_and_existing_report(self):
        path = imported(self.root)
        data = admit_locked_dataset(path)["dataset"]
        request = self.root / "input.json"
        request.write_text(json.dumps({"schema": "gsw.initialization_request/1",
            "input_data_identity": data["data_identity"], "backend": "3dgs",
            "resolution": 1, "initialization": data["initialization"]}), encoding="utf-8")
        output = self.root / "result.json"
        args = [sys.executable, "-B", WORKER / "initialization.py", "--operation", "inspect",
                "--request", request, "--report", output, "--dataset", path, "--expected-identity"]

        def run(identity, control=b""):
            return subprocess.run(args + [identity], input=control, capture_output=True, timeout=30)

        source = snapshot(self.root)
        for identity, control, rc, code in (
                ("0" * 64, b"", 2, "camera_data_identity_mismatch"),
                (data["data_identity"], b"cancel\n", 130, "camera_import_cancelled")):
            proc = run(identity, control)
            self.assertEqual(proc.returncode, rc, proc.stderr)
            self.assertEqual(json.loads(proc.stderr)["code"], code)
            self.assertEqual(snapshot(self.root), source)
        retry = run(data["data_identity"])
        self.assertEqual(retry.returncode, 0, retry.stderr)
        self.assertEqual(json.loads(output.read_bytes())["status"], "invalid")
        saved = snapshot(self.root)
        self.assertEqual(set(saved) - set(source), {"result.json"})
        self.assertEqual(run(data["data_identity"]).returncode, 2)
        self.assertEqual(snapshot(self.root), saved)
        del saved["result.json"]
        self.assertEqual(saved, source)


if __name__ == "__main__":
    unittest.main()
