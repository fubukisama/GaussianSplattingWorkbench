# SPDX-License-Identifier: MIT
"""Tiny metadata and archive fixtures. No Git repository or extra packages needed."""
from contextlib import redirect_stderr, redirect_stdout
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from scripts import package_research_tools as kit


class SourceKit(unittest.TestCase):
    commit, tree = "1" * 40, "2" * 40

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()

    def archive(self):
        files = {name: name.encode() for name in kit.FILES}
        with patch.object(kit, "snapshot", side_effect=lambda *_: dict(files)):
            return kit.archive(self.commit, self.tree)

    def test_reproducible_selection_and_identity(self):
        data = self.archive()
        self.assertEqual(self.archive(), data)
        with zipfile.ZipFile(io.BytesIO(data)) as bundle:
            paths = bundle.namelist()
            self.assertEqual(set(paths), set(kit.FILES) | {"SHA256SUMS", "README.zh-CN.md", "SOURCE.json"})
            self.assertEqual(len(paths), len(set(paths)))
            self.assertTrue(all(not Path(p).is_absolute() and ".." not in Path(p).parts for p in paths))
            self.assertIn("native/tests/e57/stations.e57.zlib.b64", paths)
            for name in ("scripts/scan_preflight.py", "scripts/test_scan_preflight.py", "docs/SCAN_PREFLIGHT.zh-CN.md"):
                self.assertIn(name, paths)
            for name in ("scripts/preflight_resource_records.py", "scripts/audit_snapshot_identity.py",
                         "scripts/test_preflight_resource_records.py", "scripts/test_audit_snapshot_identity.py",
                         "docs/RESOURCE_RECORD_PREFLIGHT.zh-CN.md", "docs/SNAPSHOT_IDENTITY_AUDIT.zh-CN.md",
                         "native/worker/training_configuration.py", "native/worker/training_resource_policy.py",
                         "native/worker/training_step_profile.py"):
                self.assertIn(name, paths)
            self.assertFalse(any("third_party/" in p or p.endswith((".exe", ".dll", ".pyc")) for p in paths))
            bundle.extractall(self.root)
        checked = kit.check_files(self.root, self.commit, self.tree)
        self.assertTrue(checked["expected_ids_checked"])
        with self.assertRaisesRegex(ValueError, "source_id_mismatch"):
            kit.check_files(self.root, "3" * 40, self.tree)
        with self.assertRaisesRegex(ValueError, "full_git_ids_required"):
            kit.check_files(self.root, self.commit)

    def test_missing_and_changed_example(self):
        with zipfile.ZipFile(io.BytesIO(self.archive())) as bundle:
            bundle.extractall(self.root)
        example = self.root / "docs/bim-identity/source.gltf"
        example.write_bytes(b"changed fixture")
        with self.assertRaisesRegex(ValueError, "checksum_mismatch"):
            kit.check_files(self.root)
        example.rename(example.with_suffix(".away"))
        with self.assertRaisesRegex(ValueError, "missing_or_linked_file"):
            kit.check_files(self.root)

    def test_wrong_git_identity_or_missing_source_never_builds(self):
        with patch.object(kit, "git", side_effect=[b"commit\n", b"3" * 40]):
            with self.assertRaisesRegex(ValueError, "wrong_tree"):
                kit.archive(self.commit, self.tree)
        with patch.object(kit, "git") as git:
            with self.assertRaisesRegex(ValueError, "full_git_ids_required"):
                kit.archive(self.commit[:8], self.tree)
            git.assert_not_called()
        with patch.object(kit, "git", side_effect=[b"commit\n", self.tree.encode(),
                                                 b"100644 blob 123\tLICENSE\0"]):
            with self.assertRaisesRegex(ValueError, "missing_source_file"):
                kit.archive(self.commit, self.tree)

    def test_no_overwrite(self):
        out = self.root / "existing.zip"
        out.write_bytes(b"keep")
        with patch.object(kit, "archive", return_value=b"replacement"), redirect_stderr(io.StringIO()):
            rc = kit.main(["pack", "--commit", self.commit, "--tree", self.tree, "--output", str(out)])
        self.assertEqual((rc, out.read_bytes()), (2, b"keep"))

    def test_optional_dependencies_have_explicit_status(self):
        stdout, stderr = io.StringIO(), io.StringIO()
        with patch.object(kit, "check_files", return_value={}), redirect_stdout(stdout), redirect_stderr(stderr):
            with patch.object(kit.importlib, "import_module", side_effect=ImportError):
                self.assertEqual(kit.main(["check"]), 3)
        for key in ("numpy", "Pillow", "plyfile"):
            self.assertIn(key, stderr.getvalue())
        self.assertIn("e57_declarations", stdout.getvalue())
        self.assertIn("resource_records", stdout.getvalue())
        self.assertIn("snapshot_identity", stdout.getvalue())
        self.assertNotIn("Traceback", stderr.getvalue())


if __name__ == "__main__":
    unittest.main()
