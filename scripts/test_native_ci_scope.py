"""CI-facing cases for the checked-out Git comparison and release separation."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent
UI = "native/src/AppTheme.cpp"
ICONS = "native/src/WorkbenchIcons.cpp"
SETUP = "packaging/windows/setup.iss"
POLICY = "packaging/updates/release-policy.json"
ROUTER = ".github/workflows/native-windows.yml"
CATALOG = "native/i18n/catalog.json"
DOCUMENTATION = "CHANGELOG.zh-CN.md"


class RoutingTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = Path(tmp.name)
        self.git("init", "-q", "-b", "main")
        self.git("config", "user.name", "Routing fixture")
        self.git("config", "user.email", "fixture@example.invalid")
        self.git("config", "core.autocrlf", "false")
        for name in (UI, ICONS, SETUP, POLICY, ROUTER, CATALOG, DOCUMENTATION):
            self.write(name, "baseline\n")
        self.base = self.commit()

    def git(self, *args):
        return subprocess.run(["git", "-C", str(self.repo), *args], check=True,
                              capture_output=True, text=True).stdout.strip()

    def write(self, name, content):
        path = self.repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")

    def commit(self):
        self.git("add", "--all")
        self.git("commit", "-qm", "fixture")
        return self.git("rev-parse", "HEAD")

    def result(self, event_name, payload, sha=None):
        event = self.repo.parent / (self.repo.name + "-event.json")
        self.addCleanup(event.unlink, missing_ok=True)
        event.write_text(json.dumps(payload), encoding="utf-8")
        env = {**os.environ, "GITHUB_EVENT_PATH": str(event), "GITHUB_EVENT_NAME": event_name,
               "GITHUB_SHA": sha or self.git("rev-parse", "HEAD")}
        env.pop("GITHUB_OUTPUT", None)
        result = subprocess.run([sys.executable, "-I", "-B", str(ROOT / "native_ci_scope.py")],
                                cwd=self.repo, env=env, capture_output=True, text=True, check=True)
        return json.loads(result.stdout)["lane"]

    def push(self, **fields):
        return self.result("push", {"ref": "refs/heads/main", "forced": False,
                           "before": self.base, "after": self.git("rev-parse", "HEAD"), **fields})

    def test_existing_theme_and_icon_edits_select_only_the_ui_lane(self):
        for name in (UI, ICONS, DOCUMENTATION):
            self.write(name, "revised\n")
        self.commit()
        self.assertEqual(self.push(), "scoped-ui")

    def test_mixed_push_uses_the_whole_range_instead_of_the_tip_file_list(self):
        self.write(SETUP, "changed in the earlier commit\n")
        self.commit()
        self.write(UI, "changed at the tip\n")
        self.commit()
        self.assertEqual(self.push(), "full")

    def test_shared_or_trust_or_ci_changes_never_route_as_presentation(self):
        for name in (CATALOG, POLICY, ROUTER, "native/src/NativeViewport.cpp",
                     "native/src/CameraPhotoIO.cpp", "new-dependency.lock"):
            with self.subTest(name=name):
                self.write(name, "changed\n")
                self.commit()
                self.assertEqual(self.push(), "full")
                if name in (CATALOG, POLICY, ROUTER):
                    self.write(name, "baseline\n")
                else:
                    (self.repo / name).unlink()
                self.commit()

    def test_removed_or_renamed_presentation_file_is_not_narrowly_audited(self):
        self.git("mv", ICONS, "native/src/WorkbenchIconsNew.cpp")
        self.commit()
        self.assertEqual(self.push(), "full")

    def test_incomplete_or_rewritten_sources_fail_to_full(self):
        self.write(UI, "changed\n")
        self.commit()
        for fields in ({"before": "0" * 40}, {"forced": True}, {"after": self.base},
                       {"before": "d" * 40}, {"ref": "refs/tags/release"}):
            with self.subTest(fields=fields):
                self.assertEqual(self.push(**fields), "full")

    def test_manual_dispatch_runs_full_even_if_the_head_is_ui_only(self):
        self.write(UI, "changed\n")
        self.commit()
        self.assertEqual(self.result("workflow_dispatch", {"inputs": {"lane": "scoped-ui"}}), "full")

    def test_known_changelog_only_uses_the_documentation_lane(self):
        self.write(DOCUMENTATION, "revised\n")
        self.commit()
        self.assertEqual(self.push(), "documentation")

    def test_pull_request_uses_the_actual_two_parent_merge_tree(self):
        self.git("checkout", "-q", "-b", "fixture")
        self.write(UI, "candidate\n")
        head = self.commit()
        self.git("checkout", "-q", "main")
        self.git("merge", "--no-ff", "-qm", "synthetic hosted merge", "fixture")
        event = {"pull_request": {"base": {"ref": "main", "sha": self.base}, "head": {"sha": head}}}
        self.assertEqual(self.result("pull_request", event), "scoped-ui")
        event["pull_request"]["base"]["sha"] = head
        self.assertEqual(self.result("pull_request", event), "full")


if __name__ == "__main__":
    unittest.main(verbosity=2)
