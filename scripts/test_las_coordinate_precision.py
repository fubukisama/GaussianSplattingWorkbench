# SPDX-License-Identifier: MIT
"""Synthetic LAS headers and small records. No third-party modules or LAZ decoder."""
from decimal import Decimal
from io import BytesIO
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts import las_coordinate_precision as check


POINTS = [(-12, 99992, 4), (3, 99987, -20)]
SCALES = (.002, .001, .00025)
OFFSETS = (650000.125, 4200000.25, 120.5)
LOCAL = 'LOCAL_CS["Survey grid",UNIT["metre",1]]'
PROJECTED = ('PROJCS["Synthetic",GEOGCS["Base",DATUM["D",SPHEROID["Ellipsoid",6378137,298.257223563]],'
             'PRIMEM["Greenwich",0],UNIT["degree",0.0174532925199433]],PROJECTION["Transverse_Mercator"],'
             'UNIT["centimetre",0.01],AXIS["X",EAST],AXIS["Y",NORTH]]')
HEIGHT = 'VERT_CS["H",VERT_DATUM["Bench",2005],UNIT["metre",1],AXIS["H",UP]]'
COMPOUND = 'COMPD_CS["XY plus height",' + PROJECTED + ',' + HEIGHT + ']'


def vlr(key, data, owner=b"LASF_Projection"):
    return struct.pack("<H16sHH32s", 0, owner, key, len(data), b"") + data


def wkt(text):
    return vlr(2112, text.encode() + b"\0")


def geokeys(*pairs):
    return vlr(34735, struct.pack("<4H", 1, 1, 0, len(pairs)) +
               b"".join(struct.pack("<4H", k, 0, 1, v) for k, v in pairs))


def coordinate(scale, offset, integer):
    return Decimal(str(offset)) + Decimal(str(scale)) * integer


def fixture(minor=2, records=(), scales=SCALES, offsets=OFFSETS, laz_prefix=False):
    # Build in LAS field order instead of using the reader's byte offsets.
    modern = minor == 4
    fmt, stride = (6, 30) if modern else (0, 20)
    if laz_prefix:
        # Only a compression marker and VLR, no assertion of a valid encoded point stream.
        fmt |= 128
        compression = struct.pack("<HHBBHIIqqHHHH", 2, 0, 3, 4, 3, 0, 50000, -1, -1, 1, 6, 20, 2)
        records = (*records, vlr(22204, compression, b"laszip encoded"))
    meta = b"".join(records)
    size = {2: 227, 3: 235, 4: 375}[minor]
    header = struct.pack("<4sHH16sBB32s32sHHHIIBHI5I", b"LASF", 0, 16 if modern else 0, b"", 1, minor,
                         b"synthetic", b"grid", 1, 2026, size, size+len(meta), len(records), fmt, stride,
                         0 if modern else 2, 0 if modern else 2, 0, 0, 0, 0)
    header += struct.pack("<6d", *scales, *offsets)
    for scale, offset, values in zip(scales, offsets, zip(*POINTS)):
        header += struct.pack("<2d", coordinate(scale, offset, max(values)),
                              coordinate(scale, offset, min(values)))
    if minor >= 3:
        header += struct.pack("<Q", 0)
    if modern:
        header += struct.pack("<QI16Q", 0, 0, 2, 2, *([0]*14))
    assert len(header) == size
    if laz_prefix:
        return header + meta
    points = b""
    for xyz in POINTS:
        points += struct.pack("<3iHB", *xyz, 300, 17 if modern else 9) + bytes(stride-15)
    return header + meta + points


def changed(blob, offset, kind, value):
    buf = bytearray(blob)
    struct.pack_into("<" + kind, buf, offset, value)
    return bytes(buf)


class HeaderTests(unittest.TestCase):
    def run_cli(self, blob, *options, error=None):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / ("合成.laz" if len(blob) > 104 and blob[104] & 128 else "合成.las")
            path.write_bytes(blob)
            result = subprocess.run([sys.executable, "-B", str(ROOT / "scripts/las_coordinate_precision.py"),
                                     str(path), *options], capture_output=True, text=True)
            self.assertEqual(path.read_bytes(), blob)
            self.assertEqual(list(path.parent.iterdir()), [path])
            if error:
                self.assertEqual(result.returncode, 2)
                self.assertEqual(json.loads(result.stderr), {"error": error})
                self.assertEqual(result.stdout, "")
                return
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stderr, "")
            return json.loads(result.stdout)

    def test_legacy_anisotropic_metre_grid(self):
        data = fixture(records=[geokeys((1024, 1), (3076, 9001), (4099, 9001))])
        report = self.run_cli(data, "--gap-mm", "1")
        self.assertEqual((report["format"], report["version"], report["declared_points"]), ("LAS", "1.2", 2))
        for axis, values, step, offset in zip("xyz", zip(*POINTS), SCALES, OFFSETS):
            row = report["axes"][axis]
            self.assertEqual(row["step"], step)
            self.assertEqual(row["scale"], step)
            self.assertEqual(row["offset"], offset)
            self.assertEqual(row["declared_range"], [float(coordinate(step, offset, v)) for v in sorted(values)])
            self.assertEqual(row["step_mm"], 1000 * step)
            self.assertEqual(row["step_ge_gap"], step >= .001)
        self.assertEqual(report["measurement_accuracy"], "unknown")
        self.assertFalse(report["bounds_verified"])

    def test_large_offset_m_and_cm_versus_float32(self):
        m = self.run_cli(fixture(4, [wkt(LOCAL)]), "--gap-mm", "5")
        cm = self.run_cli(fixture(4, [wkt(COMPOUND)], (.2, .1, .00025),
                                  (65000012.5, 420000025., 120.5)), "--gap-mm", "5")
        for report, multiplier in ((m, 1000), (cm, 10)):
            y = report["axes"]["y"]
            self.assertEqual(y["step_mm"], 1)
            self.assertFalse(y["step_ge_gap"])
            lo, hi = y["declared_range"]
            self.assertEqual((Decimal(str(hi)) - Decimal(str(lo))) * multiplier, 5)
            self.assertEqual(struct.pack("<f", lo), struct.pack("<f", hi))
        self.assertEqual(m["axes"]["z"]["step_mm"], "unknown")
        self.assertEqual(cm["axes"]["z"]["step_mm"], .25)
        self.assertEqual(cm["axes"]["x"]["unit"], "cm")
        self.assertEqual(cm["axes"]["z"]["unit"], "m")

    def test_no_crs_lookup_no_vertical_fallback(self):
        for data in (fixture(3), fixture(records=[geokeys((1024, 1), (3072, 32654))]),
                     fixture(records=[geokeys((1024, 2), (2052, 9001))]),
                     fixture(4, [wkt('GEOGCS["G",DATUM["D",LENGTHUNIT["metre",1]],UNIT["degree",0.01745]]')]),
                     fixture(4, [wkt('PROJCS["P",GEOGCS["G",UNIT["metre",1]]]')])):
            report = check.read_header(BytesIO(data), 5)
            for axis in report["axes"].values():
                self.assertEqual((axis["unit"], axis["step_mm"], axis["step_ge_gap"]), ("unknown",)*3)
        xy = self.run_cli(fixture(records=[geokeys((1024, 1), (3076, 9001))]))["axes"]
        self.assertEqual([xy[key]["step_mm"] for key in "xyz"], [2, 1, "unknown"])

    def test_conflicting_evidence(self):
        for records in ([wkt(LOCAL), wkt(PROJECTED)], [wkt(LOCAL), geokeys((1024, 1), (3076, 9001))],
                        [wkt('LOCAL_CS["Grid",UNIT["metre",0.01]]')],
                        [wkt('LOCAL_CS["Grid",UNIT["metre",1],UNIT["cm",0.01]]')]):
            report = check.read_header(BytesIO(fixture(4, records)))
            self.assertEqual(report["axes"]["x"]["step_mm"], "unknown")
        no_z = COMPOUND.replace('"metre",1', '"metre",0.01')
        axes = check.read_header(BytesIO(fixture(4, [wkt(no_z)])))["axes"]
        self.assertEqual(axes["x"]["unit"], "cm")
        self.assertEqual(axes["z"]["unit"], "unknown")

    def test_wkt_direct_units_and_nested_references(self):
        text = ('PROJCRS["Grid",BASEGEOGCRS["Base",DATUM["A",ELLIPSOID["E",6378137,298,'
                'LENGTHUNIT["metre",1]]]],CS[Cartesian,2],AXIS["x",east],AXIS["y",north],'
                'LENGTHUNIT["centimetre",0.01]]')
        a = check.read_header(BytesIO(fixture(4, [wkt(text)])))["axes"]
        self.assertEqual((a["x"]["unit"], a["y"]["unit"], a["z"]["unit"]), ("cm", "cm", "unknown"))
        for code, unit in (("9001", "m"), ("9003", "unknown")):
            tagged = LOCAL[:-2] + ',AUTHORITY["EPSG","' + code + '"]]]'
            b = check.read_header(BytesIO(fixture(4, [wkt(tagged)])))["axes"]
            self.assertEqual(b["x"]["unit"], unit)

    def test_declarations_are_not_decoded_bounds(self):
        data = changed(fixture(), 179, "d", 650001.)
        for raw, extent in ((data, "unverified"), (data[:-1], "short_for_declared_count")):
            report = self.run_cli(raw)
            self.assertFalse(report["bounds_verified"])
            self.assertEqual(report["axes"]["x"]["declared_range"][1], 650001.)
            self.assertEqual(report["payload_extent"], extent)

    def test_unreviewed_evlr_and_header_only_reads(self):
        data = fixture(4, [wkt(LOCAL)])
        start = len(data) - 60
        extra = wkt(PROJECTED)
        evlr = extra[:20] + struct.pack("<Q", len(extra)-54) + extra[22:]
        data = changed(changed(data, 235, "Q", len(data)), 243, "I", 1) + evlr

        class NoPointReads(BytesIO):
            def read(self, size=-1):
                if size < 0 or self.tell() + size > start:
                    raise AssertionError("read beyond declared point offset")
                return super().read(size)

        report = check.read_header(NoPointReads(data))
        self.assertTrue(report["evlrs_present"])
        self.assertEqual(report["axes"]["x"]["step_mm"], "unknown")
        self.assertEqual(report["point_data"], "not_read")

    def test_laz_prefix_is_never_a_payload_verdict(self):
        records = [geokeys((1024, 1), (3076, 9001))]
        report = self.run_cli(fixture(records=records, laz_prefix=True))
        self.assertEqual(report["format"], "LAZ")
        self.assertEqual(report["scope"], "header_only")
        self.assertEqual(report["point_data"], "not_read")
        self.assertEqual(report["payload_verification"], "unknown")
        self.assertEqual(report["payload_extent"], "absent")
        self.assertEqual(report["axes"], check.read_header(BytesIO(fixture(records=records)))["axes"])

    def test_truncated_or_inconsistent_header(self):
        data = fixture(4, [wkt(LOCAL)])
        self.run_cli(data[:200], error="truncated_header")
        self.run_cli(data[:360], error="invalid_header_extent")
        self.run_cli(changed(data, 96, "I", 378), error="truncated_vlr_header")
        self.run_cli(changed(data, 96, "I", 433), error="truncated_vlr")
        self.run_cli(changed(data, 107, "I", 1), error="inconsistent_declared_count")
        self.run_cli(changed(data, 104, "B", 134), error="inconsistent_compression_markers")
        self.run_cli(changed(data, 0, "4s", b"NONE"), error="invalid_signature")

    def test_numerical_limits(self):
        data = fixture()
        for value in (0, -1, math.nan, math.inf):
            self.run_cli(changed(data, 139, "d", value), error="invalid_scale")
        self.run_cli(changed(data, 155, "d", -math.inf), error="invalid_offset")
        self.run_cli(changed(data, 179, "d", math.nan), error="invalid_declared_range")
        self.run_cli(changed(data, 187, "d", 3000000), error="invalid_declared_range")
        self.run_cli(data, "--gap-mm", "0", error="expected_positive_finite_gap_mm")


if __name__ == "__main__":
    unittest.main()
