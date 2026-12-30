"""Offline synthetic CLI tests. No Windows API or executable access."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

CLI = Path(__file__).resolve().with_name("check_rc62_receipt.py")
TEMPLATE = CLI.parents[1] / "docs/windows-acceptance/rc62.template.json"
COMMIT = "682e83863c9ed8a8ce1d01298c4417940a4faa44"
TREE = "02cae5486e002bd246ff34acd2ecff1217a0d982"


def sha(s):
    return hashlib.sha256(s.encode()).hexdigest()


def sample(slot):
    row = json.loads(TEMPLATE.read_bytes())
    exe = f"X:/Synthetic {slot}/新版/Gaussian Scene Workbench.exe"
    target = exe if slot == "A" else "X:/Synthetic B/Gaussian Scene Workbench Launcher.exe"
    row.update(slot=slot, machineTag=sha(slot)[:32], platform="windows-x64", execution="executed",
               sourceCommit=COMMIT, buildCommit=COMMIT, sourceTree=TREE, buildTree=TREE,
               configuration="Release", windowsVersion="Synthetic OS", renderer="Synthetic GPU",
               driver="Synthetic driver", compiler="Example compiler", qtVersion="6.example",
               plannedMainExe=exe, runningMainExe=exe, plannedShortcutTarget=target, shortcutTarget=target)
    for name in row:
        if name.endswith("Sha256"):
            row[name] = sha(slot + name)
    row["packageExeSha256"] = row["runningExeSha256"] = sha(slot + "build")
    row["checks"] = dict.fromkeys(row["checks"], "passed")
    return row


class Receipt(unittest.TestCase):
    def setUp(self):
        self.a, self.b = sample("A"), sample("B")

    def invoke(self, code, *, both=True, pin=True):
        with tempfile.TemporaryDirectory() as folder:
            cmd = [sys.executable, "-IBS", str(CLI)]
            originals = {}
            for slot, data in (("a", self.a), ("b", self.b)):
                if slot == "b" and not both:
                    continue
                p = Path(folder).absolute() / (slot + ".json")
                originals[p] = json.dumps(data, ensure_ascii=False).encode()
                p.write_bytes(originals[p])
                cmd.extend(["--" + slot, str(p)])
                if pin:
                    cmd.extend(["--sha-" + slot, sha(slot.upper() + "build")])
            result = subprocess.run(cmd, capture_output=True, timeout=10)
            self.assertEqual(result.returncode, code, (result.stdout, result.stderr))
            self.assertEqual(result.stderr, b"")
            for p, before in originals.items():
                self.assertEqual(before, p.read_bytes())
            self.assertNotIn(b"Synthetic", result.stdout)
            self.assertNotIn(self.a.get("machineTag") or "unused-tag", result.stdout.decode())
            doc = json.loads(result.stdout)
            self.assertEqual(doc["status"], ("records_complete", "failed", "invalid", "not_verified")[code])
            self.assertEqual(doc["installation"], "not_verified")
            self.assertEqual(doc["windowsAcceptance"], "not_verified")
            self.assertFalse(doc["hardwareVerified"] or doc["authorizesUpdate"])
            return doc

    def test_direct_and_launcher_with_different_builds(self):
        self.invoke(0)

    def test_blank(self):
        self.a = self.b = json.loads(TEMPLATE.read_bytes())
        self.invoke(3, pin=False)

    def test_single_computer(self):
        self.assertEqual(self.invoke(3, both=False)["slots"]["B"]["gaps"], ["receipt"])

    def test_exe_and_independent_pin(self):
        self.b["runningExeSha256"] = sha("old")
        self.invoke(2)
        self.b["packageExeSha256"] = sha("old")
        self.invoke(2)
        self.b["packageExeSha256"] = "short"
        self.invoke(2)

    def test_both_source_and_build(self):
        for key in ("sourceCommit", "sourceTree", "buildCommit", "buildTree"):
            with self.subTest(key=key):
                self.b = sample("B")
                self.b[key] = sha("other")[:40]
                self.invoke(2)

    def test_wrong_paths_even_with_matching_hash(self):
        self.b["shortcutTarget"] = "X:/Old/Gaussian Scene Workbench Launcher.exe"
        self.invoke(2)
        self.b = sample("B")
        self.b["runningMainExe"] = "X:/Old/Gaussian Scene Workbench.exe"
        self.invoke(2)
        self.b = sample("B")
        self.a["plannedShortcutTarget"] = self.a["shortcutTarget"] = "X:/Old/Gaussian Scene Workbench.exe"
        self.invoke(2)

    def test_unexecuted(self):
        self.a["execution"] = "not_run"
        self.invoke(2)
        self.a["checks"] = {}
        self.invoke(3)

    def test_missing_backup_pin_and_training(self):
        self.invoke(3, pin=False)
        self.b["checks"]["training"] = "not_verified"
        self.b["backupManifestSha256"] = None
        gaps = self.invoke(3)["slots"]["B"]["gaps"]
        self.assertIn("training", gaps)
        self.assertIn("backupManifestSha256", gaps)

    def test_duplicate_machine_or_evidence(self):
        for k in ("machineTag", "launchProofSha256", "gpuProofSha256", "backupManifestSha256"):
            with self.subTest(key=k):
                self.b = sample("B")
                self.b[k] = self.a[k]
                self.invoke(2)

    def test_preservation_failure(self):
        self.b["checks"]["userDataPreserved"] = "failed"
        self.invoke(1)

    def test_software_renderer(self):
        self.b["renderer"] = "llvmpipe"
        self.invoke(3)


if __name__ == "__main__":
    unittest.main()
