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
        self.base = check.read(check.PREVIOUS)
        self.data = check.read(check.CURRENT)
        self.rows = self.data["entries"]

    def reject(self, reason):
        with self.assertRaisesRegex(ValueError, reason):
            check.validate(self.base, self.data)

    def test_consistent_and_transitions(self):
        out = check.validate(self.base, self.data)
        self.assertEqual((out["nodes"], out["included"], out["tools"]), (32, 25, 5))
        self.assertIs(out["authorizesUpdate"], False)
        old = {row["commit"]: row["inRC25"] for row in self.base["nodes"]}
        for row in self.rows[2:5]:
            self.assertFalse(old[row["commit"]])
            self.assertTrue(row["inRC26"])

    def test_old_snapshot_modified(self):
        self.base["nodes"][0]["inRC25"] = False
        self.reject("previous_index")

    def test_duplicate_key(self):
        with self.assertRaisesRegex(ValueError, "duplicate_key"):
            json.loads('{"role":1,"role":2}', object_pairs_hook=check.unique)

    def test_missing_candidate(self):
        del self.rows[3]
        self.reject("subject_list")

    def test_repeated_commit(self):
        self.rows[8]["commit"] = self.rows[9]["commit"]
        self.reject("duplicate_commit")

    def test_changed_parent_order(self):
        self.rows[0]["parents"].reverse()
        self.reject("four_parents")

    def test_tool_as_feature(self):
        self.rows[9]["inRC26"] = True
        self.reject("membership")

    def test_stale_feature_status(self):
        self.rows[2]["inRC26"] = False
        self.reject("membership")

    def test_changed_tool_chain(self):
        self.rows[-1]["parents"] = [self.rows[1]["commit"]]
        self.reject("tool_history")

    def test_tool_cycle(self):
        self.rows[8]["parents"] = [self.rows[8]["commit"]]
        self.reject("graph")

    def test_old_tree_substitution(self):
        self.rows[2]["tree"] = self.rows[3]["tree"]
        self.reject("old_record")

    def test_compare_counts(self):
        self.rows[5]["comparison"]["behind"] = 0
        self.reject("comparison")

    def test_unverified_claim(self):
        self.data["windows"] = "passed"
        self.reject("unsupported_claim")

    def test_dropping_open_issue(self):
        del self.data["linuxHandoff"]["openIssues"]["orbitDepth"]
        self.reject("snapshot_digest")


if __name__ == "__main__":
    unittest.main()
