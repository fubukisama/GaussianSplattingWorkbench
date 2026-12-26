"""In-memory negative controls for the RC28 public index."""
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location("progress", Path(__file__).with_name("check_index.py"))
check = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check)


class Progress(unittest.TestCase):
    def setUp(self):
        self.data = check.read(check.CURRENT)
        self.prior = check.read(check.PRIOR)
        self.rows = {e["id"]: e for e in self.data["entries"]}

    def reject(self, reason):
        with self.assertRaisesRegex(ValueError, reason):
            check.validate(self.data, self.prior)

    def test_graph(self):
        out = check.validate(self.data, self.prior)
        self.assertEqual((out["comparisons"], out["inRC28"]), (15, 7))
        self.assertFalse(out["authorizesUpdate"])

    def test_harness_is_separate(self):
        self.rows["tests"]["inRC28"] = True
        self.reject("membership")

    def test_tree(self):
        self.rows["rc28"]["tree"] = self.rows["tests"]["tree"]
        self.reject("tree")

    def test_parents(self):
        self.rows["rc27"]["parents"].reverse()
        self.reject("parents")

    def test_photos(self):
        self.data["linux"]["originalPhoto"]["passed"] = 12
        self.reject("scope")

    def test_partial_run(self):
        self.data["linux"]["testOnly"]["fullRun"] = True
        self.reject("scope")

    def test_diagnostic(self):
        self.data["linux"]["navigation"]["fixed"] = True
        self.reject("scope")

    def test_windows(self):
        self.data["windows"] = "passed"
        self.reject("unverified")

    def test_divergence(self):
        self.rows["openssl"]["comparison"]["ahead"] += 1
        self.reject("comparison")

    def test_duplicate(self):
        self.data["entries"].append(self.rows["las"])
        self.reject("duplicate")


if __name__ == "__main__":
    unittest.main()
