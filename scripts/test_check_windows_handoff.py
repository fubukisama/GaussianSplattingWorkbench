"""Offline synthetic worktrees only. The test needs a trusted Git on PATH."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

SCRIPT = Path(__file__).with_name("check_windows_handoff.py").resolve()
GIT = Path(shutil.which("git")).resolve()


class Handoff(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.base = Path(self.tmp.name).resolve()
        self.repo = self.base / "試験 工作区"
        self.repo.mkdir()
        self.git("init", "-q", "-b", "main")
        for name in ("native/CMakeLists.txt", "scripts/build_native.ps1",
                     "scripts/requirements-native-checks.txt"):
            target = self.repo/name
            target.parent.mkdir(exist_ok=True)
            target.write_bytes(b"fixture\n")
        self.git("add", ".")
        self.git("commit", "-qm", "synthetic")
        self.commit, self.tree = self.git("rev-parse", "HEAD"), self.git("rev-parse", "HEAD^{tree}")

    def git(self, *args):
        env = {k: os.environ[k] for k in ("SYSTEMROOT", "WINDIR", "PATH") if k in os.environ}
        env.update(GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1", GIT_ALLOW_PROTOCOL="")
        return subprocess.check_output([GIT, "-c", "user.name=fixture", "-c", "user.email=test@example.invalid",
                                        "-c", "core.hooksPath="+os.devnull, *args], cwd=self.repo, env=env,
                                       stderr=subprocess.PIPE, timeout=20).decode().strip()

    def snapshot(self):
        return {p: (p.stat().st_mtime_ns, hashlib.sha256(p.read_bytes()).hexdigest())
                for p in self.base.rglob("*") if p.is_file()}

    def check(self, code, *options, commit=None, tree=None, repo=None, slot="A"):
        before = self.snapshot()
        p = subprocess.run([sys.executable, "-I", "-B", "-S", SCRIPT, "--git", GIT, "--slot", slot,
                            "--repo", repo or self.repo, "--commit", commit or self.commit, "--tree",
                            tree or self.tree, *options], capture_output=True, timeout=40)
        self.assertEqual(before, self.snapshot())
        self.assertEqual(p.returncode, code, p.stdout)
        self.assertEqual(p.stderr, b"")
        r = json.loads(p.stdout)
        self.assertEqual(r["slot"], slot)
        self.assertEqual(set(r["notices"]), {"en_US", "zh_CN", "ja_JP"})
        self.assertFalse(r["automatic_update"] or r["remote_checked"])
        for key in ("build", "deployment", "gui_gpu_training"):
            self.assertEqual(r[key], "not_verified")
        for needle in (self.base.name, self.repo.name, "untracked-private.txt", "private-branch"):
            self.assertNotIn(needle, json.dumps(r, ensure_ascii=False))
        return r

    def test_clean_missing_dependencies(self):
        r = self.check(3, "--qt", self.base/"missing")
        self.assertEqual((r["worktree"], r["tracking"]), ("clean", "no_upstream"))
        self.assertEqual(r["file_markers"]["qt"], "missing_or_unsupported")
        self.assertEqual(len(r["missing_groups"]), 6)

    def test_all_markers_are_only_files(self):
        fixture = self.base/"stand-ins"
        paths = ["bin/cmake.exe", "bin/ctest.exe", "bin/ninja.exe", "plugins/platforms/qwindows.dll",
                 "bin/windeployqt.exe", "include/zlib.h", "lib/zlib.lib", "share/zstd/zstdConfig.cmake",
                 "share/libe57format/E57FormatConfig.cmake", "cl.exe", "link.exe", "VsDevCmd.bat", "python.exe"]
        paths += [f"lib/cmake/Qt6{x}/Qt6{x}Config.cmake" for x in
                  ("", "Core", "Gui", "Widgets", "Concurrent", "OpenGL", "OpenGLWidgets", "Svg", "LinguistTools")]
        paths += ["Lib/site-packages/"+s for s in ("numpy/__init__.py", "PIL/__init__.py",
                  "plyfile.py", "moderngl/__init__.py", "glcontext/__init__.py", "trimesh/__init__.py")]
        for name in paths:
            f = fixture/name
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(b"placeholder only")
        opts = [x for k in ("cmake", "qt", "codec", "python", "msvc", "vs-tools") for x in ("--"+k, fixture)]
        r = self.check(0, *opts, slot="B")
        self.assertEqual(r["status"], "manual_review_only")
        self.assertTrue(all(v == "file_only" for g in r["file_markers"].values() for v in g.values()))
        (fixture/"bin/ninja.exe").rename(fixture/"bin/removed-marker")
        self.assertEqual(self.check(3, *opts)["missing_groups"], ["qt"])

    def test_dirty_states(self):
        path = self.repo / "native/CMakeLists.txt"
        path.write_bytes(b"unsaved changes\n")
        self.assertEqual(self.check(2)["blockers"], ["local_changes"])
        self.git("add", "native/CMakeLists.txt")
        self.assertEqual(self.check(2)["worktree"], "dirty")

    def test_untracked(self):
        (self.repo/"untracked-private.txt").write_text("synthetic")
        self.assertEqual(self.check(2)["worktree"], "dirty")

    def test_identity_requires_both_ids(self):
        self.assertEqual(self.check(2, tree="0"*40)["blockers"], ["tree_mismatch"])
        self.git("commit", "--allow-empty", "-qm", "same tree")
        self.assertEqual(self.check(2)["blockers"], ["commit_mismatch"])
        self.assertEqual(self.check(2, commit=self.commit[:8])["blockers"], ["invalid_pin"])

    def test_diverged_and_tracking(self):
        self.git("branch", "private-branch")
        self.git("branch", "--set-upstream-to=private-branch", "main")
        self.assertEqual(self.check(3)["tracking"], "aligned_local_snapshot")
        other = self.git("commit-tree", self.tree, "-p", self.commit, "-m", "other")
        self.git("update-ref", "refs/heads/private-branch", other, self.commit)
        self.assertEqual(self.check(2)["tracking"], "behind")
        self.git("commit", "--allow-empty", "-qm", "new local")
        r = self.check(2, commit=self.git("rev-parse", "HEAD"))
        self.assertEqual((r["blockers"], r["ahead"], r["behind"]), (["diverged"], 1, 1))

    def test_wrong_root_and_unreadable_source_state(self):
        self.assertEqual(self.check(2, repo=self.repo/"native")["blockers"], ["ordinary_root_required"])
        (self.repo/".git/index.lock").write_bytes(b"synthetic")
        self.assertEqual(self.check(2)["blockers"], ["incomplete_history_or_operation"])

    def test_detached_exact_and_ahead(self):
        self.git("branch", "private-branch")
        self.git("branch", "--set-upstream-to=private-branch", "main")
        self.git("commit", "--allow-empty", "-qm", "ahead")
        pinned = self.git("rev-parse", "HEAD")
        self.assertEqual(self.check(2, commit=pinned)["blockers"], ["ahead"])
        self.git("update-ref", "--no-deref", "HEAD", pinned)
        self.assertEqual(self.check(3, commit=pinned)["tracking"], "detached")

    def test_hidden_index_status(self):
        self.git("update-index", "--assume-unchanged", "native/CMakeLists.txt")
        self.assertEqual(self.check(2)["blockers"], ["incomplete_index_visibility"])


if __name__ == "__main__":
    unittest.main()
