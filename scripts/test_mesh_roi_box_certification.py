# SPDX-License-Identifier: MIT
"""CLI parity, analytic bounds and fail-closed budgets for opt-in mesh support checks."""
from fractions import Fraction
import io
import json
import math
from pathlib import Path
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from scripts import audit_mesh_roi_support as mesh
from scripts import test_audit_mesh_roi_support as fixtures


def grid(n, queries):
    return dict(faces=[fixtures.vertical(i/n) for i in range(n)],
                probes=[((i+.125)/n, .5, 0) for i in range(queries)], count=queries, indexed=True)


class BoxChecks(unittest.TestCase):
    def make(self, **kwargs):
        t = fixtures.MeshSupportTest()
        t.setUp()
        self.addCleanup(t.doCleanups)
        t.make(**kwargs)
        return t

    def run_boxes(self, t, *, reason=None, cancel=False):
        def snapshot():
            return {p: fixtures.sha(p) if p.is_file() else None for p in t.root.parent.rglob("*")}

        before = snapshot()
        output = fixtures.call(fixtures.TOOL, "--certify-boxes", "--evaluator-records", t.records,
                               "--records-sha256", fixtures.sha(t.records), "--label", "synthetic",
                               "--report", t.report, "--distances", t.archive,
                               "--candidate", t.a, "--reference", t.b,
                               code=130 if cancel else 2 if reason else 0, stdin=b"cancel\n" if cancel else b"")
        self.assertEqual(snapshot(), before)
        if reason:
            self.assertEqual(output, dict(status="unknown", reason=reason))
        return output

    def compare(self, t):
        baseline = t.check()
        current = self.run_boxes(t)
        work = current.pop("box_work")
        self.assertEqual(current, baseline)
        self.assertEqual(work["full_pairs"], work["exact_projections"] + work["excluded_projections"])
        self.assertEqual(work["full_pairs"], sum(d.get("pairs", 0) for d in current["directions"].values()))
        return current["directions"]["reference_to_candidate"], work

    def test_original_oblique(self):
        for reverse in (False, True):
            with self.subTest(reverse=reverse):
                self.compare(self.make(reverse=reverse, indexed=reverse))

    def test_distant_faces(self):
        row, work = self.compare(self.make(**grid(64, 32)))
        self.assertEqual(work["exact_projections"], 32)
        self.assertEqual(row["support"]["inside_only"], 31)
        self.assertEqual(row["reason_by_archive_row"][0], "on_or_near_boundary")

    def test_cross_roi_and_reordered_near_ties(self):
        for delta in (0, 1e-15):
            pair = [fixtures.vertical(-.125-delta), fixtures.vertical(.125)]
            for first, last in (pair, pair[::-1]):
                faces = [first] + [fixtures.vertical(i) for i in range(2, 13)] + [last]
                row, work = self.compare(self.make(faces=faces, probes=[(0, .5, 0)], indexed=True))
                self.assertEqual(row["reason_by_archive_row"], ["multiple_faces"])
                self.assertEqual(work["exact_projections"], 2)

    def test_vertex_and_edge_tie(self):
        faces = [[(.25,.375,0), (.75,.375,0), (.5,.125,0)],
                 [(.5,.625,0), (.25,.875,0), (.75,.875,0)]]
        features = [mesh.Triangle(*map(mesh.exact, face)).nearest(mesh.exact((.5,.5,0))) for face in faces]
        self.assertEqual([(d2, f) for d2, _, f in features], [(1/64, "edge"), (1/64, "vertex")])
        row, _ = self.compare(self.make(faces=faces+[fixtures.vertical(9)], probes=[(.5,.5,0)], binary=True))
        self.assertEqual(row["reason_by_archive_row"], ["multiple_faces"])

    def test_large_signed_site_coordinates(self):
        for origin in (2**32, -2**32):
            box = ([origin,0,-1], [origin+1,1,2])
            faces = [fixtures.vertical(origin+x) for x in (-.125,.125,.5,2,3)]
            probes = [(origin+x,.5,0) for x in (0,.125,.625)]
            row, _ = self.compare(self.make(faces=faces, probes=probes, box=box))
            self.assertEqual(row["by_archive_row"], ["tied_or_ambiguous", "inside_only", "inside_only"])

    def test_near_boundary_and_overlap(self):
        t = self.make(faces=[fixtures.vertical(1e-15), fixtures.vertical(8)], probes=[(.125,.5,0)])
        row, _ = self.compare(t)
        self.assertEqual(row["reason_by_archive_row"], ["on_or_near_boundary"])
        row, work = self.compare(self.make(faces=[fixtures.FLAT]*10, probes=[(.375,.375,0)]))
        self.assertEqual(work["excluded_projections"], 0)
        self.assertEqual(row["reason_by_archive_row"], ["multiple_faces"])

    def test_mesh_both_directions(self):
        t = self.make(faces=[fixtures.FLAT], other=[[(x,y,.125) for x,y,z in fixtures.FLAT]], count=16)
        _, work = self.compare(t)
        self.assertEqual(work["exact_projections"], 32)

    def test_empty_query_set(self):
        _, work = self.compare(self.make(box=fixtures.FIX["EMPTY"]))
        self.assertEqual(work["full_pairs"], 0)

    def test_boundary_of_extended_budget(self):
        t = self.make(**grid(1024, 512))
        t.check("mesh_pair_limit")
        result = self.run_boxes(t)
        self.assertEqual(result["box_work"], dict(full_pairs=524288, exact_projections=512,
                                                   excluded_projections=523776))
        r = result["directions"]["reference_to_candidate"]
        self.assertEqual(r["by_archive_row"], ["tied_or_ambiguous"] + ["inside_only"]*511)
        self.assertEqual(r["feature_by_archive_row"], ["face"]*512)
        self.assertEqual(r["threshold_hit_by_archive_row"], [True]*512)
        with np.load(t.archive, allow_pickle=False) as data:
            np.testing.assert_array_equal(data["reference_distances"], np.full(512, 1/8192))
            np.testing.assert_array_equal(data["reference_covered"], np.ones(512, dtype=bool))

    def test_both_limits_are_hard(self):
        self.run_boxes(self.make(**grid(1025, 512)), reason="mesh_box_pair_limit")
        # Each direction alone fits the old exact projection cap. Their sum does not.
        shifted = [(x,y,.125) for x,y,z in fixtures.FLAT]
        t = self.make(faces=[fixtures.FLAT]*129, other=[shifted]*129, count=64)
        self.run_boxes(t, reason="mesh_projection_limit")

    def test_thin_and_extreme_refused(self):
        thin = [fixtures.FLAT[0], fixtures.FLAT[1], (.5,.25+2**-35,0)]
        for face, reason in ((thin, "triangle_precision_limit"), (fixtures.vertical(2e60), "coordinate_precision_limit")):
            t = self.make(faces=[face, fixtures.FLAT], probes=[(.375,.375,0)])
            t.check(reason)
            self.run_boxes(t, reason=reason)

    def test_cancel_retry_and_stale_archive(self):
        t = self.make(**grid(16, 8))
        self.run_boxes(t, cancel=True, reason="geometry_evaluation_cancelled")
        self.compare(t)
        raw = t.archive.read_bytes()
        t.archive.write_bytes(raw+b" ")
        self.run_boxes(t, reason="archive_hash_mismatch")
        with np.load(io.BytesIO(raw), allow_pickle=False) as saved:
            arrays = dict(saved)
        arrays["reference_distances"][0] += .125
        np.savez(t.archive, **arrays)
        data = json.loads(t.report.read_bytes())
        data["artifacts"]["distances"]["sha256"] = fixtures.sha(t.archive)
        t.report.write_text(json.dumps(data), encoding="utf-8")
        record = json.loads(t.records.read_bytes())
        record["synthetic"]["report_sha256"] = fixtures.sha(t.report)
        t.records.write_text(json.dumps(record), encoding="utf-8")
        self.run_boxes(t, reason="archive_replay_mismatch")

    def test_any_seed_preserves_every_exact_and_rounded_tie(self):
        # Even a wrong floating-point winner is a valid upper bound when
        # projected exactly. Check every possible seed against both tie rules.
        for origin in (0., -2.**32, 2.**32):
            offsets = (-9., -.125, .125, .125+1e-15, .125+2**-14, 5.)
            kernel = np.array([fixtures.vertical(origin+x) for x in offsets])
            boxes = (kernel.min(axis=1), kernel.max(axis=1))
            faces = [mesh.Triangle(*map(mesh.exact, vs)) for vs in kernel]
            band = 128*math.ulp(float(abs(kernel).max()))
            gap = 2*Fraction(band)
            for y in (.25, .5, .9375):
                point = mesh.exact((origin, y, 0))
                squares = [face.nearest(point)[0] for face in faces]
                best = min(squares)
                keep = set()
                for i, value in enumerate(squares):
                    excess = value-best-gap**2
                    if (excess <= 0 or excess**2 <= 4*best*gap**2 or
                            math.sqrt(float(value)) <= math.sqrt(float(best)) + 2*band):
                        keep.add(i)
                for seed in squares:
                    self.assertTrue(keep.issubset(mesh.retained(np, boxes, point, seed, band)))


if __name__ == "__main__":
    unittest.main()
