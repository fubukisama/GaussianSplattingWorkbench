"""Portable tests of the actual EndToEnd.launch observer. No real processes or GUI."""
import ctypes
import importlib.util
import json
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch


spec = importlib.util.spec_from_file_location(
    "fixture_driver", Path(__file__).with_name("test_native_update_end_to_end.py"))
driver = importlib.util.module_from_spec(spec)
spec.loader.exec_module(driver)


class LaunchObserver(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.case = case = driver.EndToEnd()
        case.installation = case.evidence = Path(temp.name)
        case.steps = []
        case.preparation = {"sourceCommit": "mock", "sourceTree": "mock"}
        self.marker = case.evidence / "launch.json"
        self.now = 0
        self.exit_code = 0
        self.wait = 0
        self.publish = 150
        self.exit_path = Path(str(self.marker) + ".exit.json")
        self.exit_changes = {}
        self.reads = []
        self.initial_pid = 42
        self.kernel = Mock()
        self.kernel.OpenProcess.side_effect = lambda access, inherit, pid: pid + 100
        self.kernel.GetProcessTimes.return_value = False
        self.kernel.QueryFullProcessImageNameW.return_value = False
        self.kernel.WaitForSingleObject.side_effect = lambda handle, ms: self.wait
        self.kernel.GetExitCodeProcess.side_effect = self.get_exit_code
        self.launcher = Mock()
        self.launcher.wait.return_value = self.launcher.poll.return_value = 0

    def get_exit_code(self, handle, output):
        ctypes.cast(output, ctypes.POINTER(ctypes.c_ulong))[0] = self.exit_code if handle == 142 else 0
        return True

    def advance(self, seconds):
        self.now += round(seconds * 1000)

    def read(self, path):
        self.reads.append(path)
        self.assertIn(path, (self.marker, self.exit_path))
        final = path == self.exit_path
        if self.now < 50 or (final and self.now < self.publish):
            return None
        root = self.case.installation
        record = {"schema": "gsw.update_application_fixture/1", "testOnly": True,
                "formalGswAcceptance": False, "phase": "normal_exit" if final else "shown",
                "label": "B", "buildId": "fixture-b", "windowShown": True, "pid": 42,
                "platform": "windows", "arguments": [], "diagnosticsRoot": "", "viewportPainted": True,
                "installationRoot": str(root),
                "executable": str(root / "versions/fixture-b/bin/Gaussian Scene Workbench.exe")}
        if final:
            record.update({"exitCode": 0, **self.exit_changes})
        return record

    def launch(self):
        plan = SimpleNamespace(returncode=0, stdout=b'{"valid":true,"version":"fixture-b"}')
        processes = SimpleNamespace(run=lambda *a, **kw: plan, Popen=lambda *a, **kw: self.launcher,
                                    DEVNULL=-3, CREATE_NO_WINDOW=0)
        clock = SimpleNamespace(monotonic=lambda: self.now / 1000, sleep=self.advance)
        self.case.startup_diagnostic = lambda: {"attempt": {"buildId": "fixture-b", "pid": self.initial_pid}}
        with patch.object(ctypes, "WinDLL", create=True, return_value=self.kernel), \
                patch.object(ctypes, "get_last_error", create=True, return_value=87), \
                patch.multiple(driver, subprocess=processes, time=clock, read_fixture_marker=self.read):
            return self.case.launch("B", marker_path=self.marker)

    def diagnostic(self):
        return json.loads(Path(str(self.marker) + ".diagnostic.json").read_bytes())

    def test_normal_marker_does_not_hide_a_nonzero_child_exit(self):
        self.exit_code = 0xC0000005  # synthetic abnormal exit after final publication
        with self.assertRaisesRegex(AssertionError, "fixture process exit"):
            self.launch()
        self.assertEqual(self.diagnostic()["child"]["exitCode"], self.exit_code)
        self.assertFalse(self.case.steps)

    def test_normal_exit(self):
        self.assertEqual(self.launch()["phase"], "normal_exit")
        self.assertEqual(self.diagnostic()["child"]["exitCode"], 0)
        self.assertEqual(len(self.case.steps), 1)
        self.assertNotIn(self.marker, self.reads[self.reads.index(self.exit_path):])

    def test_exit_from_another_process_is_not_accepted(self):
        self.exit_changes = {"pid": 43}
        with self.assertRaisesRegex(AssertionError, "different fixture"):
            self.launch()
        self.assertFalse(self.case.steps)

    def test_changed_window_facts_are_not_accepted(self):
        self.exit_changes = {"viewportPainted": False}
        with self.assertRaisesRegex(AssertionError, "different fixture"):
            self.launch()
        self.assertFalse(self.case.steps)

    def test_preexisting_exit_is_never_accepted(self):
        self.exit_path.write_bytes(b"old evidence")
        with self.assertRaisesRegex(AssertionError, "already exists"):
            self.launch()
        self.launcher.wait.assert_not_called()
        self.assertEqual(self.exit_path.read_bytes(), b"old evidence")

    def test_invalid_exit_phase_is_not_accepted(self):
        self.exit_changes = {"phase": "shown"}
        with self.assertRaisesRegex(AssertionError, "different fixture"):
            self.launch()
        self.assertFalse(self.case.steps)

    def test_prior_same_build_attempt_cannot_supply_the_child_verdict(self):
        self.initial_pid = 41
        self.exit_code = 0xC0000005
        with self.assertRaisesRegex(AssertionError, "fixture process exit"):
            self.launch()
        self.assertEqual(self.diagnostic()["child"]["pid"], 42)
        self.assertEqual(sorted(c.args[0] for c in self.kernel.CloseHandle.call_args_list), [141, 142])

    def test_already_gone_preserves_marker_only_behavior(self):
        self.kernel.OpenProcess.side_effect = lambda *unused: None
        self.assertEqual(self.launch()["phase"], "normal_exit")
        self.assertEqual(self.diagnostic()["child"]["openError"], 87)

    def test_synchronization_only_handle_is_still_waited_and_closed(self):
        self.kernel.OpenProcess.side_effect = lambda access, inherit, pid: 88 if access == 0x00100000 else None
        self.assertEqual(self.launch()["phase"], "normal_exit")
        self.kernel.WaitForSingleObject.assert_called_once_with(88, 5000)
        self.kernel.CloseHandle.assert_called_once_with(88)

    def test_query_failure_is_not_a_zero_exit(self):
        self.kernel.GetExitCodeProcess.side_effect = lambda *unused: False
        with self.assertRaises(AssertionError):
            self.launch()
        self.assertFalse(self.case.steps)
        self.kernel.CloseHandle.assert_called_once_with(142)

    def test_shown_with_failed_final_write_is_not_accepted(self):
        self.publish = float("inf")
        self.exit_code = 4
        with self.assertRaisesRegex(AssertionError, "'shown' != 'normal_exit'"):
            self.launch()
        self.assertEqual(self.now, 25000)
        self.assertEqual(self.diagnostic()["child"]["exitCode"], 4)

    def test_no_poll_after_deadline(self):
        self.publish = 24999
        with self.assertRaisesRegex(AssertionError, "'shown' != 'normal_exit'"):
            self.launch()
        self.assertEqual(self.now, 25000)

    def test_last_scheduled_poll_can_pass(self):
        self.publish = 24950
        self.assertEqual(self.launch()["phase"], "normal_exit")

    def test_detached_process_still_running_is_not_accepted(self):
        self.wait = 258
        with self.assertRaises(AssertionError):
            self.launch()
        self.assertFalse(self.case.steps)
        self.launcher.kill.assert_not_called()


if __name__ == "__main__":
    unittest.main(verbosity=2)
