# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Synthetic report controls. The native RC148 replay lives under docs/validation."""
from fractions import Fraction
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


TOOL = Path(__file__).resolve().with_name("check_display_precision.py")
STEPS = "float32_spacing_source_units"


def report(**fields):
    base = dict(valid=True, globalMinimum=[0, 0, 0], globalMaximum=[1, 2, 3],
                displayShift=[0, 0, 0], displayScale=1, unit="unknown", unitDeclared=False,
                scaleStatus="", validationError="", automaticDisplayShift=False, sourceUsesFloat64=True)
    base.update(fields)
    return dict(schemaVersion=1, coordinates=base, sourcePath="unavailable-original.ply",
                displayTransformFormula="local = (global + displayShift) * displayScale")


class DisplaySpacing(unittest.TestCase):
    def invoke(self, data, expect=0):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "測量 坐标.json"
            raw = data if isinstance(data, bytes) else json.dumps(data).encode()
            path.write_bytes(raw)
            before = path.stat().st_mtime_ns
            p = subprocess.run([sys.executable, "-I", "-B", str(TOOL), str(path)],
                               capture_output=True, timeout=10)
            self.assertEqual(p.returncode, expect, p.stderr)
            self.assertEqual(p.stderr, b"")
            self.assertEqual((path.read_bytes(), path.stat().st_mtime_ns), (raw, before))
            self.assertEqual(list(Path(d).iterdir()), [path])
            self.assertNotIn(b"unavailable-original", p.stdout)
            result = json.loads(p.stdout.decode("utf-8"))
            self.assertEqual(result["schema"], "gsw.display_spacing/1")
            self.assertEqual(set(result["message"]), {"zh-CN", "ja", "en"})
            self.assertEqual(result["status"], "rejected" if expect else "estimate")
            self.assertEqual(STEPS in result, not expect)
            return result

    def test_signed_bounds_and_power_of_two_rounding(self):
        # The last double below 2 rounds to 2, unlike the preceding binary32.
        data = report(globalMinimum=[-8, -1, 0],
                      globalMaximum=[2, 2 - 2.**-23, math.nextafter(2., 0.)])
        self.assertEqual(self.invoke(data)[STEPS], dict(x=2.**-20, y=2.**-23, z=2.**-22))

    def test_exact_tie_and_just_below(self):
        tie = 2 - 2.**-24
        data = report(globalMaximum=[tie, math.nextafter(tie, 0.), 16777217])
        self.assertEqual(self.invoke(data)[STEPS], dict(x=2.**-22, y=2.**-23, z=2.))

    def test_shift_then_scale_in_source_units(self):
        result = self.invoke(report(globalMinimum=[100000, -100000, 0], globalMaximum=[100001, -99998, 4],
                                    displayShift=[-100000, 100000, 0], automaticDisplayShift=True, displayScale=3))
        for axis, power in zip("xyz", (-22, -21, -20)):
            value = result[STEPS][axis]
            exact = Fraction(2.**power) / 3
            self.assertLess(math.nextafter(value, 0.), exact)
            self.assertGreaterEqual(value, exact)

    def test_flat_zero_and_subnormal(self):
        data = report(globalMaximum=[0., 2.**-149, 2.**-125])
        output = self.invoke(data)
        self.assertEqual(output[STEPS], dict(x=2.**-149, y=2.**-149, z=2.**-148))
        self.assertEqual(output["constant_axes"], ["x"])
        flat = self.invoke(report(globalMaximum=[0, 0, 0]))
        self.assertEqual(flat["constant_axes"], ["x", "y", "z"])
        self.assertEqual(set(flat[STEPS].values()), {2.**-149})

    def test_largest_finite_and_large_shift(self):
        top = (2 - 2.**-23) * 2.**127
        data = report(globalMinimum=[-top, 0, 1e120], globalMaximum=[0, 2.**100, 1e120],
                      displayShift=[0, 0, -1e120], automaticDisplayShift=True)
        self.assertEqual(self.invoke(data)[STEPS], dict(x=2.**104, y=2.**77, z=2.**-149))

    def test_source_unit_labels_never_rescale(self):
        for unit, label in [("millimetres", "mm"), ("centimetres", "cm"), ("metres", "m"), ("unknown", "u")]:
            result = self.invoke(report(unit=unit, unitDeclared=unit != "unknown"))
            self.assertEqual(result["source_unit"], label)
            self.assertEqual(result[STEPS]["x"], 2.**-23)
        arbitrary = self.invoke(report(scaleStatus="arbitrary", coordinateReferenceSystem="LOCAL"))
        custom = self.invoke(report(unitDeclared=True, metersPerCoordinate=.02, scaleStatus="source_declared"))
        self.assertEqual(custom["source_unit"], arbitrary["source_unit"])
        self.assertEqual(custom[STEPS], arbitrary[STEPS])

    def test_reject_invalid_bounds_and_scaling(self):
        for fields in (dict(valid=False), dict(globalMaximum=[]), dict(globalMinimum=[0, 3, 0]),
                       dict(displayScale=0), dict(displayScale=-1), dict(displayScale=True),
                       dict(displayShift=[0, "1", 0]), dict(globalMaximum=[0, math.inf, 0]),
                       dict(globalMaximum=[math.nan, 1, 0]), dict(globalMaximum=[0, 2.**128, 0]),
                       dict(displayScale=1e308, globalMaximum=[0, 0, 0])):
            with self.subTest(fields=fields):
                self.invoke(report(**fields), 2)

    def test_refuse_incompatible_declarations(self):
        for fields in (dict(unit="feet"), dict(unitDeclared=True), dict(unit="centimetres"),
                       dict(unit="metres", unitDeclared=True, metersPerCoordinate=.001),
                       dict(scaleStatus="arbitrary", unitDeclared=True, metersPerCoordinate=1),
                       dict(scaleStatus="future"), dict(validationError="unresolved")):
            with self.subTest(fields=fields):
                self.invoke(report(**fields), 2)
        self.invoke(dict(report(), unitConflict={"plyUnits": ["cm", "m"]}), 2)

    def test_refuse_unknown_or_ambiguous_report(self):
        for data in (dict(report(), schemaVersion=True), dict(report(), schemaVersion=2),
                     dict(report(), displayTransformFormula="other"), b"", b"{}", b"field,x,y,z,value,unit\n",
                     b'{"schemaVersion":1,' + json.dumps(report()).encode()[1:]):
            self.invoke(data, 2)

    def test_bounded_read(self):
        self.assertEqual(self.invoke(b" " * (1024 * 1024 + 1), 2)["reason"], "report_too_large")


if __name__ == "__main__":
    unittest.main()
