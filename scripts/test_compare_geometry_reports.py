# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""CPU-only checks against real v1 reports. No trainer, renderer or downloads."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native.backend.geometry_evaluation import evaluate_geometry
from scripts.compare_geometry_reports import compare


class GeometryComparisonTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        for name, offset, count in (("ref", 0, 4), ("other", -0.125, 4), ("A", 0.125, 4),
                                    ("B", 0.25, 4), ("C", 0, 3), ("empty", 0, 0)):
            header = ("ply\nformat ascii 1.0\nelement vertex %d\nproperty double x\n"
                      "property double y\nproperty double z\nend_header\n") % count
            points = "".join(f"{i % 2} {i // 2} {offset}\n" for i in range(count))
            (self.root / (name + ".ply")).write_text(header + points, encoding="ascii")
        self.a = self.measure("start")

    def measure(self, name, candidate="A", reference="ref", threshold=.125, seed=3, limit=1, unit="m",
                product=False, grid=None):
        transform = dict(s=1, R=[[1, 0, 0], [0, 1, 0], [0, 0, 1]], t=[0, 0, 0], input_frame="g", output_frame="g")
        descriptor = dict(frame="g", unit=unit, to_evaluation=transform)
        source = dict(descriptor, path=candidate + ".ply")
        target = dict(descriptor, path=reference + ".ply")
        sampling = dict(count=4, seed=seed)
        if product:
            geometry = dict(kind="depth_point_cloud", surface_semantics="appearance_proxy_not_material_boundary",
                            frame="g", unit=unit, path=source["path"], point_count=4,
                            sha256=hashlib.sha256((self.root / source["path"]).read_bytes()).hexdigest())
            file = self.root / (name + "-product.json")
            file.write_text(json.dumps(dict(schema="gsw.gs_geometry/1", geometry=geometry)), encoding="utf-8")
            source = dict(manifest_path=file.name, to_evaluation=transform)
        if grid:
            sampling["reference_grid_shape"] = grid
            target = dict(descriptor, kind="plane_patch", origin=[0, 0, 0], axis_u=[1, 0, 0],
                          axis_v=[0, 1, 0], range_u=[0, 1], range_v=[0, 1])
        target["provenance"] = dict(role="independent_reference", source="synthetic")
        request = dict(schema="gsw.geometry_evaluation_request/1", candidate=source, reference=target,
                       evaluation_frame=dict(id="g", unit=unit), coverage_threshold=threshold, sampling=sampling,
                       roi=dict(frame="g", unit=unit, min=[0, 0, -1], max=[limit, 1, 1]))
        return Path(evaluate_geometry(request, self.root / name, self.root)["reportPath"])

    def run_cli(self, paths, output, code):
        args = [sys.executable, "-B", str(Path(__file__).with_name("compare_geometry_reports.py"))]
        for label, path in paths:
            args.extend(["--report", label, str(path)])
        result = subprocess.run([*args, "--output", str(output)], input=b"", capture_output=True, timeout=15)
        self.assertEqual(result.returncode, code, result.stderr)

    def test_three_reports_without_inputs_or_npz_no_winner_no_overwrite(self):
        reports = [("A", self.a), ("B", self.measure("second", "B")), ("C", self.measure("third", "C"))]
        for path in list(self.root.glob("*.ply")) + list(self.root.glob("*/distances.npz")):
            path.rename(path.with_suffix(".away"))
        saved = [path.read_bytes() for _, path in reports]
        output = self.root / "review.json"
        self.run_cli(reports, output, 0)
        result = json.loads(output.read_bytes())
        self.assertEqual(result["status"], "comparable")
        self.assertFalse(result["paired_queries_verified"] or result["source_files_verified"])
        self.assertNotIn("winner", result)
        self.assertEqual([r["report_sha256"] for r in result["reports"]], [hashlib.sha256(s).hexdigest() for s in saved])
        a, b, c = [r["measurements"] for r in result["reports"]]
        self.assertEqual([x["completeness"]["covered"] for x in [a, b, c]], [4, 0, 3])
        self.assertEqual(b["completeness"]["finite_above_threshold"], 4)
        self.assertEqual(b["completeness"]["missing"], 0)
        self.assertEqual(c["candidate_to_reference"]["rmse"], 0.)
        self.assertEqual(c["reference_to_candidate"]["rmse"], .5)
        self.assertEqual(c["completeness"]["denominator"], 4)
        self.run_cli(reports, self.a, 2)
        self.assertEqual(saved, [path.read_bytes() for _, path in reports])

    def test_wrong_reference_threshold_seed_units_roi_and_old_reports(self):
        def check(path, field=None):
            result = compare([("A", self.a), ("different", path)])
            self.assertEqual(result["status"], "not_comparable" if field else "unknown")
            self.assertTrue(all("measurements" not in row for row in result["reports"]))
            if field:
                self.assertIn(field, result["mismatches"])
        check(self.measure("ref2", reference="other"), "reference")
        check(self.measure("loose", "B", threshold=.25), "threshold")
        check(self.measure("region", limit=.5), "roi")
        check(self.measure("new_seed", seed=4), "sampling")
        check(self.measure("unit", unit="cm"), "evaluation_frame")
        check(self.measure("unknown", unit="unknown"))
        check(self.measure("no_points", "empty"))
        old = self.root / "old.json"
        edited = json.loads(self.a.read_bytes())
        direction = edited["candidate_to_reference"]
        direction["definition"] = ("nearest_point_euclidean_scipy" if direction["definition"].endswith("numpy")
                                   else "nearest_point_euclidean_numpy")
        old.write_text(json.dumps(edited), encoding="utf-8")
        check(old, "candidate_to_reference")
        for section, key, value in (("reference", "sha256", None), ("sampling", "seed", None),
                                    ("completeness", "reference_sample_count", 3), ("completeness", "threshold", .25),
                                    ("candidate_to_reference", "definition", "other")):
            edited = json.loads(self.a.read_bytes())
            if value is None:
                del edited[section][key]
            else:
                edited[section][key] = value
            old.write_text(json.dumps(edited), encoding="utf-8")
            check(old)
        self.run_cli([("A", self.a), ("legacy", old)], self.root / "blocked.json", 3)
        self.run_cli([("A", self.a), ("loose", self.root / "loose" / "report.json")], self.root / "conflict.json", 4)
        old.write_text('{"schema":1,"schema":2}', encoding="utf-8")
        self.run_cli([("A", self.a), ("duplicate", old)], self.root / "invalid.json", 2)
        self.assertFalse((self.root / "invalid.json").exists())

    def test_product_identity_grid_and_missing_are_distinct(self):
        a = self.measure("product", product=True, grid=[2, 2])
        b = self.measure("cloud", "B", grid=[2, 2])
        result = compare([("product", a), ("cloud", b)])
        self.assertEqual(result["status"], "comparable")
        self.assertIn("manifest_sha256", result["reports"][0]["candidate"])
        other = self.measure("other_grid", grid=[1, 4])
        self.assertIn("sampling", compare([("a", a), ("other", other)])["mismatches"])
        # A synthetic summary edge case, separate from the actual producer runs above.
        row = json.loads(b.read_bytes())
        stats = row["reference_to_candidate"]["statistics"]
        stats.update(finite_count=3, missing_or_nonfinite_count=1)
        edited = self.root / "partial.json"
        edited.write_text(json.dumps(row), encoding="utf-8")
        result = compare([("A", a), ("partial", edited)])
        coverage = result["reports"][1]["measurements"]["completeness"]
        self.assertEqual((coverage["missing"], coverage["finite_above_threshold"]), (1, 3))
        stats.update(finite_count=0, missing_or_nonfinite_count=4, rmse=None)
        edited.write_text(json.dumps(row), encoding="utf-8")
        self.assertEqual(compare([("A", a), ("none", edited)])["status"], "unknown")


if __name__ == "__main__":
    unittest.main()
