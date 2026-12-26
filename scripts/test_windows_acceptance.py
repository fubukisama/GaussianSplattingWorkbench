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
TEMPLATE_25 = TEMPLATE.with_name("plan.RC25.template.json")
TEMPLATE_26 = TEMPLATE.with_name("plan.RC26.template.json")


def sha(data):
    return hashlib.sha256(data).hexdigest()


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.prepare(TEMPLATE)

    def prepare(self, template):
        plan = json.loads(template.read_bytes())
        plan["compiledExecutableSha256"] = self.put("workbench.bin", ("synthetic " + plan["rc"]).encode())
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

    def run_check(self, code, pin=None, target=None):
        def snapshot():
            return {p.name: (sha(p.read_bytes()), p.stat().st_mtime_ns) for p in self.root.iterdir()}

        original = snapshot()
        out = io.StringIO()
        with redirect_stdout(out):
            args = [str(self.root), self.pin if pin is None else pin]
            if target is not None:
                args.append(target)
            self.assertEqual(checker.main(args), code)
        self.assertEqual(original, snapshot())
        self.assertNotIn(str(self.root), out.getvalue())
        result = json.loads(out.getvalue())
        self.assertIs(result["authorizesUpdate"], False)
        return result

    def change(self, row, name="history"):
        host = self.load("B.json")
        host["cases"][name] = self.put("B-" + name + ".json", row)
        self.put("B.json", host)

    def test_complete_synthetic_records(self):
        self.assertEqual(self.run_check(0)["status"], "records_complete")

    def test_revision_must_be_selected_independently(self):
        self.assertEqual(self.run_check(0), self.run_check(0, target="RC24"))
        self.assertEqual(self.run_check(2, target="RC25")["reason"], "target_mismatch")
        self.assertEqual(self.run_check(2, target="RC27")["reason"], "unknown_target")
        self.prepare(TEMPLATE_25)
        self.assertEqual(self.run_check(2)["reason"], "target_mismatch")
        self.assertEqual(self.run_check(2, target="RC24")["reason"], "target_mismatch")
        result = self.run_check(0, target="RC25")
        self.assertEqual((result["rc"], result["sourceCommit"], result["sourceTree"]),
                         ("RC25", "c1ecc7314d89408c9c73b1357ef0ccd0718c380b",
                          "00d24022ed532850249fed2dc6dbe0d5add1b24f"))
        self.assertEqual(len(result["slots"]["B"]), 13)
        self.assertEqual(sum(len(c["checks"]) for c in self.load("plan.json")["cases"].values()), 75)
        self.run_check(2, self.put("plan.json", TEMPLATE_25.read_bytes()), "RC25")

    def test_rc25_rejects_old_build_and_old_records(self):
        machine, history = self.load("B.json"), self.load("B-history.json")
        self.prepare(TEMPLATE_25)
        current = self.load("B.json")
        self.put("B.json", machine)
        self.assertEqual(self.run_check(2, target="RC25")["reason"], "run_binding")
        for key in ("sourceCommit", "sourceTree", "compiledExecutableSha256"):
            self.put("B.json", {**current, key: machine[key]})
            self.assertEqual(self.run_check(2, target="RC25")["reason"], "candidate_mismatch")
        self.put("B.json", current)
        # Even with a fresh index digest, identical input, slot and run ID, the old plan differs.
        self.change(history)
        self.assertEqual(self.run_check(2, target="RC25")["reason"], "case_binding")

    def test_rc25_requires_full_cumulative_policy(self):
        previous = self.load("plan.json")
        self.prepare(TEMPLATE_25)
        plan = self.load("plan.json")
        for key in ("sourceCommit", "sourceTree"):
            pin = self.put("plan.json", {**plan, key: previous[key]})
            self.assertEqual(self.run_check(2, pin, "RC25")["reason"], "revision")
        for key in (*checker.RC25_EXTRA, "ctrl_e"):
            cases = dict(plan["cases"])
            del cases[key]
            pin = self.put("plan.json", {**plan, "cases": cases})
            self.assertEqual(self.run_check(2, pin, "RC25")["reason"], "case_set")
        plan["cases"]["desktop_scale"]["checks"].remove("zh_warning_first")
        pin = self.put("plan.json", plan)
        self.assertEqual(self.run_check(2, pin, "RC25")["reason"], "check_list")

    def test_rc25_first_read_is_independent_of_repeat(self):
        self.prepare(TEMPLATE_25)
        row = self.load("B-desktop_scale.json")
        for state, code in (("skipped", 3), ("not_run", 3), ("failed", 1)):
            row["checks"]["zh_warning_first"] = state
            self.change(row, "desktop_scale")
            result = self.run_check(code, target="RC25")
            self.assertEqual(result["reportedExceptions"], {"B-desktop_scale.zh_warning_first": state})
        del row["checks"]["zh_warning_first"]
        self.change(row, "desktop_scale")
        self.assertEqual(self.run_check(2, target="RC25")["reason"], "check_status")

    def test_rc25_unrecorded_case_vs_missing_proof(self):
        self.prepare(TEMPLATE_25)
        original = self.load("A.json")
        partial = self.load("A.json")
        del partial["cases"]["camera_boundary"]
        self.put("A.json", partial)
        self.assertEqual(self.run_check(3, target="RC25")["slots"]["A"]["camera_boundary"], "not_run")
        self.put("A.json", original)
        (self.root / "A-near_vertical.proof").unlink()
        self.assertEqual(self.run_check(2, target="RC25")["file"], "A-near_vertical.proof")

    def test_rc26_target_and_cumulative_checks(self):
        self.prepare(TEMPLATE_26)
        result = self.run_check(0, target="RC26")
        self.assertEqual((result["sourceCommit"], result["sourceTree"]),
                         ("a31f9bbcc05b48abb639d8768d6861ca0ab2be2f",
                          "f174a35d047768472ec3904de62644315e132967"))
        plan = self.load("plan.json")
        self.assertEqual(len(plan["cases"]), 18)
        self.assertEqual(sum(len(c["checks"]) for c in plan["cases"].values()), 115)
        self.assertEqual(len(plan["cases"]["photo_review"]["checks"]), 12)
        for key in ("ctrl_e", "desktop_scale", *checker.RC26_EXTRA):
            cases = dict(plan["cases"])
            del cases[key]
            pin = self.put("plan.json", {**plan, "cases": cases})
            self.assertEqual(self.run_check(2, pin, "RC26")["reason"], "case_set")
        self.run_check(2, self.put("plan.json", TEMPLATE_26.read_bytes()), "RC26")

    def test_rc26_does_not_upgrade_or_downgrade(self):
        for template in (TEMPLATE, TEMPLATE_25):
            self.prepare(template)
            self.assertEqual(self.run_check(2, target="RC26")["reason"], "target_mismatch")
            self.assertNotIn("openLinuxIssues", self.run_check(0, target=self.load("plan.json")["rc"]))
        self.prepare(TEMPLATE_26)
        for target in (None, "RC24", "RC25"):
            self.assertEqual(self.run_check(2, target=target)["reason"], "target_mismatch")

    def test_rc26_rejects_rc25_records_and_identity(self):
        self.prepare(TEMPLATE_25)
        prior, old_case = self.load("B.json"), self.load("B-history.json")
        self.prepare(TEMPLATE_26)
        plan, run = self.load("plan.json"), self.load("B.json")
        self.put("B.json", prior)
        self.assertEqual(self.run_check(2, target="RC26")["reason"], "run_binding")
        self.put("B.json", run)
        self.change(old_case)
        self.assertEqual(self.run_check(2, target="RC26")["reason"], "case_binding")
        for key in ("sourceCommit", "sourceTree"):
            pin = self.put("plan.json", {**plan, key: prior[key]})
            self.assertEqual(self.run_check(2, pin, "RC26")["reason"], "revision")

    def test_rc26_open_issues_survive_all_results(self):
        self.prepare(TEMPLATE_26)
        expected = {"photoChecks": {"rc25Passed": 8, "rc26Passed": 8, "totalEach": 12, "existingFailuresEach": 4},
                    "ptxUnconfirmedClicksExcluded": 5,
                    "orbitDepth": {"distanceMetresApprox": 100, "mVsCmDeltaMmApprox": 48.8}}
        self.assertEqual(self.run_check(0, target="RC26")["openLinuxIssues"], expected)
        for group, key, state, code in (("scan_cancel", "ptx_click", "not_run", 3),
                                        ("depth_writeback", "frozen_tolerance", "skipped", 3),
                                        ("photo_review", "photo_03", "failed", 1)):
            row = self.load("B-" + group + ".json")
            row["checks"][key] = state
            self.change(row, group)
            result = self.run_check(code, target="RC26")
            self.assertEqual(result["openLinuxIssues"], expected)
            self.assertEqual(result["reportedExceptions"]["B-" + group + "." + key], state)
        self.assertEqual(len(result["reportedExceptions"]), 3)
        self.assertEqual(self.run_check(2, "0" * 64, "RC26")["openLinuxIssues"], expected)

    def test_rc26_rejects_missing_photo_and_unsupported_override(self):
        self.prepare(TEMPLATE_26)
        row = self.load("B-photo_review.json")
        del row["checks"]["photo_12"]
        self.change(row, "photo_review")
        self.assertEqual(self.run_check(2, target="RC26")["reason"], "check_status")
        self.put("A.json", {**self.load("A.json"), "openLinuxIssues": {}})
        self.assertEqual(self.run_check(2, target="RC26")["reason"], "fields")

    def test_unfilled_template_and_incorrect_plan_pin(self):
        self.run_check(2, "0" * 64)
        self.run_check(2, self.put("plan.json", TEMPLATE.read_bytes()))

    def test_wrong_revision_is_rejected_even_with_new_plan_pin(self):
        for key, value in (("sourceCommit", "1" * 40), ("sourceTree", "2" * 40), ("rc", "RC27")):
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
