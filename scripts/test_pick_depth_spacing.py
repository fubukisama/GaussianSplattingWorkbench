"""Run with python3 -IB scripts/test_pick_depth_spacing.py."""
import math
from pathlib import Path
import runpy
import unittest


audit = runpy.run_path(str(Path(__file__).with_name("audit_pick_writeback.py")))
spacing = audit["spacing"]


class DepthSpacing(unittest.TestCase):
    def test_recorded_pair(self):
        saved = audit["saved_spacing"]()
        for unit, mm in (("m", 1000), ("cm", 10)):
            pick = audit["PICKS"][unit]
            observed = saved[unit]["binary32"]
            fixed = saved[unit]["unorm24"]
            self.assertAlmostEqual(observed["near"] * mm, 10, places=5)
            self.assertGreater(observed["far"] * mm, 500000)
            self.assertEqual(audit["f32"](fixed["neighbor_depths_including_center"][1]), pick["depth"])
            # Evaluate the logged projection directly, independent of the clip mapping.
            def distance(d):
                return pick["q"] / (2 * d - 1 + pick["p"])

            for result in (fixed, observed):
                lo, mid, hi = result["neighbor_depths_including_center"]
                self.assertAlmostEqual(result["toward_eye_mm"], mm * (distance(mid) - distance(lo)), places=5)
                self.assertAlmostEqual(result["away_from_eye_mm"], mm * (distance(hi) - distance(mid)), places=5)
                self.assertAlmostEqual(result["toward_eye_mm"], 59.5505, places=4)
                self.assertAlmostEqual(result["away_from_eye_mm"], 59.6215, places=4)
            self.assertAlmostEqual((pick["eye"] - observed["center_distance"]) * mm, 14.696, places=3)
        self.assertEqual(saved["m"]["binary32"]["neighbor_depths_including_center"][0],
                         audit["PICKS"]["cm"]["depth"])
        self.assertAlmostEqual(audit["audit"]()["m_minus_cm"]["y_Qt_mm"], 48.817698, places=6)

    def test_endpoints(self):
        for kind in ("orthographic", "perspective"):
            for fmt in ("unorm16", "unorm24", "unorm32", "binary32"):
                near = spacing(kind, fmt, "m", 1, 3, depth=0)
                far = spacing(kind, fmt, "m", 1, 3, depth=1)
                self.assertEqual((near["center_distance"], far["center_distance"]), (1, 3))
                self.assertIsNone(near["toward_eye_mm"])
                self.assertIsNone(far["away_from_eye_mm"])
                self.assertGreater(near["away_from_eye_mm"], 0)
                self.assertGreater(far["toward_eye_mm"], 0)
                if kind == "perspective":
                    self.assertGreater(far["toward_eye_mm"], near["away_from_eye_mm"])

    def test_binary32_bin_boundary(self):
        r = spacing("orthographic", "binary32", "mm", 1, 2, depth=0.5)
        self.assertEqual((r["toward_eye_mm"], r["away_from_eye_mm"]), (2**-25, 2**-24))
        r = spacing("perspective", "binary32", "m", 1, 3, distance=1.5)
        self.assertEqual(r["depth"], 0.5)
        self.assertEqual(r["center_distance"], 1.5)

    def test_fixed_orthographic_step(self):
        for z in (1, 30, 65536):
            r = spacing("orthographic", "unorm16", "mm", 1, 65536, distance=z)
            for key in ("toward_eye_mm", "away_from_eye_mm"):
                self.assertIn(r[key], (None, 1.0))

    def test_distance_units_and_limits(self):
        def away(n, f, z, scale=1):
            return spacing("perspective", "unorm24", {1: "m", 100: "cm"}[scale],
                           n * scale, f * scale, distance=z * scale)["away_from_eye_mm"]

        self.assertEqual(away(1, 500, 100), away(1, 500, 100, 100))
        self.assertLess(away(1, 500, 10), away(1, 500, 100))
        self.assertLess(away(1, 500, 100), away(0.1, 500, 100))
        self.assertLess(away(1, 120, 100), away(1, 500, 100))

    def test_unknowns(self):
        options = dict(projection="perspective", encoding="unorm24", unit="m", near=1, far=3, depth=0.5)
        for change in (dict(projection=None), dict(encoding=None), dict(encoding="unorm"),
                       dict(unit=None), dict(near=0), dict(far=1), dict(far=math.inf),
                       dict(depth=math.nan), dict(depth=1.1), dict(depth=None),
                       dict(distance=2), dict(depth=None, distance=4)):
            self.assertEqual(spacing(**{**options, **change})["status"], "unknown")


if __name__ == "__main__":
    unittest.main()
