"""Hosted contracts for the full Windows gate (not the separate 65-case suite)."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parent))
import native_full_ctest as full

IDENTITY = {"source": "a" * 40, "run": "123", "attempt": "1", "manifest": "b" * 64}


def junit(path, names):
    suite = ET.Element("testsuite", tests=str(len(names)), failures="0", disabled="0", skipped="0")
    for name in names:
        ET.SubElement(suite, "testcase", name=name, status="run")
    ET.ElementTree(suite).write(path, encoding="utf-8")


class FullSuiteTests(unittest.TestCase):
    def setUp(self):
        self.names = sorted(full.costs())
        self.parts = full.plan(self.names)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        for i, cases in enumerate(self.parts, 1):
            directory = self.root / f"native-full-ctest-1-{i}" / "full-shard"
            directory.mkdir(parents=True)
            binding = {**IDENTITY, "shard": i, "started": 1000 + i, "finished": 2000 + i}
            (directory / "binding.json").write_text(json.dumps(binding), encoding="utf-8")
            junit(directory / "results.xml", cases)
        self.first = self.root / "native-full-ctest-1-1" / "full-shard"

    def test_full_inventory_and_fixture(self):
        # The previous unfiltered Release CTest log, not a digest of this plan.
        self.assertEqual(hashlib.sha256("\n".join(self.names).encode()).hexdigest(),
                         "d7ec94deccf7d1ab9d39fc6bab4a3e6cae3c41c13c4ae5591edc9704046c106e")
        result = full.verify(self.root, IDENTITY, self.names)
        self.assertEqual(result["passed"], 195)
        self.assertEqual(result["cases"], self.names)
        self.assertEqual(len(self.parts), 3)
        self.assertTrue(any({"native_ui_clarity_capture", "native_ui_clarity_edges"} <= set(p)
                            for p in self.parts))
        self.assertEqual(self.parts, full.plan(self.names[::-1]))
        weights = full.costs()
        self.assertLess(max(sum(weights[n] for n in p) for p in self.parts), 1400)

    def test_new_tests_are_included_but_a_missing_original_is_fatal(self):
        more = self.names + ["new_native_test"]
        self.assertEqual(sorted(n for p in full.plan(more) for n in p), sorted(more))
        for bad in (more[1:], self.names + self.names[:1], []):
            with self.assertRaises(ValueError):
                full.plan(bad)

    def test_stale_or_missing_receipts_are_rejected(self):
        for key in IDENTITY:
            with self.subTest(field=key), self.assertRaises(ValueError):
                full.verify(self.root, {**IDENTITY, key: "other"}, self.names)
        self.first.parent.rename(self.root / "wrong-shard")
        with self.assertRaises(ValueError):
            full.verify(self.root, IDENTITY, self.names)

    def test_reject_partial_duplicate_misplaced_and_skipped_results(self):
        report = self.first / "results.xml"
        names = self.parts[0]
        for bad in (names[:-1], [names[1], *names[1:]], [self.parts[1][0], *names[1:]]):
            junit(report, bad)
            with self.assertRaises(ValueError):
                full.verify(self.root, IDENTITY, self.names)
        for tag in ("failure", "skipped", "error"):
            junit(report, names)
            doc = ET.parse(report)
            ET.SubElement(doc.find("testcase"), tag)
            doc.write(report)
            with self.assertRaises(ValueError):
                full.verify(self.root, IDENTITY, self.names)

    def test_all_partitions_must_fit_the_original_wall_time_together(self):
        path = self.first / "binding.json"
        row = json.loads(path.read_text(encoding="utf-8"))
        # Each partition is short but the end of the delayed one is outside
        # the original 50-minute window measured from the first start.
        row.update(started=3500, finished=4003)
        path.write_text(json.dumps(row), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "50-minute"):
            full.verify(self.root, IDENTITY, self.names)


if __name__ == "__main__":
    unittest.main(verbosity=2)
