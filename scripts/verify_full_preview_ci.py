"""Read-only GitHub proof of actual full release jobs, never a signing or publishing step."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_native_release_gate import GitHubEvidence, ReleaseGateError  # noqa: E402


REPOSITORY = "fubukisama/GaussianSplattingWorkbench"
REPOSITORY_ID = 1286130219
WINDOWS = ".github/workflows/native-windows.yml"
EVENTS = {"push", "workflow_dispatch"}
FULL_WINDOWS = {
    "Build full Windows test binaries": ("Test native worker", "Build", "Bind compiled CTest binaries",
                                         "Upload compiled CTest binaries"),
    **{f"Full Windows CTest shard {i}/3": ("Test", "Retain full CTest shard") for i in (1, 2, 3)},
    "Full Windows acceptance": ("Check actual full Windows jobs",),
    "Upstream viewport acceptance": ("Verify actual upstream viewport behavior",),
    "Native C++ CodeQL": ("Build all native targets under CodeQL", "Analyze native C++ code"),
    "Qt 6 native preview": ("Test", "Build and verify Windows setup wizard",
                             "Verify actual downloaded package and corresponding source bytes"),
    "github-preview-installations / Setup and managed updates through their original entries":
        ("Run actual application from the original entries",),
}
COMPANIONS = {
    ".github/workflows/native-security.yml": (
        "Backend security regression", "CodeQL (python)", "CodeQL (actions)",
    ),
    ".github/workflows/windows-installer.yml": ("Windows setup acceptance",),
    ".github/workflows/native-auto-update.yml": (
        "isolated-contracts", "isolated-profile-configuration", "isolated-source-closure",
        "isolated-first-bootstrap", "isolated-trust", "isolated-update-ui",
        "isolated-developer-core", "release-policy-contracts", "isolated-stable-entry",
        "isolated-signed-automatic-ui",
    ),
}


def require(condition, code):
    if not condition:
        raise ReleaseGateError(code)


def get_workflow(api, path):
    item = api.workflow(path)
    require(item.get("path") == path and item.get("state") == "active"
            and type(item.get("id")) is int and item["id"] > 0, "preview_workflow_identity")
    return item["id"]


def actual_success(row, source, run, attempt):
    return (row.get("status") == "completed" and row.get("conclusion") == "success"
            and row.get("head_sha") == source and row.get("run_id") == run
            and row.get("run_attempt") == attempt)


def verify_run(api, run_id, path, workflow_id, source, jobs):
    run = api.run(run_id)
    attempt = run.get("run_attempt")
    require(run.get("id") == run_id and run.get("workflow_id") == workflow_id
            and run.get("path") == path and run.get("head_sha") == source
            and run.get("head_branch") == "main" and run.get("event") in EVENTS
            and run.get("repository", {}).get("id") == REPOSITORY_ID
            and run.get("head_repository", {}).get("id") == REPOSITORY_ID
            and type(attempt) is int and attempt > 0, "preview_run_identity")
    require(run.get("status") == "completed" and run.get("conclusion") == "success",
            "preview_full_run_not_success")
    rows = api.jobs(run_id, attempt)
    for name, step_names in jobs.items():
        matches = [row for row in rows if row.get("name") == name]
        require(len(matches) == 1 and actual_success(matches[0], source, run_id, attempt),
                f"preview_full_job_not_executed: {name}")
        for step_name in step_names:
            steps = [row for row in matches[0].get("steps", []) if row.get("name") == step_name]
            require(len(steps) == 1 and steps[0].get("status") == "completed"
                    and steps[0].get("conclusion") == "success",
                    f"preview_full_step_not_executed: {step_name}")
    return attempt


def verify_full_preview(source, native_run, *, evidence=None, require_main=False):
    require(isinstance(source, str) and re.fullmatch(r"[a-f0-9]{40}", source)
            and type(native_run) is int and 0 < native_run < 10**16, "preview_invalid_inputs")
    api = evidence if evidence is not None else GitHubEvidence(REPOSITORY)
    if require_main:
        require(api.main_ref().get("object", {}).get("sha") == source, "preview_main_changed")
    attempt = verify_run(api, native_run, WINDOWS, get_workflow(api, WINDOWS), source, FULL_WINDOWS)
    verified = {}
    for path, job_names in COMPANIONS.items():
        workflow_id = get_workflow(api, path)
        rows = api.workflow_runs(workflow_id, source)
        eligible = [row["id"] for row in rows
                    if row.get("head_sha") == source and row.get("head_branch") == "main"
                    and row.get("event") in EVENTS and type(row.get("id")) is int and row["id"] > 0]
        require(eligible, f"preview_missing_full_companion: {path}")
        selected = max(eligible)
        verify_run(api, selected, path, workflow_id, source, dict.fromkeys(job_names, ()))
        verified[path] = selected
    if require_main:
        require(api.main_ref().get("object", {}).get("sha") == source, "preview_main_changed")
    return {"status": "PASS_FULL_PREVIEW_CI", "sourceCommit": source, "nativeRun": native_run,
            "nativeAttempt": attempt, "companionRuns": verified}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True)
    parser.add_argument("--native-run", required=True, type=int)
    parser.add_argument("--require-main", action="store_true")
    args = parser.parse_args()
    try:
        result = verify_full_preview(args.source, args.native_run, require_main=args.require_main)
    except (ReleaseGateError, AttributeError, KeyError, TypeError) as error:
        parser.exit(2, f"Full preview acceptance rejected: {error}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
