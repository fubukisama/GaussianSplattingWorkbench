"""Linux/Windows parser tests with tiny text stand-ins, never a Windows run."""
from contextlib import redirect_stdout
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest


HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("windows_proof", HERE / "check_windows_acceptance.py")
checker = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(checker)
TEMPLATE = HERE.parent / "docs/windows-acceptance/plan.template.json"


def sha(data):
    return hashlib.sha256(data).hexdigest()


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        plan = json.loads(TEMPLATE.read_bytes())
        plan["compiledExecutableSha256"] = self.put("workbench.bin", b"synthetic bytes only")
        for name, case in plan["cases"].items():
            case["projectSha256"] = self.put(name + ".gsw", ("project " + name).encode())
            case["inputsSha256"] = self.put(name + ".inputs.zip", ("input " + name).encode())
        self.pin = self.put("plan.json", plan)
        for slot in ("A", "B"):
            common = dict(slot=slot, runId=slot.lower() * 32, planSha256=self.pin)
            index = dict(common, schema="gsw.windows_run/1", platform="windows-x64", cases={})
            for key in ("sourceCommit", "sourceTree", "compiledExecutableSha256"):
                index[key] = plan[key]
            for name, case in plan["cases"].items():
                prefix = slot + "-" + name
                row = dict(common, schema="gsw.windows_case/1", case=name, projectSha256=case["projectSha256"],
                           inputsSha256=case["inputsSha256"], checks=dict.fromkeys(case["checks"], "passed"),
                           proofSha256=self.put(prefix + ".proof", ("synthetic " + prefix).encode()))
                index["cases"][name] = self.put(prefix + ".json", row)
            self.put(slot + ".json", index)

    def put(self, name, value):
        data = value if isinstance(value, bytes) else json.dumps(value).encode()
        (self.root / name).write_bytes(data)
        return sha(data)

    def load(self, name):
        return json.loads((self.root / name).read_bytes())

    def run_check(self, code, pin=None):
        def snapshot():
            return {p.name: (sha(p.read_bytes()), p.stat().st_mtime_ns) for p in self.root.iterdir()}

        original = snapshot()
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(checker.main([str(self.root), self.pin if pin is None else pin]), code)
        self.assertEqual(original, snapshot())
        self.assertNotIn(str(self.root), out.getvalue())
        result = json.loads(out.getvalue())
        self.assertIs(result["authorizesUpdate"], False)
        return result

    def change(self, row):
        host = self.load("B.json")
        host["cases"]["history"] = self.put("B-history.json", row)
        self.put("B.json", host)

    def test_complete_synthetic_records(self):
        self.assertEqual(self.run_check(0)["status"], "records_complete")

    def test_unfilled_template_and_incorrect_plan_pin(self):
        self.run_check(2, "0" * 64)
        self.run_check(2, self.put("plan.json", TEMPLATE.read_bytes()))

    def test_wrong_revision_is_rejected_even_with_new_plan_pin(self):
        for key, value in (("sourceCommit", "1" * 40), ("sourceTree", "2" * 40), ("rc", "RC25")):
            plan = self.load("plan.json")
            old = plan[key]
            plan[key] = value
            self.assertIn(self.run_check(2, self.put("plan.json", plan))["reason"], ("revision", "unknown_plan"))
            plan[key] = old
            self.put("plan.json", plan)

    def test_cannot_omit_ctrl_e_or_a_required_readback(self):
        plan = self.load("plan.json")
        plan["cases"]["ctrl_e"]["checks"].pop()
        self.assertEqual(self.run_check(2, self.put("plan.json", plan))["reason"], "check_list")
        del plan["cases"]["ctrl_e"]
        self.assertEqual(self.run_check(2, self.put("plan.json", plan))["reason"], "case_set")

    def test_replaced_candidate_and_inputs(self):
        for name in ("workbench.bin", "units.gsw", "scans.inputs.zip", "A-units.proof"):
            prior = (self.root / name).read_bytes()
            self.put(name, b"different bytes, same filename")
            result = self.run_check(2)
            self.assertEqual((result["reason"], result["file"]), ("file_mismatch", name))
            self.put(name, prior)

    def test_no_device_results(self):
        for slot in ("A", "B"):
            (self.root / (slot + ".json")).unlink()
        self.assertEqual(self.run_check(3)["status"], "incomplete")

    def test_duplicate_or_empty_metadata(self):
        self.put("A.json", b'{"runId":"one","runId":"two"}')
        self.assertEqual(self.run_check(2)["reason"], "duplicate_key")
        self.put("A.json", b"")
        self.run_check(2)

    def test_empty_attachment_is_not_evidence(self):
        row = self.load("B-history.json")
        row["proofSha256"] = self.put("B-history.proof", b"")
        self.change(row)
        self.assertEqual(self.run_check(2)["reason"], "file_mismatch")

    def test_missing_slot_is_not_run(self):
        (self.root / "B.json").unlink()
        self.assertEqual(set(self.run_check(3)["slots"]["B"].values()), {"not_run"})

    def test_missing_case_is_not_run(self):
        host = self.load("A.json")
        del host["cases"]["navigation"]
        self.put("A.json", host)
        self.assertEqual(self.run_check(3)["slots"]["A"]["navigation"], "not_run")

    def test_skipped_failed_and_not_run(self):
        row = self.load("B-history.json")
        for state, code in (("skipped", 3), ("not_run", 3), ("failed", 1)):
            row["checks"]["save_blocked"] = state
            self.change(row)
            self.assertEqual(self.run_check(code)["slots"]["B"]["history"], state)
        row["checks"]["restore_retry"] = "skipped"
        self.change(row)
        self.assertEqual(self.run_check(1)["reportedExceptions"]["B-history.restore_retry"], "skipped")

    def test_missing_referenced_proof(self):
        (self.root / "A-geometry.proof").unlink()
        self.assertEqual(self.run_check(2)["file"], "A-geometry.proof")

    def test_modified_record_with_old_digest(self):
        row = self.load("A-geometry.json")
        row["checks"]["moved_replay"] = "skipped"
        self.put("A-geometry.json", row)
        self.assertEqual(self.run_check(2)["reason"], "record_mismatch")

    def test_missing_or_unrecognized_check(self):
        row = self.load("B-history.json")
        for value in (True, "pending", None):
            row["checks"]["save_blocked"] = value
            self.change(row)
            self.run_check(2)
        del row["checks"]["save_blocked"]
        self.change(row)
        self.run_check(2)

    def test_wrong_device_build_or_platform(self):
        original = self.load("B.json")
        for key, bad in (("slot", "A"), ("platform", "linux"), ("runId", "a" * 32), ("sourceCommit", "a" * 40),
                         ("sourceTree", "b" * 40), ("compiledExecutableSha256", "c" * 64), ("planSha256", "d" * 64)):
            self.put("B.json", {**original, key: bad})
            self.run_check(2)

    def test_other_run_or_other_project(self):
        row = self.load("B-history.json")
        for key, bad in (("slot", "A"), ("runId", "a" * 32), ("case", "scans"),
                         ("projectSha256", "1" * 64), ("inputsSha256", "2" * 64)):
            self.change({**row, key: bad})
            self.run_check(2)

    def test_unrelated_files_ignored_and_incomplete_json_rejected(self):
        self.put("unlisted.json", b"")
        self.run_check(0)
        self.put("B.json", b"{")
        self.run_check(2)


if __name__ == "__main__":
    unittest.main()
