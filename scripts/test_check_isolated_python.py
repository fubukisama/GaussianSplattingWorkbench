"""Standalone CPU checks. Run with the trusted QA Python and -I -B -S."""
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import unittest
from unittest import mock


SCRIPT = Path(__file__).with_name("check_isolated_python.py").absolute()
spec = importlib.util.spec_from_file_location("preflight", SCRIPT)
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)


class IsolatedImportTests(unittest.TestCase):
    def invoke(self, *args, flags=("-I", "-B", "-S")):
        run = subprocess.run([sys.executable, *flags, str(SCRIPT), *args],
                             capture_output=True, timeout=135)
        self.assertEqual(run.stderr, b"")
        self.assertEqual(len(run.stdout.splitlines()), 1)
        return run.returncode, json.loads(run.stdout)

    def test_real_report_contract(self):
        code, report = self.invoke()
        self.assertEqual(set(report["core"]), {"numpy", "Pillow", "plyfile"})
        self.assertEqual(set(report["additional_qa"]), {"trimesh", "moderngl", "glcontext"})
        ok = all(v["status"] == "imported" for v in report["core"].values())
        self.assertEqual(report["core_imports_ok"], ok)
        self.assertEqual(code, 0 if ok else 1)
        for group in ("core", "additional_qa"):
            for entry in report[group].values():
                self.assertIn(entry["status"], {"imported", "missing"})
                if entry["version"] is not None:
                    self.assertRegex(entry["version"], r"^\d+(\.\d+){1,3}$")

    def test_no_external_command_or_module_argument(self):
        code, report = self.invoke("--python", "unused-value")
        self.assertEqual(code, 2)
        self.assertNotIn("unused-value", json.dumps(report))

    def test_missing_launcher_flags(self):
        self.assertEqual(self.invoke(flags=("-I", "-S"))[0], 2)

    def test_probe_discards_outer_python_settings_and_private_metadata(self):
        result = subprocess.CompletedProcess([], 0, b'["imported","1.2+private"]')
        with mock.patch.dict(os.environ, {"PYTHONPATH": "unused", "PYTHONUSERBASE": "unused"}), \
                mock.patch.object(subprocess, "run", return_value=result) as run:
            row = tool.check("numpy", "numpy")
        self.assertIsNone(row["version"])
        self.assertEqual(run.call_args.args[0][:3], [sys.executable, "-I", "-B"])
        self.assertFalse(any(k.upper().startswith("PYTHON") for k in run.call_args.kwargs["env"]))

    def test_diagnostics_do_not_flow_into_report(self):
        for result, status in ((subprocess.TimeoutExpired("private", 20), "timeout"),
                               (subprocess.CalledProcessError(1, "private"), "probe_failed"),
                               (OSError("private"), "probe_failed")):
            with mock.patch.object(subprocess, "run", side_effect=result):
                row = tool.check("numpy", "numpy")
                self.assertEqual(row, {"module": "numpy", "status": status, "version": None})


if __name__ == "__main__":
    unittest.main()
