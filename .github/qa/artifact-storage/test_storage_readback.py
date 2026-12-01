"""Exercise the real readback CLI with an offline HTTP transport and an owned ZIP."""
from contextlib import redirect_stdout
from hashlib import sha256
import importlib.util
import io
import json
import os
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from urllib.error import HTTPError
from urllib.response import addinfourl
import zipfile


SCRIPT = Path(__file__).resolve().parents[3] / "scripts" / "read_github_actions_artifact.py"
SPEC = importlib.util.spec_from_file_location("gsw_readback", SCRIPT)
reader = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(reader)


class StorageReadback(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=os.environ.get("RUNNER_TEMP"))
        self.addCleanup(work.cleanup)
        self.out = Path(work.name) / "verified"
        payload = io.BytesIO()
        with zipfile.ZipFile(payload, "w") as archive:
            archive.writestr("payload.dat", b"original fixture contents")
        self.data = payload.getvalue()
        self.digest = sha256(self.data).hexdigest()
        self.url = "https://storage.invalid/fixture?test-signature=never-log-me"
        self.api = "https://api.github.com/repos/fixture/repo/actions/artifacts/19"
        self.env = dict(GITHUB_ACTIONS="true", RUNNER_ENVIRONMENT="github-hosted",
                        GITHUB_SERVER_URL="https://github.com", GITHUB_REPOSITORY="fixture/repo",
                        GITHUB_RUN_ID="17", GITHUB_REPOSITORY_ID="18", GITHUB_SHA="a"*40,
                        GITHUB_EVENT_NAME="push", GSW_ARTIFACT_ID="19",
                        GSW_ARTIFACT_DIGEST=self.digest, GH_TOKEN="offline-test-credential")
        self.metadata = dict(id=19, name="fixture", expired=False, digest="sha256:"+self.digest,
                             size_in_bytes=len(self.data),
                             workflow_run=dict(id=17, repository_id=18, head_sha="a"*40))

    def run_cli(self, statuses, *, body=None, oversleep=0):
        storage_calls = []
        clock = [0.0]

        def sleep(seconds):
            self.assertGreater(seconds, 0)
            clock[0] += seconds + oversleep

        def open_request(request, timeout):
            self.assertGreater(timeout, 0)
            url = request.full_url
            if url == self.api or url == self.api + "/zip":
                self.assertEqual(request.get_header("Authorization"), "Bearer offline-test-credential")
                if url == self.api:
                    return addinfourl(io.BytesIO(json.dumps(self.metadata).encode()), {}, url, 200)
                raise HTTPError(url, 302, "fixture redirect", {"Location": self.url}, io.BytesIO())
            self.assertEqual(url, self.url)
            self.assertIsNone(request.get_header("Authorization"))
            self.assertLess(len(storage_calls), len(statuses), "unexpected extra storage request")
            status = statuses[len(storage_calls)]
            storage_calls.append(status)
            if status != 200:
                raise HTTPError(url, status, "fixture storage", {}, io.BytesIO())
            return addinfourl(io.BytesIO(self.data if body is None else body), {}, url, 200)

        output = io.StringIO()
        with (patch.object(reader, "build_opener", return_value=SimpleNamespace(open=open_request)),
              patch.object(reader, "time", SimpleNamespace(monotonic=lambda: clock[0], sleep=sleep)),
              patch.dict(os.environ, self.env),
              patch.object(sys, "argv", [str(SCRIPT), "--name", "fixture", "--output", str(self.out)]),
              redirect_stdout(output)):
            result = reader.main()
        log = output.getvalue()
        self.assertNotIn("never-log-me", log)
        self.assertNotIn("offline-test-credential", log)
        if result:
            self.assertFalse(self.out.exists())
        return result, log, storage_calls

    def test_recovers_original_bytes_after_storage_503(self):
        rc, log, calls = self.run_cli([503, 200])
        self.assertEqual(rc, 0, log)
        self.assertEqual(calls, [503, 200])
        self.assertEqual((self.out / "payload.dat").read_bytes(), b"original fixture contents")
        self.assertEqual(json.loads(log.splitlines()[-1])["sha256"], self.digest)

    def test_stops_after_four_temporary_storage_errors(self):
        rc, log, calls = self.run_cli([503]*4)
        self.assertEqual(rc, 2)
        self.assertIn("artifact_http_503", log)
        self.assertEqual(len(calls), 4)

    def test_missing_or_forbidden_storage_object_is_not_retried(self):
        for code in (401, 403, 404, 410):
            with self.subTest(status=code):
                rc, log, calls = self.run_cli([code])
                self.assertEqual(rc, 2)
                self.assertIn(f"artifact_http_{code}", log)
                self.assertEqual(calls, [code])

    def test_retry_never_resets_the_total_download_deadline(self):
        rc, log, calls = self.run_cli([504], oversleep=300)
        self.assertEqual(rc, 2)
        self.assertIn("deadline", log)
        self.assertEqual(calls, [504])

    def test_recovery_does_not_accept_wrong_bytes(self):
        rc, log, calls = self.run_cli([502, 504, 200], body=b"!"*len(self.data))
        self.assertEqual(rc, 2)
        self.assertIn("artifact_archive_integrity_mismatch", log)
        self.assertEqual(calls, [502, 504, 200])


if __name__ == "__main__":
    unittest.main()
