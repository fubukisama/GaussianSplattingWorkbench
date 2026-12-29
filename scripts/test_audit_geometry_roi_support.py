# SPDX-License-Identifier: MIT
"""Offline CLI checks with the small RC157 analytic PLY fixtures."""
import hashlib
import io
import json
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile
import unittest

import numpy as np


ROOT = Path(__file__).resolve().parents[1]
FIX = runpy.run_path(str(ROOT / "docs/validation/rc157-geometry-roi-2026-12-29.py"))
AUDIT = ROOT / "scripts/audit_geometry_roi_support.py"
RUN = ROOT / "scripts/run_geometry_with_record.py"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def call(script, *args, stdin=b"", code=0):
    p = subprocess.run([sys.executable, "-B", script, *args], input=stdin, capture_output=True, timeout=30)
    if p.returncode != code:
        raise AssertionError((p.returncode, p.stdout[:600], p.stderr[:300]))
    return json.loads(p.stdout)


class SupportTest(unittest.TestCase):
    def setUp(self):
        shelf = tempfile.TemporaryDirectory()
        self.addCleanup(shelf.cleanup)
        self.base = Path(shelf.name)
        self.root = self.base / "moved cloud 复核"
        self.records = self.root / "declaration.json"
        self.report = self.root / "out/report.json"
        self.npz = self.root / "out/distances.npz"

    def make(self, left=FIX["A"], right=FIX["B"], roi=FIX["BOX"], count=32, binary=False, wide=False):
        folder = self.base / "original"
        folder.mkdir()
        a = FIX["fixture"](folder, "a", left, True)
        b = FIX["fixture"](folder, "b", right, False)
        if binary or wide:
            for source, order, endian in ((a, "<", "little"), (b, ">", "big")):
                path = folder/source["path"]
                head, rows = path.read_text(encoding="ascii").split("end_header\n")
                columns = 30 if wide else 0
                head = head.replace("format ascii", "format binary_"+endian+"_endian")
                head += "".join(f"property uchar extra_{i}\n" for i in range(columns))
                data = b"".join(struct.pack(order+"ddd", *map(float, row.split())) + bytes(columns)
                                for row in rows.splitlines())
                path.write_bytes((head+"end_header\n").encode("ascii") + data)
                source["sha256"] = sha(path)
        b["provenance"] = dict(role="independent_reference", source="analytic fixture")
        req = dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="site", unit="m"),
                   candidate=a, reference=b, sampling=dict(count=count, seed=17), coverage_threshold=3/16,
                   roi=dict(frame="site", unit="m", min=roi[0], max=roi[1]) if roi else None)
        config = folder / "request.json"
        config.write_text(json.dumps(req), encoding="utf-8")
        record = call(RUN, "test", "--config", config, "--output-directory", folder / "out")
        (folder / "declaration.json").write_text(json.dumps(record), encoding="utf-8")
        folder.rename(self.root)
        self.assertFalse(folder.exists())

    def run_audit(self, code=0, stdin=b"", pin=None, reason=None):
        def snapshot():
            return {p: sha(p) for p in self.base.rglob("*") if p.is_file()}

        previous = snapshot()
        result = call(AUDIT, "--evaluator-records", self.records, "--label", "test",
                      "--records-sha256", pin or sha(self.records), "--report", self.report,
                      "--distances", self.npz, "--candidate", self.root / "a.ply",
                      "--reference", self.root / "b.ply", code=code, stdin=stdin)
        self.assertEqual(previous, snapshot())
        self.assertNotIn(str(self.base), json.dumps(result, ensure_ascii=False))
        if code:
            self.assertEqual(result, dict(status="unknown", reason=reason))
            return
        self.assertTrue(result["archive_bytes_match"])
        self.assertEqual(result["status"], "audited")
        self.assertFalse(result["external_provenance_verified"])
        self.assertEqual(result["report_sha256"], sha(self.report))
        self.assertEqual(result["distances_sha256"], sha(self.npz))
        for row in result["directions"].values():
            self.assertEqual(len(row["by_archive_row"]), row["query_count"])
            self.assertEqual(sum(row["support"].values()), row["query_count"])
        return result

    def test_transformed_clouds_full_targets_and_boundary_hits(self):
        self.make()
        rows = self.run_audit()["directions"]
        a, b = rows["candidate_to_reference"], rows["reference_to_candidate"]
        self.assertEqual(a["by_archive_row"], ["inside_only", "outside_only", "outside_only"])
        self.assertEqual(a["within_threshold"], dict(inside_only=1, outside_only=1, tied_or_ambiguous=0, unknown=0))
        self.assertEqual(b["by_archive_row"], ["outside_only"]*3 + ["inside_only"]*2)
        self.assertEqual(b["within_threshold"], b["support"])

    def test_zero_candidate_queries_with_two_exterior_hits(self):
        self.make(roi=FIX["SLIVER"])
        result = self.run_audit()
        self.assertEqual(result["report_status"], "no_reconstruction_samples_in_roi")
        self.assertEqual(result["directions"]["candidate_to_reference"]["query_count"], 0)
        b = result["directions"]["reference_to_candidate"]
        self.assertEqual((b["query_count"], b["within_threshold"]["outside_only"]), (2, 2))

    def test_exact_cross_tie_and_duplicated_boundary_rows(self):
        self.make([(-.125,.25,0), (.125,.25,0), (1,.75,0), (1,.75,0)], [(0,.25,0), (1,.75,0)])
        rows = self.run_audit()["directions"]
        self.assertEqual(rows["reference_to_candidate"]["by_archive_row"], ["tied_or_ambiguous", "inside_only"])
        self.assertEqual(rows["reference_to_candidate"]["within_threshold"]["tied_or_ambiguous"], 1)
        self.assertEqual(rows["candidate_to_reference"]["query_count"], 3)

    def test_near_tie_after_conversion(self):
        self.make([(.125,.25,0), (-.125-5e-16,.25,0)], [(0,.25,0)])
        result = self.run_audit()
        self.assertEqual(result["directions"]["reference_to_candidate"]["by_archive_row"], ["tied_or_ambiguous"])

    def test_empty_roi(self):
        self.make(roi=FIX["EMPTY"])
        result = self.run_audit()
        self.assertEqual(result["report_status"], "no_reference_samples_in_roi")
        for row in result["directions"].values():
            self.assertEqual(row["query_count"], 0)

    def test_empty_target_keeps_unknown_denominator(self):
        self.make(left=[])
        result = self.run_audit()
        self.assertEqual(result["report_status"], "no_reconstruction")
        row = result["directions"]["reference_to_candidate"]
        self.assertEqual((row["query_count"], row["support"]["unknown"]), (5, 5))
        self.assertEqual(sum(row["within_threshold"].values()), 0)

    def test_sampling_rows_are_not_the_search_geometry(self):
        self.make(count=2)
        rows = self.run_audit()["directions"]
        with np.load(self.npz, allow_pickle=False) as arrays:
            for role, target in (("candidate","reference"), ("reference","candidate")):
                pts = FIX["A" if target == "candidate" else "B"]
                expected = []
                for q in arrays[role+"_points"]:
                    nearest = min(pts, key=lambda p: sum((x-y)**2 for x, y in zip(p,q)))
                    expected.append("inside_only" if FIX["inside"](nearest, FIX["BOX"]) else "outside_only")
                self.assertEqual(rows[role+"_to_"+target]["by_archive_row"], expected)

    def test_explicit_cancellation_and_retry(self):
        self.make()
        self.run_audit(130, b"cancel\n", reason="geometry_evaluation_cancelled")
        self.run_audit()

    def test_mesh_refused(self):
        self.make(left=FIX["FACE"], right=FIX["Q"])
        self.run_audit(2, reason="direct_c2c_ply_only")

    def test_mixed_binary_endianness(self):
        self.make(binary=True)
        result = self.run_audit()
        row = result["directions"]["reference_to_candidate"]
        self.assertEqual(row["by_archive_row"], ["outside_only"]*3 + ["inside_only"]*2)

    def test_valid_wide_ply_outside_audit_limit(self):
        self.make(wide=True)
        self.run_audit(2, reason="ply_layout_limit")

    def test_missing_source_or_archive_digest(self):
        self.make()
        initial = self.report.read_bytes()
        for key in ("candidate", "reference"):
            report = json.loads(initial)
            del report[key]["sha256"]
            self.repin(report)
            self.run_audit(2, reason="geometry_replay_identity_unknown")
        report = json.loads(initial)
        del report["artifacts"]["distances"]["sha256"]
        self.repin(report)
        self.run_audit(2, reason="invalid_or_incomplete_evidence")

    def test_no_box_refused(self):
        self.make(roi=None)
        self.run_audit(2, reason="closed_roi_required")

    def test_missing_and_stale_pins(self):
        self.make()
        self.run_audit(2, pin="0"*64, reason="record_hash_mismatch")
        for path, reason in ((self.report, "report_or_declaration_mismatch"),
                             (self.npz, "archive_hash_mismatch"),
                             (self.root/"a.ply", "candidate_hash_mismatch"),
                             (self.root/"b.ply", "reference_hash_mismatch")):
            data = path.read_bytes()
            path.write_bytes(data + b" ")
            self.run_audit(2, reason=reason)
            path.write_bytes(data)
        pin = sha(self.records)
        for path, reason in ((self.report, "report_missing_or_too_large"), (self.npz, "archive_missing_or_too_large"),
                             (self.root/"a.ply", "candidate_ply_required"), (self.root/"b.ply", "reference_ply_required"),
                             (self.records, "evaluator_record_missing")):
            absent = self.root/"aside"
            path.rename(absent)
            self.run_audit(2, pin=pin, reason=reason)
            absent.rename(path)
        self.run_audit()

    def test_incomplete_or_different_evaluator(self):
        self.make()
        original = self.records.read_bytes()
        for key, value, reason in (("source_sha256", None, "report_or_declaration_mismatch"),
                                   ("source_sha256", "0"*64, "evaluator_source_mismatch"),
                                   ("environment", "different", "evaluator_environment_mismatch")):
            obj = json.loads(original)
            obj["test"][key] = value
            self.records.write_text(json.dumps(obj), encoding="utf-8")
            self.run_audit(2, reason=reason)

    def repin(self, report):
        self.report.write_text(json.dumps(report), encoding="utf-8")
        record = json.loads(self.records.read_bytes())
        record["test"]["report_sha256"] = sha(self.report)
        self.records.write_text(json.dumps(record), encoding="utf-8")

    def test_rebound_wrong_transform_roi_and_totals(self):
        self.make()
        original = self.report.read_bytes()
        report = json.loads(original)
        report["request"]["candidate"]["to_evaluation"]["t"][0] += 1
        self.repin(report)
        self.run_audit(2, reason="candidate_identity_mismatch")
        report = json.loads(original)
        report["roi"]["bounds"]["max"][0] += 1
        self.repin(report)
        self.run_audit(2, reason="roi_mismatch")
        report = json.loads(original)
        report["completeness"]["covered_count"] -= 1
        self.repin(report)
        self.run_audit(2, reason="coverage_mismatch")

    def test_rebound_npz_query_distance_and_hit_bit(self):
        self.make()
        original = self.npz.read_bytes()
        for name in ("candidate_points", "reference_distances", "reference_covered"):
            with np.load(io.BytesIO(original), allow_pickle=False) as arrays:
                data = dict(arrays)
            a = data[name]
            a.flat[0] = not a.flat[0] if a.dtype == bool else a.flat[0]+.125
            np.savez(self.npz, **data)
            report = json.loads(self.report.read_bytes())
            report["artifacts"]["distances"]["sha256"] = sha(self.npz)
            self.repin(report)
            self.run_audit(2, reason="archive_replay_mismatch")


if __name__ == "__main__":
    unittest.main()
