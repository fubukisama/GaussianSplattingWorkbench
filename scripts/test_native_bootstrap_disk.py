"""Exercise bootstrap lab observation on owned temporary paths, without a Windows installation."""
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

spec = importlib.util.spec_from_file_location(
    "bootstrap_driver", Path(__file__).with_name("test_native_bootstrap_fixture.py"))
driver = importlib.util.module_from_spec(spec)
spec.loader.exec_module(driver)


class BootstrapCandidateIdentity(unittest.TestCase):
    gate = "a" * 40
    source = "b" * 40
    tree = "c" * 40
    rc190 = "b2d719f2ed52e855105356610bae43f9232d100c"
    workflow = ("fubukisama/GaussianSplattingWorkbench/.github/workflows/"
                "native-rc190-candidate.yml@refs/heads/main")

    def verify(self, scope, parents, *, source=None, tree=None, workflow=None):
        driver.check_candidate_identity(
            [source or self.source, tree or self.tree, parents], source=self.source,
            tree=self.tree, gate=self.gate, workflow=workflow or self.workflow, scope=scope)

    def test_coordinate_followup_requires_only_the_exact_gate(self):
        self.verify("coordinate", self.gate)
        for parents in ("", "d" * 40, self.gate + " " + self.rc190):
            with self.subTest(parents=parents), self.assertRaises(ValueError):
                self.verify("coordinate", parents)

    def test_integration_requires_ordered_gate_and_frozen_rc(self):
        self.verify("integration", self.gate + " " + self.rc190)
        for parents in (self.gate, self.rc190 + " " + self.gate, self.gate + " " + "d" * 40):
            with self.subTest(parents=parents), self.assertRaises(ValueError):
                self.verify("integration", parents)

    def test_wrong_source_tree_or_scope_is_not_accepted(self):
        for scope, parents in (("integration", self.gate + " " + self.rc190),
                               ("coordinate", self.gate)):
            for field in ("source", "tree"):
                with self.subTest(scope=scope, field=field), self.assertRaises(ValueError):
                    self.verify(scope, parents, **{field: "d" * 40})
        with self.assertRaises(ValueError):
            self.verify("unknown", self.gate)

    def test_regular_update_candidate_still_requires_one_parent(self):
        regular = self.workflow.replace("native-rc190-candidate", "native-auto-update")
        self.verify(None, self.gate, workflow=regular)
        with self.assertRaises(ValueError):
            self.verify(None, self.gate + " " + self.rc190, workflow=regular)
        with self.assertRaises(ValueError):
            self.verify("coordinate", self.gate, workflow=regular)


class BootstrapDisk(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        root = Path(workspace.name)
        self.target = root / "目标 日本語"
        self.stage = root / ".gsw-first-install-owned"
        self.marker = root / "first-install-disk.json"

    def run_fake(self, operation):
        lab = SimpleNamespace(run=Mock(side_effect=operation), CREATE_NO_WINDOW=0)
        with patch.object(driver, "subprocess", lab):
            try:
                return driver.run_observed_harness(["owned"], self.target, self.marker)
            finally:
                lab.run.assert_called_once()

    def receipt(self):
        raw = self.marker.read_bytes()
        self.assertNotIn(b".gsw-first-install-owned", raw)
        self.assertNotIn(str(self.target.parent).encode(), raw)
        return json.loads(raw)

    def test_failed_commit_record_survives_prior_to_result_validation(self):
        response = subprocess.CompletedProcess(["owned"], 0, stdout=b'{"childExitCode":2}')
        def deny(*args, **kw):
            self.stage.mkdir()
            return response
        self.assertIs(self.run_fake(deny), response)
        evidence = self.receipt()
        self.assertEqual(evidence["before"], {"target": "absent", "stagingCount": 0})
        self.assertEqual(evidence["after"], {"target": "absent", "stagingCount": 1})
        self.assertTrue(self.stage.is_dir())

    def test_success_records_publication(self):
        def publish(*args, **kw):
            self.stage.mkdir()
            self.stage.rename(self.target)
            return subprocess.CompletedProcess(["owned"], 0)
        self.run_fake(publish)
        self.assertEqual(self.receipt()["after"], {"target": "directory", "stagingCount": 0})

    def test_timeout_keeps_diagnostic_and_failure(self):
        self.target.mkdir()
        old = self.target / "old-project"
        old.write_bytes(b"keep")
        with self.assertRaises(subprocess.TimeoutExpired):
            self.run_fake(subprocess.TimeoutExpired("owned", 210))
        evidence = self.receipt()
        self.assertEqual(evidence["before"], {"target": "directory", "stagingCount": 0})
        self.assertEqual(evidence["before"], evidence["after"])
        self.assertEqual(old.read_bytes(), b"keep")

    def test_denied_lookup_is_unknown(self):
        with patch.object(Path, "lstat", side_effect=PermissionError(13, "private")), \
                patch.object(driver.os, "scandir", side_effect=PermissionError(13, "private")):
            state = driver.bootstrap_disk_snapshot(self.target)
        self.assertEqual(state["target"], "unknown")
        self.assertIsNone(state["stagingCount"])
        self.assertEqual(state["targetError"], 13)
        self.assertEqual(state["stagingError"], 13)
        self.assertNotIn("private", str(state))

    def test_regular_file_does_not_count_as_a_directory(self):
        self.target.write_bytes(b"keep")
        self.assertEqual(driver.bootstrap_disk_snapshot(self.target)["target"], "other")
        self.assertEqual(self.target.read_bytes(), b"keep")

    def test_link_not_followed(self):
        self.stage.mkdir()
        try:
            self.target.symlink_to(self.stage, target_is_directory=True)
        except OSError:
            self.skipTest("temporary directory links unavailable")
        self.assertEqual(driver.bootstrap_disk_snapshot(self.target)["target"], "link")


if __name__ == "__main__":
    unittest.main(verbosity=2)
