"""Synthetic in-memory controls for the fixed RC26 progress graph."""
import importlib.util
import json
from pathlib import Path
import unittest

SPEC = importlib.util.spec_from_file_location("progress", Path(__file__).with_name("check_index.py"))
check = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(check)


class HandoffTests(unittest.TestCase):
    def setUp(self):
        self.older = check.read(check.OLDER)
        self.base = check.read(check.PRIOR)
        self.data = check.read(check.CURRENT)
        self.rows = {r["id"]: r for r in self.data["entries"]}

    def reject(self, reason):
        with self.assertRaisesRegex(ValueError, reason):
            check.validate(self.older, self.base, self.data)

    def test_three_scopes(self):
        result = check.validate(self.older, self.base, self.data)
        self.assertEqual((result["nodes"], result["comparisons"]), (50, 30))
        self.assertFalse(result["authorizesUpdate"])
        self.assertEqual(self.rows["diagnostic"]["includedIn"], ["validation"])
        self.assertEqual(self.rows["snapshot"]["includedIn"], ["cli"])
        self.assertEqual(self.rows["windowsPlan"]["includedIn"], [])

    def test_previous_changed(self):
        self.base["entries"][1]["label"] = "edited"
        self.reject("previous_index")

    def test_missing_parent(self):
        self.rows["cli"]["parents"].pop()
        self.reject("parents")

    def test_wrong_tree(self):
        self.rows["resource"]["tree"] = self.rows["desktop"]["tree"]
        self.reject("identity")

    def test_false_inclusion(self):
        self.rows["windowsReview"]["includedIn"].append("desktop")
        self.reject("membership")

    def test_wrong_comparison(self):
        self.rows["photos"]["comparisons"]["cli"]["behind"] += 1
        self.reject("comparison")

    def test_repeated_node(self):
        self.data["additionalNodes"].append(self.data["additionalNodes"][0])
        self.reject("duplicate_node")

    def test_prior_tip_is_not_current(self):
        self.rows["previousKit"]["refAtSnapshot"] = "tip"
        self.reject("historical")

    def test_unverified(self):
        for key in ("windows", "physicalGPU", "installation", "release", "authorizesUpdate"):
            original = self.data[key]
            self.data[key] = True
            self.reject("unsupported_claim")
            self.data[key] = original

    def test_changed_archive_hash(self):
        self.data["sourceKit"]["sha256"] = "0" * 64
        self.reject("snapshot_digest")

    def test_duplicate_json_key(self):
        with self.assertRaisesRegex(ValueError, "duplicate_key"):
            json.loads('{"id":1,"id":2}', object_pairs_hook=check.unique)


if __name__ == "__main__":
    unittest.main()
