"""Environment admission at the external-process seam, without launching CUDA."""
import json
import os
import platform
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from native.worker import training_preflight
from native.worker.test_training_reconstruction_summary import binary_model


class TrainingPreflightTests(unittest.TestCase):
    def setUp(self):
        # On CPython 3.8 the first uuid import may run uname -p. Cache it
        # before intercepting subprocess.run to count only preflight probes.
        platform.uname()
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name)
        self.repository = Path(__file__).resolve().parents[2]
        self.runtime = self.root / "runtime"
        self.runtime.mkdir()
        self.python = self.runtime / "python.exe"
        self.python.write_bytes(b"owned-executable-fixture")
        self.colmap = self.runtime / "colmap.exe"
        self.colmap.write_bytes(b"owned-executable-fixture")
        self.two_dgs = self.root / "2dgs"
        self.two_dgs.mkdir()
        (self.two_dgs / "train.py").write_text("# source-presence fixture\n")
        self.dataset = self.root / "dataset"
        (self.dataset / "images").mkdir(parents=True)
        for index in range(3):
            (self.dataset / "images" / ("frame%d.png" % index)).write_bytes(b"header-fixture")
        self.environment = {
            "GAUSSIAN_SPLATTING_CONDA_PREFIX": str(self.runtime),
            "GS_CONDA_PREFIX": str(self.runtime),
            "TWO_DGS_PYTHON": str(self.python),
            "TWO_DGS_DIR": str(self.two_dgs),
            "COLMAP_PATH": str(self.colmap), "COLMAP_EXE": str(self.colmap)}

    def tearDown(self):
        self.temporary.cleanup()

    def test_requires_complete_runtime_report_for_selected_backend(self):
        binary_model(self.dataset / "sparse" / "0")
        valid = {"torch": "fixture", "cuda": "fixture", "device": "测试 デバイス"}
        for backend in ("3dgs", "2dgs"):
            for output in ("", "   ", "{}", "[]", "no json", json.dumps(dict(valid, device=" ")),
                           json.dumps(dict(valid, torch=False)), json.dumps(dict(valid, cuda=None)),
                           json.dumps(dict(valid, version=2))):
                result = subprocess.CompletedProcess([], 0, output, "")
                with self.subTest(backend=backend, output=output), mock.patch.dict(os.environ, self.environment), \
                        mock.patch.object(subprocess, "run", return_value=result):
                    report = training_preflight.probe_training_environment(self.repository, self.dataset, backend)
                    self.assertFalse(report["ready"])
                    self.assertFalse(report["policyBlocked"])
                    self.assertEqual(report.get("errorCode"), "runtime_probe_invalid")
            result = subprocess.CompletedProcess([], 0, "startup banner\n" + json.dumps(valid) + "\n", "")
            with mock.patch.dict(os.environ, self.environment), mock.patch.object(subprocess, "run", return_value=result):
                report = training_preflight.probe_training_environment(self.repository, self.dataset, backend)
                self.assertTrue(report["ready"], report)
                self.assertEqual(report["cudaDevice"], valid["device"])

    def test_runtime_policy_exit_code_without_stderr_and_probe_timeouts(self):
        binary_model(self.dataset / "sparse" / "0")
        for backend in ("3dgs", "2dgs"):
            for status in (0xC0E90002, 0xC0000428 - 2**32, 1):
                result = subprocess.CompletedProcess([], status, "", "")
                with self.subTest(status=status, backend=backend), mock.patch.dict(os.environ, self.environment), \
                        mock.patch.object(subprocess, "run", return_value=result):
                    report = training_preflight.probe_training_environment(self.repository, self.dataset, backend)
                    self.assertFalse(report["ready"])
                    self.assertEqual(report["policyBlocked"], status != 1)
                    self.assertIn(str(status), report["error"])
            for run_colmap, stage in ((True, "colmap"), (False, "runtime")):
                expired = subprocess.TimeoutExpired(["test-only", "-c", "private_probe_body"], 20)
                with self.subTest(stage=stage, backend=backend), mock.patch.dict(os.environ, self.environment), \
                        mock.patch.object(subprocess, "run", side_effect=expired):
                    report = training_preflight.probe_training_environment(
                        self.repository, self.dataset, backend, run_colmap=run_colmap)
                    self.assertFalse(report["ready"])
                    self.assertFalse(report["policyBlocked"])
                    self.assertEqual(report.get("errorCode"), stage + "_probe_timeout")
                    self.assertNotIn("private_probe_body", report["error"])

    @unittest.skipIf(os.name == "nt", "POSIX venv symlink layout")
    def test_keeps_the_selected_virtual_environment_entry_point(self):
        binary_model(self.dataset / "sparse" / "0")
        linked = self.root / "独立 環境" / "bin" / "python"
        linked.parent.mkdir(parents=True)
        linked.symlink_to(self.python)
        self.environment["TWO_DGS_PYTHON"] = str(linked)
        result = subprocess.CompletedProcess([], 1, "", "missing dependency")
        with mock.patch.dict(os.environ, self.environment), mock.patch.object(subprocess, "run", return_value=result) as run:
            report = training_preflight.probe_training_environment(self.repository, self.dataset, "2dgs")
        self.assertFalse(report["ready"])
        self.assertEqual(run.call_args[0][0][0], str(linked))
        self.assertEqual(report["python"], str(linked))
        self.assertIn("missing dependency", report["error"])

    def test_reusing_valid_cache_does_not_probe_blocked_colmap_or_restore_dataset(self):
        binary_model(self.dataset / ".alignment_cache" / "sparse" / "0")
        launches = []
        def external_process(command, **_options):
            launches.append(command)
            if command[-1] == "-h":
                return subprocess.CompletedProcess(command, 0xC0E90002, "", "application control blocked")
            return subprocess.CompletedProcess(command, 0, json.dumps({"torch": "fixture", "cuda": "fixture", "device": "fixture"}), "")
        for backend in ("3dgs", "2dgs"):
            with self.subTest(backend=backend), mock.patch.dict(os.environ, self.environment), mock.patch.object(subprocess, "run", side_effect=external_process):
                report = training_preflight.probe_training_environment(self.repository, self.dataset, backend)
            self.assertTrue(report["ready"], report)
            self.assertFalse(report["colmapRequired"])
            self.assertFalse(report["hasReconstruction"])
            self.assertFalse((self.dataset / "sparse").exists())
        self.assertFalse(any(command[-1] == "-h" for command in launches))

    def test_effective_rebuild_conditions_probe_colmap_for_both_training_backends(self):
        for backend in ("3dgs", "2dgs"):
            for condition in ("missing", "raw_input", "repair", "user_rerun"):
                with self.subTest(backend=backend, condition=condition), tempfile.TemporaryDirectory() as temporary:
                    dataset = Path(temporary)
                    images = dataset / ("input" if condition == "raw_input" else "images")
                    images.mkdir()
                    for index in range(3):
                        (images / ("frame%d.png" % index)).write_bytes(b"header")
                    if condition != "missing":
                        binary_model(dataset / "sparse" / "0", views=2 if condition == "repair" else 3,
                                     points=31 if condition == "repair" else 100)
                    launched = []
                    def external_process(command, **_options):
                        launched.append("colmap" if command[-1] == "-h" else "runtime")
                        return subprocess.CompletedProcess(command, 0, "help" if command[-1] == "-h" else
                            json.dumps({"torch": "fixture", "cuda": "fixture", "device": "fixture"}), "")
                    with mock.patch.dict(os.environ, self.environment), mock.patch.object(subprocess, "run", side_effect=external_process):
                        report = training_preflight.probe_training_environment(self.repository, dataset, backend,
                            run_colmap=condition == "user_rerun")
                    self.assertTrue(report["ready"], report)
                    self.assertTrue(report["colmapRequired"])
                    self.assertEqual(launched, ["colmap", "runtime"])

    def test_unusable_cache_is_rejected_without_claiming_current_reconstruction(self):
        binary_model(self.dataset / ".alignment_cache" / "sparse" / "0", views=2, points=31)
        for backend in ("3dgs", "2dgs"):
            with self.subTest(backend=backend), mock.patch.dict(os.environ, self.environment), mock.patch.object(subprocess, "run") as external:
                report = training_preflight.probe_training_environment(self.repository, self.dataset, backend)
            self.assertFalse(report["ready"])
            self.assertFalse(report["hasReconstruction"])
            self.assertFalse(report["colmapRequired"])
            self.assertTrue(report["sourceBlocked"])
            self.assertEqual(report["errorCode"], "reconstruction_source_unusable")
            external.assert_not_called()
            self.assertFalse((self.dataset / "sparse").exists())


if __name__ == "__main__":
    unittest.main()
