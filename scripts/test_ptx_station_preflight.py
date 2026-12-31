# SPDX-License-Identifier: MIT
"""Small Cyclone examples, including the two stations in native/tests/PtxImportTests.cpp."""
from io import BytesIO
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts import ptx_station_preflight as check


POSE = b"2\n1\n10 20 30\n0 -1 0\n1 0 0\n0 0 1\n"
IDENTITY = b"1 0 0 0\n0 1 0 0\n0 0 1 0\n0 0 0 1\n"
TURN = b"0 1 0 0\n-1 0 0 0\n0 0 1 0\n10 20 30 1\n"
HEADER = POSE + IDENTITY
POINT = b"1 2 3 1\n"
FIRST = HEADER + b"1 2 3 0 0 0 0\n2 0 1 1 0 1 255\n"
SECOND = POSE + TURN + b"0 0 0 1\n1 2 3 .125\n"
BOTH = FIRST + SECOND


class Stations(unittest.TestCase):
    def cli(self, data, *options, code=0):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "合成.PTX"
            path.write_bytes(data)
            proc = subprocess.run([sys.executable, "-B", str(ROOT / "scripts/ptx_station_preflight.py"),
                                   str(path), *options], encoding="utf-8", capture_output=True)
            self.assertEqual(proc.returncode, code, proc.stdout + proc.stderr)
            self.assertEqual(proc.stderr, "")
            self.assertEqual(list(path.parent.iterdir()), [path])
            self.assertEqual(path.read_bytes(), data)
            self.assertNotIn(str(path), proc.stdout)
            return proc.stdout if "--summary" in options else json.loads(proc.stdout)

    def problem(self, data, reason, line=None):
        result = check.review(BytesIO(data), full=True, confirm_cyclone_metres=True)
        self.assertEqual(result["status"], "issue")
        self.assertEqual(result["unit"], "unknown")
        self.assertEqual(result["issue"]["reason"], reason)
        if line:
            self.assertEqual(result["issue"]["line"], line)
        return result["issue"]

    def test_only_ten_header_lines(self):
        stream = BytesIO(BOTH)
        result = check.review(stream)
        self.assertEqual(stream.tell(), len(HEADER))
        self.assertIsNone(result["station_count"])
        self.assertFalse(result["records_checked"])
        self.assertEqual(result["stations"][0]["expected_cells"], 2)
        self.assertEqual(result["unit"], "unknown")
        self.assertEqual(self.cli(HEADER)["status"], "header_checked")
        self.problem(HEADER, "unexpected_eof", 11)

    def test_native_two_station_semantics(self):
        result = self.cli(BOTH, "--full")
        self.assertEqual(result["unit"], "unknown")
        self.assertEqual(result["station_count"], 2)
        self.assertEqual(result["totals"], {"expected_cells": 4, "valid_points": 3, "missing_cells": 1})
        first, second = result["stations"]
        self.assertEqual([first["header_line"], second["header_line"]], [1, 13])
        self.assertEqual([first["fields"], second["fields"]], [7, 4])
        self.assertEqual(first["scanner_position"], [10, 20, 30])
        self.assertEqual(first["bounds_after_point_matrix"], [[1, 0, 1], [2, 2, 3]])
        self.assertEqual(first["zero_intensity_points"], 1)
        self.assertEqual(first["valid_colors"], 1)
        self.assertEqual(second["bounds_after_point_matrix"], [[8, 21, 33]] * 2)
        self.assertEqual(second["first_valid_cell"], 1)
        self.assertIsNone(second["valid_colors"])
        confirmed = self.cli(BOTH, "--full", "--confirm-cyclone-metres")
        self.assertEqual(confirmed["stations"], result["stations"])
        self.assertEqual(confirmed["unit"], "m")
        self.assertEqual(confirmed["unit_source"], "user_confirmed_cyclone_metres")
        for key in ("importability", "crs", "measurement_accuracy", "dialect_detection"):
            self.assertEqual(confirmed[key], "unknown")

    def test_valid_world_origin_and_local_hole(self):
        data = HEADER.replace(b"0 0 0 1\n", b"-1 -2 -3 1\n") + b"0 0 0 0 1 2 3\n1 2 3 0 0 0 0\n"
        station = self.cli(data, "--full")["stations"][0]
        self.assertEqual(station["missing_cells"], 1)
        self.assertEqual(station["bounds_after_point_matrix"], [[0, 0, 0]] * 2)
        self.assertEqual(station["zero_intensity_points"], 1)
        self.assertEqual(station["valid_colors"], 0)

    def test_exact_interruption_location(self):
        data = FIRST + POSE + TURN + b"0 0 0 1\n"
        result = self.cli(data, "--full", "--confirm-cyclone-metres", code=2)
        self.assertEqual(result["completed_stations"], 1)
        self.assertEqual(result["unit"], "unknown")
        self.assertEqual(result["issue"], dict(station=2, line=24, section="record", cell=1,
                                               expected_cells=2, reason="unexpected_eof"))
        self.problem(FIRST + POSE, "unexpected_eof", 19)
        self.problem(BOTH + b"\n", "empty_record", 25)
        self.problem(FIRST + HEADER + b"0 0 0 1\n0 0 0 0\n", "station_has_no_points", 24)

    def test_fields_and_holes_are_checked(self):
        for row, reason in ((b"0 0 0 -0.2", "intensity_out_of_range"),
                            (b"1 2 3 1 0 0 1", "field_count"),
                            (b"1 2 3 1.001", "intensity_out_of_range"),
                            (b"1 2 3 nan", "expected_finite_decimal"),
                            (b"1e-400 0 0 .5", "number_underflow")):
            self.problem(HEADER + POINT + row, reason, 12)
        for token, reason in ((b"256", "color_out_of_range"), (b"1.0", "expected_integer")):
            self.problem(HEADER + b"0 0 0 1 0 0 " + token + b"\n" + POINT, reason, 11)

    def test_pose_and_transformation_limits(self):
        for old, new, reason, line in (
            (b"10 20 30", b"inf 20 30", "expected_finite_decimal", 3),
            (b"10 20 30", b"1e10 0 0", "scanner_position_range", 3),
            (b"0 -1 0", b"0 1 0", "scanner_axes_not_right_handed_orthonormal", 6),
            (b"1 0 0 0", b"2 0 0 0", "point_rotation_not_right_handed_orthonormal", 9),
            (b"1 0 0 0", b"1 0 0 1", "expected_zero_last_column", 7),
            (b"0 0 0 1", b"0 0 0 0", "expected_final_one", 10),
            (b"0 0 0 1", b"0 1e10 0 1", "translation_range", 10)):
            self.problem(HEADER.replace(old, new) + POINT*2, reason, line)
        self.problem(POSE + TURN + POINT + b"0 -1000000000 1 .2", "transformed_coordinate_range", 12)
        self.problem(HEADER + POINT + b"1000000001 2 3 1", "local_coordinate_range", 12)

    def test_readable_summary(self):
        for locale, count, uncertainty, problem in (
                ("zh_CN", "缺测 1", "单位未确认", "第 2 站，第 24 行"),
                ("en_US", "missing 1", "Unit unconfirmed", "Station 2, line 24"),
                ("ja_JP", "欠測 1", "単位は未確認", "第 2 スキャン、24 行目")):
            out = self.cli(BOTH, "--full", "--summary", locale)
            self.assertIn(count, out)
            self.assertIn(uncertainty, out)
            stop = self.cli(BOTH[:-len(b"1 2 3 .125\n")], "--full", "--summary", locale, code=2)
            self.assertIn(problem, stop)
            self.assertIn("unexpected_eof", stop)

    def test_asymmetric_grid_and_rotation_tolerance(self):
        grid = HEADER.replace(b"2\n1\n", b"2\n3\n")
        accepted = grid.replace(b"1 0 0 0", b"1.000004 0 0 0")
        result = self.cli(accepted + POINT*6 + SECOND, "--full")
        self.assertEqual((result["stations"][0]["columns"], result["stations"][0]["rows"]), (2, 3))
        self.assertEqual(result["stations"][1]["header_line"], 17)
        self.problem(grid.replace(b"1 0 0 0", b"1.000006 0 0 0"), "point_rotation_not_right_handed_orthonormal", 9)

    def test_limits_and_crlf(self):
        self.problem(b"", "unexpected_eof", 1)
        self.problem(b"0\n", "dimension_out_of_range", 1)
        self.problem(b"2.0\n", "expected_integer", 1)
        self.problem(b"2147483647\n2\n", "cell_limit", 2)
        row = b" " * (4096-len(POINT)) + POINT
        self.problem(HEADER + row + b" " + row, "line_too_long", 12)
        retry = (HEADER + POINT + b"\t+1e2\t0 -2 +.5").replace(b"\n", b"\r\n")
        result = self.cli(retry, "--full")
        self.assertEqual(result["stations"][0]["bounds_after_point_matrix"][1][0], 100)
        with self.assertRaises(check.Issue) as raised:
            check.Reader(BytesIO(HEADER)).header(4097)
        self.assertEqual(raised.exception.data["reason"], "station_limit")


if __name__ == "__main__":
    unittest.main()
