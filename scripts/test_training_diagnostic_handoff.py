# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Run the two read-only CLIs on the same synthetic inputs. No training dispatch."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from native.backend import camera_dataset as cd
from native.worker.canonical_training import prepare_training_dataset
from scripts.test_check_supervision_mask_bindings import alternatives, fixture, sha, write
from scripts.test_check_training_initialization import snapshot

SCRIPTS = Path(__file__).resolve().parent


def inputs(root, case):
    review, manifest = fixture(root)
    dataset, receipt = root / cd.MANIFEST_NAME, root / "review.json"
    current = root / "masks.json"
    if case == "mask_swap":
        current = root / "swapped.json"
        write(current, alternatives(manifest)[0])
    if case in ("missing_bounds", "outside"):
        # Build a separate synthetic capture and its known assignments from the fixture.
        # The original receipt stays intact. No real receipt is generated or migrated.
        fields = ("view_id", "image_path", "split", "K", "pixel_coordinates", "c2w_opencv")
        views = [{k: row[k] for k in fields} for row in cd.load_camera_dataset(dataset)["views"]]
        bounds = None
        if case == "outside":
            next(row for row in views if row["view_id"] == "B")["c2w_opencv"][0][3] = 6.
            bounds = [[-.02, -.02, 2.], [.02, .02, 3.]]
        dataset = root / "second.json"
        cd.write_camera_dataset({
            "schema": cd.SCHEMA, "source": {"kind": "synthetic"}, "pose_policy": "locked",
            "scale": {"status": "arbitrary"}, "normalization": {"mode": "none"}, "views": views,
            "initialization": {"kind": "random", "frame": "source", "count": 8,
                               "seed": 7, "bounds": bounds}}, dataset)
        identity = cd.load_camera_dataset(dataset)["data_identity"]
        receipt, current = root / "second-review.json", root / "second-masks.json"
        write(receipt, dict(review, dataset_identity=identity))
        write(current, dict(manifest, dataset_identity=identity))
    expected = "0" * 64 if case == "stale_identity" else cd.load_camera_dataset(dataset)["data_identity"]
    return dataset, receipt, current, expected


class DiagnosticHandoff(unittest.TestCase):
    def invoke(self, root, script, argv, expected_exit):
        before = snapshot(root)
        proc = subprocess.run([sys.executable, "-I", "-B", SCRIPTS / script, *argv],
                              cwd=root, input=b"", capture_output=True, timeout=30)
        self.assertEqual(snapshot(root), before)
        self.assertEqual(proc.returncode, expected_exit, (proc.stdout, proc.stderr))
        self.assertEqual(proc.stderr, b"")
        self.assertNotIn(str(root), proc.stdout.decode("utf-8"))
        return json.loads(proc.stdout)

    def test_independent_results_on_shared_images(self):
        trace = []
        for case, status, rc in (("control", "geometry_pass_only", 0),
                                 ("mask_swap", "geometry_pass_only", 0),
                                 ("missing_bounds", "needs_input", 2),
                                 ("stale_identity", "not_checked", 3),
                                 ("outside", "rejected", 2)):
            with self.subTest(case=case), tempfile.TemporaryDirectory() as directory:
                root = Path(directory).resolve()
                dataset, receipt, current, expected = inputs(root, case)
                files = snapshot(root)
                args = ["--dataset", dataset, "--expected-identity", expected,
                        "--backend", "3dgs", "--resolution", "1"]
                full = self.invoke(root, "check_training_initialization.py", args, rc)
                fast = self.invoke(root, "check_training_initialization.py", args + ["--fast-diagnostic"], rc)
                checked = fast.pop("fast_diagnostic", None)
                self.assertEqual(full, fast)
                self.assertEqual(full["status"], status)
                if status == "not_checked":
                    self.assertEqual(full["error"], "camera_data_identity_mismatch")
                else:
                    self.assertTrue(full["geometry_only"])
                    self.assertIs(full["training_verified"], False)
                if status in ("geometry_pass_only", "rejected"):
                    self.assertEqual(checked["full_reference_views"] + checked["witness_reference_views"], 2)
                    self.assertEqual(full["masks"], "not_used_by_visibility_check")
                else:
                    self.assertIsNone(checked)
                    self.assertNotIn("any_training_view", full)
                    self.assertNotIn("rejected_views", full)
                if case == "missing_bounds":
                    self.assertEqual(full["errors"], ["initialization_bounds_required"])

                # Supply the independent mask receipt even after an inconclusive geometry result.
                mask_rc = 2 if case == "mask_swap" else 3
                mask = self.invoke(root, "check_supervision_mask_bindings.py",
                                   ["--dataset", dataset, "--supervision", current, "--receipt", receipt,
                                    "--expected-receipt-sha256", sha(receipt)], mask_rc)
                for key in ("training_admitted", "fair_scoring_admitted", "masks_applied", "provenance_verified"):
                    self.assertIs(mask[key], False)
                if case == "mask_swap":
                    self.assertEqual((mask["status"], mask["code"]), ("rejected", "binding_mismatch"))
                    self.assertEqual(mask["differences"], [dict(view_id=k, fields=["mask_sha256"]) for k in "AB"])
                else:
                    self.assertEqual(mask["status"], "hold")
                    self.assertIs(mask["bindings_match"], True)
                    self.assertEqual(set(mask["manual_review"]), {"en", "ja", "zh-CN"})
                    if status != "not_checked":
                        self.assertEqual(full["data_identity"], mask["dataset_identity"])

                row = dict(case=case, full_exit=rc, fast_exit=rc, geometry=status,
                           mask_exit=mask_rc, mask_status=mask["status"], files=len(files))
                if case == "outside":
                    rejected = [(v["view_id"], v["reason"]) for v in full["rejected_views"]]
                    self.assertEqual(rejected, [("B", "outside")])
                    with self.assertRaises(cd.CameraDatasetError) as caught:
                        prepare_training_dataset(dataset, root / "unused", resolution=1)
                    self.assertEqual((caught.exception.code, caught.exception.detail),
                                     ("camera_no_visible_initialization", "B"))
                    self.assertFalse((root / "unused").exists())
                    row.update(preparation_error=caught.exception.code, view_id=caught.exception.detail)
                self.assertEqual(snapshot(root), files)
                trace.append(row)
        if __name__ == "__main__":
            print(json.dumps(trace, sort_keys=True))


if __name__ == "__main__":
    unittest.main()
