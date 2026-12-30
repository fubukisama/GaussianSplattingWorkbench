# SPDX-License-Identifier: MIT
"""Small read-only CLI checks using the repository's independently generated E57 fixture."""
import base64
import hashlib
import io
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import e57_station_preflight as check


def sample():
    path = HERE.parent / "native/tests/e57/stations.e57.zlib.b64"
    data = zlib.decompress(base64.b64decode(path.read_bytes()))
    # Same fixture identity as native/tests/e57/run_ui.py. No Qt or new writer needed.
    if hashlib.sha256(data).hexdigest() != "a9c8555d074b7d7d5fb95b3568b927de41f07d14eece74d9ea01c9adbe3916ae":
        raise AssertionError("E57 fixture changed")
    return data


def cli(data, *flags, code=0):
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder, "測量.e57")
        path.write_bytes(data)
        proc = subprocess.run([sys.executable, "-IB", str(HERE / "e57_station_preflight.py"),
                               str(path), *flags], capture_output=True, encoding="utf-8", timeout=15)
        if proc.returncode != code or proc.stderr or path.read_bytes() != data or list(path.parent.iterdir()) != [path]:
            raise AssertionError((proc.returncode, proc.stdout, proc.stderr))
        if str(path) in proc.stdout or "West" in proc.stdout or "東站" in proc.stdout:
            raise AssertionError("unexpected pathname or station name")
        return proc.stdout


def xml_only(changes):
    """Isolated declaration controls. No binary data is constructed or decoded here."""
    report = {}
    xml = check.metadata(io.BytesIO(sample()), report)
    for before, after in changes:
        if before not in xml:
            raise AssertionError(before)
        xml = xml.replace(before, after, 1)
    check.declarations(xml, report)
    return report


class Preflight(unittest.TestCase):
    def test_fixture_through_cli(self):
        r = json.loads(cli(sample()))
        self.assertEqual((r["declared_stations"], r["declared_records"]), (2, 3234))
        self.assertEqual((r["pages"], r["crc32c_pages_checked"], r["xml_page_range"]), (68, 9, [60, 67]))
        self.assertEqual(r["coordinate_metadata"], "empty")
        for key in ("unit", "crs", "measurement_accuracy", "importability"):
            self.assertEqual(r[key], "unknown")
        for key in ("point_stream_decoded", "complete_file_checked", "pose_applied"):
            self.assertFalse(r[key])
        for scan in r["stations"]:
            self.assertEqual(scan["declared_records"], 49 * 33)
            self.assertEqual(scan["coordinate_choice"], "cartesian")
            self.assertEqual(scan["fields"]["cartesianX"], {"type": "Float", "precision": "single"})
            self.assertTrue(scan["intensity_declared"] and scan["rgb_declared"])
            self.assertEqual(scan["invalid_fields"], [])
            self.assertIsNone(scan["valid_points"])
        a, b = (s["pose"] for s in r["stations"])
        self.assertEqual(a["rotation_wxyz"], [1, 0, 0, 0])
        self.assertEqual(b["rotation_wxyz"], [math.sqrt(0.5), 0, 0, math.sqrt(0.5)])
        self.assertEqual(b["translation_xyz"], [650008.125, 4500001.25, 101.5])

    def test_bounded_reads_and_crc(self):
        self.assertEqual(check.crc32c(b"123456789"), 0xe3069283)
        reads = []

        class Trace(io.BytesIO):
            def read(self, n=-1):
                reads.append((self.tell(), n))
                return super().read(n)

        self.assertEqual(check.review(Trace(sample()))["status"], "declarations_read")
        self.assertEqual(reads, [(i * 1024, 1024) for i in [0, *range(60, 68)]])

    def test_header_and_transfer_failures(self):
        data = sample()
        for blob, expected in [(data[:8], "short_header"), (data[:-1024], "physical_length"),
                               (data[:-1], "physical_length"), (bytes(48), "signature")]:
            with self.subTest(expected=expected):
                r = json.loads(cli(blob, code=2))
                self.assertEqual(r["issue"]["reason"], expected)
                self.assertNotIn("stations", r)
        for offset, value, reason in [(40, 512, "unsupported_profile"), (24, 1020, "xml_bounds"),
                                      (32, len(data), "xml_bounds"), (32, 0, "xml_bounds")]:
            header = bytearray(data)
            struct.pack_into("<Q", header, offset, value)
            self.assertEqual(check.review(io.BytesIO(header))["issue"]["reason"], reason)

    def test_checksum_failure_on_inspected_pages(self):
        for index in (0, 62, 67):
            blob = bytearray(sample())
            blob[index * 1024 + 1023] ^= 1
            r = json.loads(cli(blob, code=2))
            self.assertEqual(r["issue"], dict(reason="page_crc32c", page=index))
            self.assertNotIn("stations", r)

    def test_spherical_prototype_and_flags(self):
        fields = (b'<sphericalRange type="ScaledInteger" scale="0.002" offset="5"/>'
                  b'<sphericalElevation type="Float"/><sphericalAzimuth type="Float"/>'
                  b'<sphericalInvalidState type="Integer"/><isIntensityInvalid type="Integer"/>'
                  b'<isColorInvalid type="Integer"/>')
        insert = (b"</prototype>", fields + b"</prototype>")
        both = xml_only([insert])["stations"][0]
        self.assertEqual(both["coordinate_choice"], "cartesian")
        scan = xml_only([insert, (b"cartesianX", b"extraX"), (b"/cartesianX", b"/extraX")])["stations"][0]
        self.assertEqual(scan["coordinate_choice"], "spherical")
        self.assertEqual(scan["fields"]["sphericalRange"], dict(type="ScaledInteger", scale=0.002, offset=5))
        self.assertEqual(scan["invalid_fields"], ["sphericalInvalidState", "isIntensityInvalid", "isColorInvalid"])
        self.assertIsNone(scan["valid_points"])

    def test_optional_pose_and_partial_color(self):
        r = xml_only([(b"<pose ", b"<otherPose "), (b"</pose>", b"</otherPose>"),
                      (b"colorRed type=", b"otherRed type="), (b'<coordinateMetadata type="String"/>',
                       b'<coordinateMetadata type="String">local grid</coordinateMetadata>')])
        self.assertEqual(r["coordinate_metadata"], "present")
        a = r["stations"][0]
        self.assertEqual(a["pose"], dict(provided=False, translation_xyz=None, rotation_wxyz=None))
        self.assertFalse(a["rgb_declared"])
        self.assertIn("colorBlue", a["fields"])
        pose = xml_only([(b"<rotation ", b"<extra "), (b"</rotation>", b"</extra>")])["stations"][0]["pose"]
        self.assertTrue(pose["provided"])
        self.assertIsNone(pose["rotation_wxyz"])
        self.assertEqual(pose["translation_xyz"][0], 650000.125)

    def test_unusable_declarations(self):
        for before, after, issue in [
                (b'>1</w>', b'>2</w>', "quaternion_norm"),
                (b'6.50000125e+05', b'NaN', "number"),
                (b'recordCount="1617"', b'recordCount="0"', "empty_station"),
                (b'recordCount="1617"', b'recordCount="9223372036854775807"', "total_records"),
                (b'fileOffset="48"', b'fileOffset="61840"', "points_offset"),
                (b'fileOffset="48"', b'fileOffset="1021"', "points_offset"),
                (b'<x type="Float"/>', b'', "declaration"),
                (b'precision="single"', b'precision="other"', "float_precision")]:
            with self.subTest(issue=issue), self.assertRaises(check.Issue) as caught:
                xml_only([(before, after)])
            self.assertEqual(caught.exception.data["reason"], issue)
            self.assertEqual(caught.exception.data["station"], 2 if issue == "total_records" else 1)
        with self.assertRaises(check.Issue) as caught:
            xml_only([(b"cartesianX", b"extraX"), (b"/cartesianX", b"/extraX")])
        self.assertEqual(caught.exception.data["reason"], "incomplete_coordinates")

    def test_declaration_boundaries(self):
        for before, after, reason in [(b"</e57Root>", b"", "xml_parse"),
                                      (b">1</versionMajor>", b">2</versionMajor>", "xml_version"),
                                      (b"2010-e57-v1.0", b"other-version", "unsupported_xml")]:
            with self.assertRaises(check.Issue) as caught:
                xml_only([(before, after)])
            self.assertEqual(caught.exception.data["reason"], reason)

    def test_size_limit_is_not_a_short_read(self):
        # Virtual file size only. The script must stop before reading any XML bytes.
        class Large(io.BytesIO):
            def seek(self, offset, whence=0):
                if whence == 2:
                    return 8 * 1024 * 1024
                return super().seek(offset, whence)

        header = bytearray(sample()[:1024])
        struct.pack_into("<Q", header, 16, 8 * 1024 * 1024)
        struct.pack_into("<Q", header, 32, check.MAX_XML + 1)
        stream = Large(header)
        self.assertEqual(check.review(stream)["issue"]["reason"], "xml_size_limit")
        self.assertEqual(stream.tell(), 1024)

    def test_summaries(self):
        for lang, note in zip(check.LANGUAGES, ("未解码点流", "not decoded", "未復号")):
            text = cli(sample(), "--summary", lang)
            self.assertIn(note, text)
            self.assertEqual(text.count("1617"), 2)
            self.assertIn("9/68", text)
            self.assertIn("3234", text)
            warning = cli(sample()[:-1], "--summary", lang, code=2)
            self.assertIn("physical_length", warning)
            self.assertNotIn("1617", warning)


if __name__ == "__main__":
    unittest.main()
