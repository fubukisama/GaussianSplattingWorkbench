"""Extra side-by-side CLI checks using the original RC135 script on the same bytes."""
import json
import shutil
import subprocess
import sys
import unittest

from bench import ALT, BASE, FIX, SCRIPT, command, snapshot

sys.path.insert(0, str(ALT))
from scripts.test_initialization_projection import ReadOnlyProjectionTests


class CrossRelease(ReadOnlyProjectionTests):
    def check(self, path, identity, code, *, enabled=True, backend="3dgs", lang="zh_CN", control=b""):
        if enabled:
            return super().check(path, identity, code, enabled=enabled, backend=backend, lang=lang, control=control)
        before = snapshot(self.root)
        proc = subprocess.run([sys.executable, "-I", "-B", BASE/SCRIPT, "--dataset", path,
            "--expected-identity", identity, "--backend", backend, "--language", lang, "--resolution", "1"],
            cwd=self.root, input=control, capture_output=True, timeout=20)
        self.assertEqual(proc.returncode, code, proc.stdout)
        self.assertEqual(snapshot(self.root), before)
        return json.loads(proc.stdout)

    def test_opt_in_cancel_only(self):
        before = snapshot(FIX)
        for root, flag, code in ((BASE, False, 0), (ALT, False, 0), (ALT, True, 130)):
            proc = subprocess.run(command(root, "small", flag), input=b"cancel\n", capture_output=True, timeout=20)
            self.assertEqual(proc.returncode, code)
            self.assertEqual(json.loads(proc.stdout)["status"], "not_checked" if flag else "geometry_pass_only")
        self.assertEqual(snapshot(FIX), before)

    def test_unknown_reference_fails_closed_in_three_languages(self):
        # Simulate an unreviewed pairing by giving a disposable helper an
        # incorrect expectation. No changes to any original reference source.
        wrong = self.root / "refusal"
        for directory in ("native/backend", "native/worker"):
            for file in (ALT/directory).glob("*.py"):
                (wrong/directory).mkdir(exist_ok=True, parents=True)
                shutil.copyfile(file, wrong/directory/file.name)
        (wrong/"scripts").mkdir()
        shutil.copyfile(ALT/SCRIPT, wrong/SCRIPT)
        helper = "scripts/initialization_projection.py"
        original = (ALT/helper).read_text(encoding="utf-8")
        changed = original.replace("cee516a52f77e1cf", "0000000000000000")
        self.assertNotEqual(original, changed)
        (wrong/helper).write_text(changed,encoding="utf-8")
        before = snapshot(FIX), snapshot(wrong)
        for lang in ("zh_CN", "en_US", "ja_JP"):
            args = command(wrong, "small", True)
            args[args.index("--language")+1] = lang
            proc = subprocess.run(args, cwd=wrong, input=b"", capture_output=True, timeout=20)
            self.assertEqual(proc.returncode, 3, proc.stdout)
            data = json.loads(proc.stdout)
            self.assertEqual((data["status"],data["error"]),("not_checked","initialization_reference_mismatch"))
            self.assertIn("--fast-diagnostic",data["message"])
            self.assertNotIn("any_training_view",data)
        self.assertEqual((snapshot(FIX),snapshot(wrong)),before)


if __name__ == "__main__":
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(CrossRelease)
    raise SystemExit(not unittest.TextTestRunner(verbosity=2).run(suite).wasSuccessful())
