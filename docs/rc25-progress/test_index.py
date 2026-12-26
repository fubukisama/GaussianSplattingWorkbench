"""Small in-memory controls for the RC25 handoff, without Git or a network."""
import importlib.util
import json
from pathlib import Path
import unittest


SPEC = importlib.util.spec_from_file_location("check_index", Path(__file__).with_name("check_index.py"))
check = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(check)


class IndexTests(unittest.TestCase):
    def setUp(self):
        self.data = json.loads(check.HERE.read_bytes(), object_pairs_hook=check.unique)
        self.rows = self.data["nodes"]
        self.subjects = self.data["subjects"]

    def reject(self, reason):
        with self.assertRaisesRegex(ValueError, reason):
            check.validate(self.data)

    def test_consistent(self):
        result = check.validate(self.data)
        self.assertEqual((result["subjects"], result["included"], result["excluded"]), (13, 21, 7))
        self.assertIs(result["authorizesUpdate"], False)

    def test_duplicate_key(self):
        with self.assertRaisesRegex(ValueError, "duplicate_key"):
            json.loads('{"target":1,"target":2}', object_pairs_hook=check.unique)

    def test_repeated_commit(self):
        self.rows.append(self.rows[1])
        self.reject("duplicate_or_missing_node")

    def test_repeated_ref(self):
        self.rows[1]["branch"] = self.rows[0]["branch"]
        self.reject("duplicate_or_missing_ref")

    def test_missing_parent(self):
        self.rows[1]["parents"] = ["f" * 40]
        self.reject("missing_parent")

    def test_cycle(self):
        self.rows[1]["parents"] = [self.rows[2]["commit"]]
        self.reject("cycle")

    def test_swapped_merge_parents(self):
        self.rows[2]["parents"].reverse()
        self.reject("first_parent")

    def test_incorrect_inclusion(self):
        self.rows[7]["inRC25"] = True
        self.reject("membership")

    def test_unrelated_common_base(self):
        self.subjects[7]["comparison"]["mergeBase"] = self.subjects[5]["commit"]
        self.reject("comparison")

    def test_ahead_count(self):
        self.subjects[10]["comparison"]["behind"] = 1
        self.reject("comparison")

    def test_missing_tool(self):
        self.subjects.pop()
        self.reject("subject_list")

    def test_changed_tree(self):
        self.rows[11]["tree"] = "0" * 40
        self.reject("snapshot_digest")

    def test_unsupported_acceptance(self):
        self.data["windows"] = "passed"
        self.reject("unsupported_claim")


if __name__ == "__main__":
    unittest.main()
