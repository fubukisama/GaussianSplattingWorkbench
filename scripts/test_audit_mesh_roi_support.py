# SPDX-License-Identifier: MIT
"""Bounded integration checks. Only synthetic files in a temporary directory."""
from fractions import Fraction
import io
import json
import math
from pathlib import Path
import struct
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from scripts import audit_mesh_roi_support as mesh
from scripts.test_audit_geometry_roi_support import AUDIT, FIX, ROOT, RUN, call, sha

TOOL = ROOT / "scripts/audit_mesh_roi_support.py"
WORKER = ROOT / "native/worker/geometry_evaluation.py"
FLAT = [(.25, .25, 0.), (.75, .25, 0.), (.25, .75, 0.)]


def vertical(x):
    return [(x, .25, -.25), (x, .875, -.25), (x, .5, .5)]


def triangles(folder, name, faces, rotate, binary=False):
    desc = FIX["fixture"](folder, name, [v for face in faces for v in face], rotate)
    path = folder / desc["path"]
    header, body = path.read_text(encoding="ascii").split("end_header\n")
    header += f"element face {len(faces)}\nproperty list uchar int vertex_indices\nend_header\n"
    if binary:
        header = header.replace("format ascii", "format binary_little_endian")
        rows = b"".join(struct.pack("<ddd", *map(float, line.split())) for line in body.splitlines())
        indices = b"".join(struct.pack("<Biii", 3, i, i+1, i+2) for i in range(0, 3*len(faces), 3))
        path.write_bytes(header.encode("ascii") + rows + indices)
    else:
        indices = "".join(f"3 {i} {i+1} {i+2}\n" for i in range(0, 3*len(faces), 3))
        path.write_text(header + body + indices, encoding="ascii")
    desc.update(kind="mesh", sha256=sha(path))
    return desc


class MeshSupportTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name) / "移動 geometry"
        self.records = self.root / "records.json"
        self.report = self.root / "out/report.json"
        self.archive = self.root / "out/distances.npz"

    def make(self, *, faces=None, probes=None, reverse=False, other=None, binary=False, indexed=False,
             count=32, box=FIX["BOX"], point_pair=False, invalid=False):
        src = self.root.parent / "before"
        src.mkdir()
        if point_pair:
            a = FIX["fixture"](src, "a", FIX["A"], True)
        elif faces is None:
            a = FIX["fixture"](src, "a", FIX["FACE"], True)
        else:
            a = triangles(src, "a", faces, True, binary)
        b = (triangles(src, "b", other, False) if other else
             FIX["fixture"](src, "b", FIX["Q"] if probes is None else probes, False))
        if reverse:
            a, b = b, a
        self.a, self.b = self.root / a["path"], self.root / b["path"]
        b["provenance"] = dict(role="independent_reference", source="analytic fixture")
        request = dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="site", unit="m"),
                       candidate=a, reference=b, sampling=dict(count=count, seed=17), coverage_threshold=3/16,
                       roi=dict(frame="site", unit="m", min=box[0], max=box[1]) if box else None)
        config = src / "request.json"
        config.write_text(json.dumps(request), encoding="utf-8")
        args = ["--config", config, "--output-directory", src / "out"]
        if indexed:
            args += ["--mesh-search", "bvh"]
        if invalid:
            before = {p: sha(p) for p in src.iterdir()}
            self.assertEqual(call(WORKER, *args, code=2)["code"], "geometry_degenerate_triangle")
            self.assertEqual(before, {p: sha(p) for p in src.iterdir()})
            return
        record = call(RUN, "synthetic", *args)
        (src / "records.json").write_text(json.dumps(record), encoding="utf-8")
        src.rename(self.root)

    def check(self, reason=None, *, pin=None, tool=TOOL, cancel=False):
        def snapshot():
            return {p: sha(p) if p.is_file() else None for p in self.root.parent.rglob("*")}

        previous = snapshot()
        result = call(tool, "--evaluator-records", self.records, "--label", "synthetic",
                      "--records-sha256", pin or sha(self.records), "--report", self.report,
                      "--distances", self.archive, "--candidate", self.a, "--reference", self.b,
                      code=130 if cancel else 2 if reason else 0, stdin=b"cancel\n" if cancel else b"")
        self.assertEqual(previous, snapshot())
        self.assertNotIn(str(self.root), json.dumps(result, ensure_ascii=False))
        if reason:
            self.assertEqual(result, dict(status="unknown", reason=reason))
            return
        self.assertTrue(result["archive_bytes_match"])
        self.assertEqual(result["target_scope"], "full_finite_triangles")
        self.assertEqual(result["distances_sha256"], sha(self.archive))
        self.assertEqual(result["report_sha256"], sha(self.report))
        self.assertFalse(result["external_provenance_verified"])
        with np.load(self.archive, allow_pickle=False) as data:  # Only our worker-produced fixture
            for role, target in (("candidate", "reference"), ("reference", "candidate")):
                direction = result["directions"][role+"_to_"+target]
                samples = data[role+"_distances"]
                mask = data["reference_covered"] if role == "reference" else (samples <= 3/16)
                self.assertEqual(direction["query_count"], len(samples))
                self.assertEqual(direction["threshold_hit_by_archive_row"], mask.tolist())
                self.assertEqual(direction["threshold_hit_count"], int(mask.sum()))
                if direction["status"] == "mesh_target_audited":
                    self.assertEqual(sum(direction["support"].values()), len(samples))
                    self.assertEqual(sum(direction["within_threshold"].values()), int(mask.sum()))
                else:
                    self.assertEqual(direction["status"], "point_target_not_audited")
                    self.assertNotIn("support", direction)
        return result

    def test_exact_face_projection_and_finite_edge(self):
        face = mesh.Triangle(*map(mesh.exact, FIX["FACE"]))
        d2, point, feature = face.nearest(mesh.exact(FIX["Q"][0]))
        self.assertEqual((d2, point, feature), (Fraction(1, 32), (1.125, 0, 1.125), "face"))
        d2, point, feature = face.nearest(mesh.exact((1, 1, 1)))
        self.assertEqual((d2, point, feature), (Fraction(49, 132),
                         (Fraction(26, 33), Fraction(31, 66), Fraction(26, 33)), "edge"))

    def verify_oblique(self, reverse, indexed):
        self.make(reverse=reverse, indexed=indexed)
        result = self.check()
        toward = "candidate_to_reference" if reverse else "reference_to_candidate"
        reverse_key = "reference_to_candidate" if reverse else "candidate_to_reference"
        direction = result["directions"][toward]
        self.assertEqual(direction["by_archive_row"], ["outside_only"]*3 + ["inside_only"]*2)
        self.assertEqual(direction["feature_by_archive_row"], ["face"]*4 + ["edge"])
        self.assertEqual(direction["threshold_hit_by_archive_row"], [True]*4 + [False])
        self.assertEqual(direction["within_threshold"]["outside_only"], 3)
        other = result["directions"][reverse_key]
        self.assertEqual((other["query_count"], other["threshold_hit_count"]), (15, 1) if reverse else (8, 0))
        data = json.loads(self.report.read_bytes())
        self.assertEqual(data[toward]["definition"].endswith("_bvh_v1"), indexed)
        with np.load(self.archive, allow_pickle=False) as saved:
            samples = saved[("candidate" if reverse else "reference")+"_distances"]
            np.testing.assert_allclose(samples, [.25/math.sqrt(2), .25/math.sqrt(2),
                                      (1.25-127/128)/math.sqrt(2), 0, 3.5/math.sqrt(33)], atol=2e-15, rtol=0.)

    def test_oblique_mesh_candidate(self):
        self.verify_oblique(False, False)
        self.check("direct_c2c_ply_only", tool=AUDIT)

    def test_oblique_mesh_reference(self):
        self.verify_oblique(True, False)

    def test_oblique_bvh(self):
        self.verify_oblique(False, True)

    def test_oblique_bvh_reverse(self):
        self.verify_oblique(True, True)

    def test_edge_vertex_and_exact_threshold_binary(self):
        self.make(faces=[FLAT], binary=True, probes=[(.125,.125,0), (.5,.125,0), (.5,.5,3/16)])
        d = self.check()["directions"]["reference_to_candidate"]
        self.assertEqual(d["feature_by_archive_row"], ["vertex", "edge", "edge"])
        self.assertEqual(d["by_archive_row"], ["inside_only"]*3)
        self.assertEqual(d["threshold_hit_count"], 3)

    def test_bvh_tie_across_faces(self):
        self.make(faces=[vertical(-.125)] + [vertical(x) for x in range(3, 13)] + [vertical(.125)],
                  probes=[(0, .5, 0)], indexed=True)
        d = self.check()["directions"]["reference_to_candidate"]
        self.assertEqual((d["triangle_count"], d["pairs"]), (12, 12))
        self.assertEqual(d["within_threshold"]["tied_or_ambiguous"], 1)
        self.assertEqual(d["reason_by_archive_row"], ["multiple_faces"])

    def test_near_tie_reversed_order(self):
        self.make(faces=[vertical(.125), vertical(-.125-1e-15)], probes=[(0, .5, 0)])
        d = self.check()["directions"]["reference_to_candidate"]
        self.assertEqual(d["by_archive_row"], ["tied_or_ambiguous"])

    def test_exact_boundary(self):
        self.make(faces=[vertical(0)], probes=[(0,.5,0), (.125,.5,0)])
        d = self.check()["directions"]["reference_to_candidate"]
        self.assertEqual(d["reason_by_archive_row"], ["on_or_near_boundary"]*2)
        self.assertEqual(d["within_threshold"]["tied_or_ambiguous"], 2)

    def test_near_boundary(self):
        self.make(faces=[vertical(1e-15)], probes=[(.125,.5,0)])
        d = self.check()["directions"]["reference_to_candidate"]
        self.assertEqual(d["reason_by_archive_row"], ["on_or_near_boundary"])

    def test_both_directions_mesh(self):
        self.make(faces=[FLAT], other=[[(x,y,.125) for x,y,z in FLAT]], count=16)
        for d in self.check()["directions"].values():
            self.assertEqual(d["pairs"], 16)
            self.assertEqual(d["within_threshold"]["inside_only"], 16)

    def test_empty_roi(self):
        self.make(box=FIX["EMPTY"])
        result = self.check()
        self.assertEqual(result["report_status"], "no_reference_samples_in_roi")
        self.assertEqual(result["directions"]["reference_to_candidate"]["by_archive_row"], [])

    def test_no_box(self):
        self.make(box=None)
        self.check("closed_roi_required")

    def test_pair_limit(self):
        self.make(faces=[FLAT]*257, probes=[(.375,.375,0)]*64, count=64)
        self.check("mesh_pair_limit")

    def test_point_pair_requires_other_tool(self):
        self.make(point_pair=True)
        self.check("mesh_target_required")

    def test_production_rejects_exact_degeneracy(self):
        self.make(faces=[[(0,0,0), (.25,.25,0), (.5,.5,0)]], invalid=True)

    def test_too_thin_for_independent_audit(self):
        self.make(faces=[[FLAT[0], FLAT[1], (.5,.25+2**-35,0)]])
        self.check("triangle_precision_limit")

    def test_cancel_and_retry(self):
        self.make()
        self.check("geometry_evaluation_cancelled", cancel=True)
        self.check()

    def test_stale_pins_and_bytes(self):
        self.make()
        self.check("record_hash_mismatch", pin="0"*64)
        for path, reason in ((self.report, "report_or_declaration_mismatch"),
                             (self.archive, "archive_hash_mismatch"),
                             (self.a, "candidate_hash_mismatch"), (self.b, "reference_hash_mismatch")):
            saved = path.read_bytes()
            path.write_bytes(saved+b" ")
            self.check(reason)
            path.write_bytes(saved)
        record = json.loads(self.records.read_bytes())
        record["synthetic"]["source_sha256"] = "0"*64
        self.records.write_text(json.dumps(record), encoding="utf-8")
        self.check("evaluator_source_mismatch")

    def test_rebound_roi_transform_and_archive(self):
        self.make()
        original = self.report.read_bytes()

        def repin(obj):
            self.report.write_text(json.dumps(obj), encoding="utf-8")
            record = json.loads(self.records.read_bytes())
            record["synthetic"]["report_sha256"] = sha(self.report)
            self.records.write_text(json.dumps(record), encoding="utf-8")

        report = json.loads(original)
        report["roi"]["bounds"]["max"][0] += 1
        repin(report)
        self.check("roi_mismatch")
        report = json.loads(original)
        report["request"]["candidate"]["to_evaluation"]["t"][0] += 1
        repin(report)
        self.check("candidate_identity_mismatch")
        report = json.loads(original)
        raw = self.archive.read_bytes()
        for key in ("reference_points", "reference_distances", "reference_covered"):
            with np.load(io.BytesIO(raw), allow_pickle=False) as saved:
                data = dict(saved)
            a = data[key]
            a.flat[0] = not a.flat[0] if a.dtype == bool else a.flat[0]+.125
            np.savez(self.archive, **data)
            report["artifacts"]["distances"]["sha256"] = sha(self.archive)
            repin(report)
            self.check("archive_replay_mismatch")


if __name__ == "__main__":
    unittest.main()
