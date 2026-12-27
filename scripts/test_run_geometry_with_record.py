# SPDX-License-Identifier: MIT
"""CPU-only integration checks for the opt-in geometry command."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
WORKER = "native/worker/geometry_evaluation.py"
LAUNCH = "scripts/run_geometry_with_record.py"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def invoke(*args, code=0):
    p = subprocess.run([sys.executable, "-B", *map(str, args)], cwd=ROOT, stdin=subprocess.DEVNULL,
                       capture_output=True, timeout=30)
    if p.returncode != code:
        raise AssertionError((p.returncode, p.stdout, p.stderr))
    return p.stdout


def config():
    pose = dict(s=1, R=[[1, 0, 0], [0, 1, 0], [0, 0, 1]], t=[0, 0, 0], input_frame="wall", output_frame="wall")
    plane = dict(kind="plane_patch", unit="m", frame="wall", to_evaluation=pose, axis_u=[1, 0, 0],
                 axis_v=[0, 1, 0], range_u=[0, 1], range_v=[0, 1])
    return dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="wall", unit="m"),
                candidate=dict(plane, origin=[0, 0, .125]),
                reference=dict(plane, origin=[0, 0, 0], provenance=dict(role="independent_reference", source="synthetic")),
                coverage_threshold=.125, sampling=dict(seed=3, count=4, reference_grid_shape=[2, 2]))


class RunRecordTests(unittest.TestCase):
    def test_record_and_replay_match_default_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            request = root / "config.json"
            request.write_text(json.dumps(config()), encoding="utf-8")
            plain, first, replay = [root / name for name in ("plain", "first", "replay")]
            output = json.loads(invoke(WORKER, "--config", request, "--output-directory", plain))
            self.assertEqual(set(output), {"success", "reportPath", "distancesPath", "summary"})
            self.assertTrue(output["success"])
            self.assertEqual(Path(output["reportPath"]), plain / "report.json")
            reports = {}
            for label, folder in (("甲", first), ("B", replay)):
                args = ["--config", request] if folder == first else [
                    "--replay-report", first / "report.json", "--report-sha256", digest(first / "report.json")]
                raw = invoke(LAUNCH, label, *args, "--output-directory", folder)
                self.assertNotIn(str(root).encode(), raw)
                result = json.loads(raw)
                self.assertEqual(list(result), [label])
                row = result[label]
                self.assertEqual(set(row), {"source_sha256", "report_sha256", "environment"})
                self.assertEqual(row["report_sha256"], digest(folder / "report.json"))
                self.assertEqual(row["source_sha256"], digest(ROOT / "native/backend/geometry_evaluation.py"))
                self.assertIn("numpy=" + np.__version__, row["environment"])
                self.assertEqual(sorted(p.name for p in folder.iterdir()), ["distances.npz", "report.json"])
                for name in ("report.json", "distances.npz"):
                    self.assertEqual((folder / name).read_bytes(), (plain / name).read_bytes())
                reports.update(result)
            manifest = root / "records.json"
            manifest.write_text(json.dumps(reports), encoding="utf-8")
            result = json.loads(invoke("scripts/compare_geometry_reports.py", "--json", "--evaluator-records",
                                       manifest, "--report", "甲", first / "report.json", "--report", "B",
                                       replay / "report.json"))
            self.assertEqual(result["evaluator_declarations"]["status"], "same")
            self.assertFalse(result["evaluator_declarations"]["verified"])
            saved = [request, manifest] + [d / name for d in (plain, first, replay)
                                           for name in ("report.json", "distances.npz")]
            before = [digest(p) for p in saved]
            self.assertEqual(invoke(LAUNCH, "甲", "--config", request, "--output-directory", first, code=2), b"")
            self.assertEqual([digest(p) for p in saved], before)

    def test_redirected_comparison_encoding(self):
        def capture(encoding, *args):
            return subprocess.run([sys.executable, "-B", *args], cwd=ROOT, stdin=subprocess.DEVNULL,
                                  env=dict(os.environ, PYTHONIOENCODING=encoding), capture_output=True, timeout=30)

        with tempfile.TemporaryDirectory() as tmp:
            labels = ("建筑 甲", "測量 乙")
            args = []
            for i, label in enumerate(labels):
                folder = Path(tmp) / label
                request = folder.with_suffix(".json")
                data = config()
                data["candidate"]["origin"][2] = .125 * (i + 1)
                request.write_text(json.dumps(data), encoding="utf-8")
                run = capture("cp932", LAUNCH, label, "--config", request, "--output-directory", folder)
                self.assertEqual((run.returncode, run.stderr), (0, b""))
                report = folder / "report.json"
                self.assertEqual(json.loads(run.stdout.decode("utf-8"))[label]["report_sha256"], digest(report))
                args.extend(["--report", label, report])

            for flags, code in (([], 0), (["--language", "en_US"], 0), (["--language", "ja_JP"], 0),
                                (["--json"], 0), (["--json"], 2)):
                with self.subTest(flags=flags, code=code):
                    cmd = ["scripts/compare_geometry_reports.py", *(args if not code else args[:3]), *flags]
                    expected = capture("utf-8", *cmd)
                    actual = capture("cp932", *cmd)
                    self.assertEqual((actual.returncode, actual.stdout, actual.stderr),
                                     (code, expected.stdout, expected.stderr))
                    if code:
                        self.assertEqual(actual.stdout, b"")
                        self.assertIn("对照失败", actual.stderr.decode("utf-8"))
                    elif "--json" in flags:
                        doc = json.loads(actual.stdout.decode("utf-8"))
                        self.assertEqual([row["label"] for row in doc["reports"]], list(labels))
                    else:
                        for label in labels:
                            self.assertIn(label, actual.stdout.decode("utf-8"))

    def test_unknown_source(self):
        sys.path.insert(0, str(ROOT))
        from native.worker.geometry_evaluation import evaluate_geometry
        from scripts.run_geometry_with_record import SOURCE, _source_digest
        self.assertIsNone(_source_digest(SOURCE.read_bytes() + b"\n", evaluate_geometry))


if __name__ == "__main__":
    unittest.main()
