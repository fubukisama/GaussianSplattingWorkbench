# SPDX-License-Identifier: MIT
"""Synthetic worker integration. Never call run or resume."""
import copy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
if __package__ in (None, ""):
    sys.path.insert(0, str(ROOT))

from native.backend.tests.test_scale_constraints import control, distance, request
from native.worker import test_training_batch


def read(path):
    return json.loads(path.read_bytes())


def save(path, value):
    with path.open("x", encoding="utf-8") as out:
        json.dump(value, out, ensure_ascii=False)
    return path


def snapshot(path):
    return {p.relative_to(path): hashlib.sha256(p.read_bytes()).digest() if p.is_file() else None
            for p in path.rglob("*")}


def cli(script, *args, code=0):
    p = subprocess.run([sys.executable, "-B", ROOT / script, *args], input=b"", capture_output=True,
                       cwd=ROOT, timeout=30)
    if p.returncode != code:
        raise AssertionError((p.returncode, p.stdout, p.stderr))
    return json.loads(p.stdout.splitlines()[-1])


class FreshScaleBatchTests(unittest.TestCase):
    def setUp(self):
        self.old = test_training_batch.TrainingBatchWorkerTests(methodName="runTest")
        self.old.setUp()
        self.addCleanup(self.old.doCleanups)
        self.root = self.old.root / "new project"
        self.root.mkdir()
        self.template = self.old.pinned_request()
        self.template["matrix"]["backend"] = ["3dgs", "2dgs"]
        save(self.old.workspace / "saved-request.json", self.template)
        self.before = snapshot(self.old.workspace)

    def tearDown(self):
        self.assertEqual(snapshot(self.old.workspace), self.before)

    def version(self, name, deviation, *, independent=True):
        ids = ("A", "A:1", "1:B", "B")
        positions = (0, 1000 + deviation, 2000, 3000 - deviation)
        rows = [control(label, [4 * i, 1, 0], [x, 0, 0], reference_unit="mm", role="check",
                        independent_of_fit=independent, tolerance_m=.010,
                        provenance={"source": "synthetic", "measurement_id": str(i)})
                for i, (label, x) in enumerate(zip(ids, positions))]
        raw = save(self.root / (name + "-input.json"), request(self.old.data, [distance()] + rows))
        args = ["--dataset", self.old.dataset, "--request", raw,
                "--expected-identity", self.old.data["data_identity"]]
        script = "native/worker/scale_constraints.py"
        report = self.root / (name + "-solve.json")
        cli(script, "--operation", "solve", *args, "--report", report)
        solution = read(report)
        checks = solution["independent_checks"]
        pairs = {tuple(row["control_ids"]) for row in checks["derived_pairs"]}
        self.assertEqual(len(pairs), 6)
        self.assertAlmostEqual(max(r["residual_m"] for r in checks["per_constraint"]), deviation * .002)
        target = self.root / name
        created = self.root / (name + "-created.json")
        rejected = independent and deviation * 2 > 10
        verdict = ("fail" if rejected else "pass") if independent else "unverified"
        self.assertEqual(checks["status"], verdict)
        result = cli(script, "--operation", "create-version", *args, "--report", created,
                     "--output-directory", target, "--expected-solution-sha256", solution["solution_sha256"],
                     code=2 if rejected else 0)
        if rejected:
            self.assertEqual(result["code"], "camera_scale_independent_checks_failed")
            self.assertFalse(target.exists() or created.exists())
            return
        self.assertEqual(read(created), solution)
        return dict(id=name, path=str(target), data_identity=result["summary"]["dataIdentity"]), report

    def batch(self, datasets, label, publish=True, code=0):
        recipe = copy.deepcopy(self.template)
        recipe["datasets"] = datasets
        path = save(self.root / (label + "-request.json"), recipe)
        script = "native/worker/training_batch.py"
        args = ["--request", path, "--repository", ROOT, "--workspace", self.root]
        preview = self.root / (label + "-preview.json")
        response = cli(script, "--operation", "preview", *args, "--report", preview, code=code)
        if code:
            self.assertFalse(preview.exists())
            return response["code"]
        if not publish:
            return preview
        result = cli(script, "--operation", "create-plan", *args,
                     "--report", self.root / (label + "-plan.json"))
        return Path(result["planPath"]), preview

    def check(self, path, preview, reports, error=None):
        before = snapshot(self.root)
        args = [item for label, report in reports for item in ("--solution", label, report)]
        result = cli("scripts/check_fresh_scale_batch.py", "--plan", path, "--preview", preview,
                     *args, code=2 if error else 0)
        self.assertEqual(snapshot(self.root), before)
        self.assertFalse(result["training_started"] or result["resume_authorized"])
        if error:
            self.assertEqual(result["status"], "refused")
            self.assertEqual(result["code"], error)
        else:
            self.assertEqual(result["status"], "matched")
            self.assertEqual(result["batch_id"], path.parent.name)
            self.assertEqual(result["plan_sha256"], read(preview)["plan_sha256"])
            self.assertEqual(result["pending_runs"], len(reports) * 4)
            self.assertEqual({x["solution_sha256"] for x in result["datasets"]},
                             {read(r)["solution_sha256"] for _, r in reports})

    def test_failed_observations_cannot_publish_then_separate_valid_case_works(self):
        self.version("failed", 8)
        self.assertFalse((self.root / ".gsw").exists())
        version, report = self.version("accepted", 4)
        wrong_pin = dict(version, data_identity=self.old.data["data_identity"])
        self.assertEqual(self.batch([wrong_pin], "stale", code=2), "batch_dataset_identity_changed")
        self.assertFalse((self.root / ".gsw").exists())
        plan, preview = self.batch([version], "fresh")
        self.check(plan, preview, [("accepted", report)])
        self.check(plan, preview, [("accepted", self.root / "failed-solve.json")], "batch_solution_mismatch")

    def test_each_version_requires_its_own_reviewed_solution_and_preview(self):
        a, first = self.version("first", 4)
        b, second = self.version("second", 0)
        other = self.batch([a], "single", publish=False)
        plan, preview = self.batch([a, b], "both")
        reports = [("second", second), ("first", first)]
        self.check(plan, preview, reports)
        self.check(plan, other, reports, "batch_preview_mismatch")
        self.check(plan, preview, reports[:1], "batch_solution_set_mismatch")
        self.check(plan, preview, reports + reports[:1], "batch_solution_set_mismatch")
        self.check(plan, preview, [("second", first), ("first", second)], "batch_solution_mismatch")

    def test_a_valid_but_unverified_scale_is_not_a_checked_result(self):
        version, report = self.version("unverified", 0, independent=False)
        plan, preview = self.batch([version], "planned")
        self.check(plan, preview, [("unverified", report)], "scale_checks_not_passed")

    def test_existing_output_is_left_alone(self):
        version, report = self.version("set", 4)
        plan, preview = self.batch([version], "existing")
        output = plan.parent / "outputs"
        output.mkdir()
        save(output / "keep.json", {"synthetic": True})
        self.check(plan, preview, [("set", report)], "batch_not_fresh")


if __name__ == "__main__":
    unittest.main()
