# SPDX-License-Identifier: MIT
"""Tiny PLY files, standard-library neighbour oracles and real CLI checks."""
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts import ply_coordinate_precision as check


def next_step32(value):
    # Positive finite test inputs. Increment the encoded significand directly.
    bits, = struct.unpack(">I", struct.pack(">f", value))
    return struct.unpack(">f", struct.pack(">I", bits + 1))[0] - value


class PrecisionTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / "wall.ply"

    def cloud(self, rows, meta="comment units m", endian="<", y_type="float"):
        form = {"<": "binary_little_endian", ">": "binary_big_endian", "": "ascii"}[endian]
        header = ["ply", "format " + form + " 1.0", *meta.splitlines(), "element vertex " + str(len(rows)),
                  "property uchar red", "property " + y_type + " y", "property float64 x",
                  "property int z", "end_header"]
        if endian:
            fmt = endian + ("Bfdi" if y_type in ("float", "float32") else "Bddi")
            data = b"".join(struct.pack(fmt, 80, *row) for row in rows)
        else:
            data = "".join("80 {} {} {}\n".format(*row) for row in rows).encode()
        self.path.write_bytes(("\n".join(header) + "\n").encode() + data)
        return self.path

    def cli(self, *args):
        old = self.path.read_bytes()
        result = subprocess.run([sys.executable, "-B", check.__file__, str(self.path), *args],
                                capture_output=True, check=True)
        self.assertEqual(self.path.read_bytes(), old)
        self.assertEqual(result.stderr, b"")
        return json.loads(result.stdout)

    def test_mixed_large_and_local(self):
        for unit, scale, spacing_mm in (("m", 1, 500), ("cm", 100, 320)):
            for offset in (0, 4200000.25):
                coords = [(offset + distance) * scale for distance in (99.992, 99.987)]
                self.cloud([(n, n, 5) for n in coords], "comment units " + unit)
                report = self.cli("--gap-mm", "5")
                x, y, z = (report["axes"][name] for name in "xyz")
                self.assertEqual([x["type"], y["type"], z["type"]], ["float64", "float32", "int32"])
                self.assertEqual(x["step"], math.ulp(max(coords)))
                self.assertEqual(y["step"], next_step32(float(y["range"][1])))
                self.assertEqual(z["step"], 1)
                self.assertNotEqual(*x["range"])
                self.assertEqual(y["range"][0] == y["range"][1], bool(offset))
                self.assertIs(y["step_ge_gap"], bool(offset))
                if offset:
                    self.assertEqual(y["step_mm"], spacing_mm)
                for key in ("prior_quantization", "world_transform", "camera_precision", "measurement_accuracy"):
                    self.assertEqual(report[key], "unknown")

    def test_ascii_retains_decimal_range_without_inventing_precision(self):
        self.cloud([("4200100.242", 1, 2), ("4200100.237", 1, 2)], endian="")
        report = self.cli("--gap-mm", "5")
        self.assertEqual(report["axes"]["y"]["range"], ["4200100.237", "4200100.242"])
        for axis in report["axes"].values():
            for field in ("step", "step_mm", "step_ge_gap"):
                self.assertEqual(axis[field], "unknown")

    def test_explicit_unit_and_conflicts(self):
        for meta, argument, source, unit in (
            ("", None, "missing", "unknown"),
            ("comment note: native units m", None, "missing", "unknown"),
            ("", "mm", "argument", "mm"),
            ("obj_info coordinate_unit=centimetres", None, "header", "cm"),
            ("comment Unit: meter", "m", "header_and_argument", "m"),
            ("comment units cm", "mm", "conflict", "unknown"),
            ("comment units m\nobj_info units cm", None, "conflict", "unknown"),
            ("comment units ft", None, "unsupported_declaration", "unknown"),
            ("obj_info units US survey feet", "m", "unsupported_declaration", "unknown"),
        ):
            with self.subTest(meta=meta, argument=argument):
                self.cloud([(4200100., 0., 5)], meta)
                report = check.inspect(self.path, argument, 5)
                self.assertEqual((report["unit_source"], report["unit"]), (source, unit))
                if unit == "unknown":
                    self.assertEqual(report["axes"]["y"]["step_mm"], "unknown")
                    self.assertEqual(report["axes"]["y"]["step_ge_gap"], "unknown")
                self.assertEqual(report["axes"]["y"]["step"], .5)

    def test_endian_aliases_and_chunk_extrema(self):
        for alias in ("float32", "double", "float64"):
            path = self.cloud([(12., 9., 1), (-65536., 20., 2), (1., -30., -3)],
                              "obj_info unit mm", ">", alias)
            with patch.object(check, "_BLOCK_BYTES", 24):
                axes = check.inspect(path)["axes"]
            self.assertEqual(axes["x"]["range"], ["-30.0", "20.0"])
            self.assertEqual(axes["y"]["range"], ["-65536.0", "12.0"])
            ref = next_step32 if alias == "float32" else math.ulp
            self.assertEqual(axes["y"]["step_mm"], ref(65536.))

    def test_zero_subnormal_and_power_boundary(self):
        for y, x in ((0., 0.), (2. ** -149, 2. ** -1074), (-128., -1024.)):
            axes = check.inspect(self.cloud([(y, x, 0)]))["axes"]
            self.assertEqual(axes["y"]["step"], next_step32(abs(y)))
            self.assertEqual(axes["x"]["step"], math.ulp(x))


if __name__ == "__main__":
    unittest.main()
