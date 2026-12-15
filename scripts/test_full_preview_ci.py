"""A scoped run can be successful without being evidence for a public release."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_full_preview_ci import verify_full_preview


SOURCE = "a" * 40
REPO_ID = 1286130219
WINDOWS = ".github/workflows/native-windows.yml"
SECURITY = ".github/workflows/native-security.yml"
INSTALLER = ".github/workflows/windows-installer.yml"
UPDATE = ".github/workflows/native-auto-update.yml"


def good_steps(*names):
    return [{"name": name, "status": "completed", "conclusion": "success"} for name in names]


class GitHubFixture:
    """Fake the remote provider, keeping the admission code and all decisions real."""
    def __init__(self):
        self.paths = {21: WINDOWS, 22: SECURITY, 23: INSTALLER, 24: UPDATE}
        self.runs = {
            n: {"id": n, "workflow_id": n, "path": path, "status": "completed", "conclusion": "success",
                "head_sha": SOURCE, "head_branch": "main", "run_attempt": 2, "event": "workflow_dispatch",
                "repository": {"id": REPO_ID}, "head_repository": {"id": REPO_ID}}
            for n, path in self.paths.items()
        }
        self.rows = {
            21: [
                self.job(21, "Upstream viewport acceptance", "Verify actual upstream viewport behavior"),
                self.job(21, "Native C++ CodeQL", "Build all native targets under CodeQL", "Analyze native C++ code"),
                self.job(21, "Qt 6 native preview", "Test", "Build and verify Windows setup wizard",
                         "Verify actual downloaded package and corresponding source bytes"),
                self.job(21, "github-preview-installations / Setup and managed updates through their original entries",
                         "Run actual application from the original entries"),
                self.job(21, "Build full Windows test binaries", "Test native worker", "Build",
                         "Bind compiled CTest binaries", "Upload compiled CTest binaries"),
                *[self.job(21, f"Full Windows CTest shard {i}/3", "Test", "Retain full CTest shard")
                  for i in (1, 2, 3)],
                self.job(21, "Full Windows acceptance", "Check actual full Windows jobs"),
            ],
            22: [self.job(22, name) for name in ("Backend security regression", "CodeQL (python)", "CodeQL (actions)")],
            23: [self.job(23, "Windows setup acceptance")],
            24: [self.job(24, name) for name in (
                "isolated-contracts", "isolated-profile-configuration", "isolated-source-closure",
                "isolated-first-bootstrap", "isolated-trust", "isolated-update-ui",
                "isolated-developer-core", "release-policy-contracts", "isolated-stable-entry",
                "isolated-signed-automatic-ui",
            )],
        }

    @staticmethod
    def job(run, name, *steps):
        return {"name": name, "status": "completed", "conclusion": "success", "head_sha": SOURCE,
                "run_id": run, "run_attempt": 2, "steps": good_steps(*steps)}

    def workflow(self, path):
        return {"id": next(key for key, value in self.paths.items() if value == path), "state": "active", "path": path}

    def workflow_runs(self, workflow_id, sha):
        return [self.runs[workflow_id]] if sha == SOURCE else []

    def run(self, run_id):
        return self.runs[run_id]

    def jobs(self, run_id, attempt):
        return self.rows[run_id] if attempt == 2 else []

    def main_ref(self):
        return {"object": {"sha": SOURCE}}


class PublicAdmissionTests(unittest.TestCase):
    def test_real_full_manual_run_and_exact_companions_are_eligible(self):
        proof = verify_full_preview(SOURCE, 21, evidence=GitHubFixture(), require_main=True)
        self.assertEqual(proof["nativeRun"], 21)
        self.assertEqual(proof["sourceCommit"], SOURCE)

    def test_scoped_green_run_is_not_a_release_producer(self):
        api = GitHubFixture()
        api.rows[21][2]["name"] = "Qt 6 scoped UI preview"
        for job in api.rows[21][:2]:
            job["conclusion"] = "skipped"
        with self.assertRaisesRegex(ValueError, "full_job_not_executed"):
            verify_full_preview(SOURCE, 21, evidence=api)

    def test_full_job_cannot_substitute_for_skipped_full_test_step(self):
        api = GitHubFixture()
        api.rows[21][2]["steps"][0]["conclusion"] = "skipped"
        with self.assertRaisesRegex(ValueError, "full_step_not_executed"):
            verify_full_preview(SOURCE, 21, evidence=api)

    def test_earlier_attempt_or_other_commit_is_not_full_evidence(self):
        for field, value in (("run_attempt", 1), ("head_sha", "b" * 40)):
            api = GitHubFixture()
            api.rows[21][3][field] = value
            with self.assertRaisesRegex(ValueError, "full_job_not_executed"):
                verify_full_preview(SOURCE, 21, evidence=api)

    def test_successful_packaging_is_not_a_substitute_for_a_full_ctest_partition(self):
        for number in (1, 2, 3):
            api = GitHubFixture()
            shard = next(j for j in api.rows[21] if j["name"] == f"Full Windows CTest shard {number}/3")
            shard["steps"][0]["conclusion"] = "skipped"
            with self.subTest(number=number), self.assertRaisesRegex(ValueError, "full_step_not_executed"):
                verify_full_preview(SOURCE, 21, evidence=api)

    def test_standalone_first_install_is_not_all_update_acceptance(self):
        api = GitHubFixture()
        api.rows[24] = [row for row in api.rows[24] if row["name"] == "isolated-first-bootstrap"]
        with self.assertRaisesRegex(ValueError, "full_job_not_executed"):
            verify_full_preview(SOURCE, 21, evidence=api)

    def test_non_main_or_older_source_cannot_prepare_a_new_release(self):
        api = GitHubFixture()
        api.main_ref = lambda: {"object": {"sha": "b" * 40}}
        with self.assertRaisesRegex(ValueError, "preview_main_changed"):
            verify_full_preview(SOURCE, 21, evidence=api, require_main=True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
