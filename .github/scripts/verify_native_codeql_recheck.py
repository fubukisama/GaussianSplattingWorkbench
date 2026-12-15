"""Bind a manual CodeQL-only retry to the app and passed jobs of a failed Windows run."""

from datetime import datetime
import json
import os
from pathlib import Path
import re
import subprocess
import sys

REPO = "fubukisama/GaussianSplattingWorkbench"
REPO_ID = 1286130219
OWNER_ID = "237571720"
WORKFLOW = ".github/workflows/native-windows.yml"
CONTROL_PATHS = {WORKFLOW, ".github/scripts/verify_native_codeql_recheck.py"}
CODEQL_JOB = "Native C++ CodeQL"
AGGREGATE = "Full Windows acceptance"
RECHECK_CONTEXT = "Bind retained Windows checks to the exact CodeQL source"
RECHECK_AGGREGATE = "Full Windows acceptance (exact-source CodeQL recheck)"
BUILD_STEP = "Build all native targets under CodeQL"
ANALYZE_STEP = "Analyze native C++ code"
TIMEOUT_ANNOTATION = f"The action '{BUILD_STEP}' has timed out after 75 minutes."
PASSED_STEPS = {
    "scope / Classify exact native change": {"Verify routing and release proof contracts"},
    "Upstream viewport shard 1/3": {"Run actual upstream viewport shard", "Upload actual viewport shard proof"},
    "Upstream viewport shard 2/3": {"Verify reconstruction review and source-camera navigation",
                                   "Run actual upstream viewport shard", "Upload actual viewport shard proof"},
    "Upstream viewport shard 3/3": {"Run actual upstream viewport shard", "Upload actual viewport shard proof"},
    "Upstream viewport acceptance": {"Read same-attempt viewport proof", "Verify actual upstream viewport behavior"},
    "Build full Windows test binaries": {"Test native worker", "Build", "Bind compiled CTest binaries",
                                         "Upload compiled CTest binaries"},
    **{f"Full Windows CTest shard {i}/3": {"Test", "Retain full CTest shard"} for i in (1, 2, 3)},
    "Qt 6 native preview": {"Read exact full CTest results", "Test", "Build and verify Windows setup wizard",
                            "Verify managed update publication and stable entry points",
                            "Verify actual downloaded package and corresponding source bytes"},
    "github-preview-installations / Setup and managed updates through their original entries":
        {"Download the tested portable artifact by immutable ID", "Download the tested Setup artifact by immutable ID",
         "Run actual application from the original entries"},
}
REQUIRED_ARTIFACTS = {
    "Gaussian-Scene-Workbench-0.3.1-native-preview-win-x64",
    "Gaussian-Scene-Workbench-windows-x64-setup", "native-artifact-roundtrip-receipts",
    "native-full-test-evidence", "installed-github-preview-evidence", "native-upstream-viewport-coverage-1",
}
COMPANION_WORKFLOWS = {
    ".github/workflows/native-security.yml", ".github/workflows/native-auto-update.yml",
    ".github/workflows/native-update-engine.yml", ".github/workflows/windows-installer.yml",
    ".github/workflows/documentation.yml",
}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def api(path):
    return json.loads(subprocess.check_output(["gh", "api", "--hostname", "github.com",
                                               f"repos/{REPO}/{path}"], timeout=20))


def oid(value):
    require(bool(re.fullmatch(r"[0-9a-f]{40}", value)), "invalid Git object identity")
    return value


def number(value):
    require(bool(re.fullmatch(r"[1-9][0-9]{0,15}", value)), "invalid workflow run ID")
    return int(value)


def inventory(path, key):
    data = api(path)
    require(len(data[key]) == data["total_count"], f"incomplete {key} inventory")
    return data[key]


def matching_run(run, source, event, path=WORKFLOW):
    return (run["head_sha"], run["head_branch"], run["event"], run["path"], run["run_attempt"],
            run["repository"]["id"], run["head_repository"]["id"]) == (source, "main", event, path, 1, REPO_ID, REPO_ID)


def jobs(run, source):
    entries = inventory(f"actions/runs/{run}/attempts/1/jobs?per_page=100", "jobs")
    require(all((j["run_id"], j["head_sha"], j["run_attempt"]) == (run, source, 1) for j in entries),
            "job provenance mismatch")
    named = {j["name"]: j for j in entries}
    require(len(named) == len(entries), "ambiguous job names")
    return named


def steps(job):
    return {step["name"]: step["conclusion"] for step in job["steps"] if step["status"] == "completed"}


def original_proof(run, control, live_control=None):
    old = api(f"actions/runs/{run}")
    source = oid(old["head_sha"])
    require(matching_run(old, source, "push") and (old["status"], old["conclusion"]) == ("completed", "failure"),
            "expected a previous failed first-attempt main Windows run")
    require(api("git/ref/heads/main")["object"]["sha"] == (live_control or control), "live main changed during the retry")
    tree = oid(api(f"git/commits/{source}")["tree"]["sha"])
    if control != source:
        child = api(f"git/commits/{control}")
        require([p["sha"] for p in child["parents"]] == [source], "control is not an immediate child of the app source")
        diff = api(f"compare/{source}...{control}")
        require(diff["total_commits"] == 1 and {f["filename"] for f in diff["files"]} <= CONTROL_PATHS
                and bool(diff["files"]) and all(f["status"] in {"added", "modified"} for f in diff["files"]),
                "recheck would cross application, packaging or other workflow changes")
    retained = jobs(run, source)
    require(set(retained) == set(PASSED_STEPS) | {CODEQL_JOB, AGGREGATE}, "previous full job inventory differs")
    for name, needed in PASSED_STEPS.items():
        job = retained[name]
        require((job["status"], job["conclusion"]) == ("completed", "success")
                and needed <= {n for n, s in steps(job).items() if s == "success"}, f"missing previous pass: {name}")
    for name in (CODEQL_JOB, AGGREGATE):
        require((retained[name]["status"], retained[name]["conclusion"]) == ("completed", "failure"),
                f"original {name} did not record the expected failure")
    previous_codeql = steps(retained[CODEQL_JOB])
    require(previous_codeql.get(BUILD_STEP) == "failure" and previous_codeql.get(ANALYZE_STEP) == "skipped",
            "the previous failure was not before CodeQL analysis")
    annotations = api(f"check-runs/{retained[CODEQL_JOB]['id']}/annotations?per_page=100")
    require(any(a["annotation_level"] == "failure" and a["message"] == TIMEOUT_ANNOTATION for a in annotations),
            "no exact runner annotation for the original 75-minute timeout")
    seen = {}
    for row in inventory(f"actions/runs?head_sha={source}&per_page=100", "workflow_runs"):
        name = row["path"]
        if name not in COMPANION_WORKFLOWS:
            continue
        require(name not in seen and matching_run(row, source, "push", name)
                and (row["status"], row["conclusion"]) == ("completed", "success"),
                f"retained companion workflow failed or was ambiguous: {name}")
        seen[name] = row["id"]
    require(set(seen) == COMPANION_WORKFLOWS, "missing retained companion workflows")
    checks = inventory(f"commits/{source}/check-runs?filter=latest&per_page=100", "check_runs")
    known_bad = {retained[n]["id"] for n in (CODEQL_JOB, AGGREGATE)}
    require(len(checks) >= 26 and {c["id"] for c in checks if c["conclusion"] != "success"} == known_bad
            and all(c["head_sha"] == source and c["status"] == "completed" for c in checks),
            "there is another nonpassing or missing check on the app source")
    old_status = api(f"commits/{source}/status?per_page=100")
    require(old_status["sha"] == source and len(old_status["statuses"]) == old_status["total_count"]
            and all(s["state"] == "success" for s in old_status["statuses"]), "another legacy status did not pass")
    saved = {}
    for a in inventory(f"actions/runs/{run}/artifacts?per_page=100", "artifacts"):
        name = a["name"]
        if name not in REQUIRED_ARTIFACTS:
            continue
        require(name not in saved and not a["expired"] and a["size_in_bytes"] > 0
                and bool(re.fullmatch(r"sha256:[0-9a-f]{64}", a["digest"])), f"incomplete or duplicate artifact: {name}")
        saved[name] = {key: a[key] for key in ("id", "digest", "size_in_bytes")}
    require(set(saved) == REQUIRED_ARTIFACTS, "missing retained Windows test or package artifacts")
    return {"sourceCommit": source, "sourceTree": tree, "originalWindowsRun": run,
            "originalWindowsConclusion": "failure", "previousCodeQLJob": retained[CODEQL_JOB]["id"],
            "previousAggregateJob": retained[AGGREGATE]["id"],
            "passedWindowsJobs": {name: retained[name]["id"] for name in PASSED_STEPS},
            "companionRuns": seen, "independentCheckCount": len(checks), "artifacts": saved}


def presentation_successor(control, live_control):
    if live_control == control:
        return []
    diff = api(f"compare/{control}...{live_control}")
    files = diff["files"]
    require(diff["status"] == "ahead" and diff["merge_base_commit"]["sha"] == control
            and 1 <= diff["total_commits"] <= 8 and 1 <= len(files) <= 48,
            "the scan workflow does not have a bounded presentation-only successor")
    def allowed(path):
        return (path in CONTROL_PATHS or path in {"README.md", "README.zh-CN.md", "README.ja.md"}
                or re.fullmatch(r"docs/(?:images|media)/[a-zA-Z0-9_.-]+\.(?:md|json|png|gif|svg|mp4|srt)", path))
    require(all(row["status"] in {"added", "modified"} and allowed(row["filename"]) for row in files),
            "another app/build/package file changed after the exact scan was started")
    return sorted(row["filename"] for row in files)


def confirm_scan(receipt, control, current, sarif):
    source = receipt["sourceCommit"]
    run = api(f"actions/runs/{current}")
    require(matching_run(run, control, "workflow_dispatch"), "retry workflow provenance mismatch")
    executed = jobs(current, control)
    codeql = executed[CODEQL_JOB]
    require(executed[RECHECK_CONTEXT]["conclusion"] == "success" and
            {n for n, j in executed.items() if j["conclusion"] != "skipped"} <= {
                    RECHECK_CONTEXT, CODEQL_JOB, RECHECK_AGGREGATE},
            "the targeted run was not restricted to CodeQL and read-only verification")
    require((codeql["status"], codeql["conclusion"]) == ("completed", "success")
            and all(steps(codeql).get(name) == "success" for name in (
                    "Verify exact CodeQL retry checkout", BUILD_STEP, ANALYZE_STEP)),
            "the actual exact CodeQL retry did not analyze the app")
    if sarif is None:
        # The original verification job could not receive a green status after
        # main advanced. Locate only the exact analysis uploaded during this
        # successful CodeQL job's Analyze step, never an earlier analysis.
        require(run["status"] == "completed", "previous targeted CodeQL workflow is still running")
        [step] = [s for s in codeql["steps"] if s["name"] == ANALYZE_STEP]
        stamp = lambda iso: datetime.fromisoformat(iso.replace("Z", "+00:00"))
        rows = api("code-scanning/analyses?ref=refs%2Fheads%2Fmain&per_page=100")
        [candidate] = [a for a in rows if a["commit_sha"] == source and a["tool"]["name"] == "CodeQL"
                       and a["category"] == "/native/c-cpp" and a["analysis_key"] == WORKFLOW + ":native-codeql"
                       and stamp(step["started_at"]) <= stamp(a["created_at"]) <= stamp(step["completed_at"])]
        sarif = candidate["sarif_id"]
    require(bool(re.fullmatch(r"[0-9a-fA-F-]{36}", sarif)), "missing processed CodeQL SARIF identity")
    # Query the processed submission, not whichever scan happened to finish last.
    processed = api(f"code-scanning/sarifs/{sarif}")
    require(processed["processing_status"] == "complete" and not processed.get("errors"), "SARIF processing failed")
    rows = api(f"code-scanning/analyses?sarif_id={sarif}&per_page=100")
    [scan] = [a for a in rows if a["sarif_id"] == sarif and a["tool"]["name"] == "CodeQL"
              and a["category"] == "/native/c-cpp" and a["analysis_key"] == WORKFLOW + ":native-codeql"]
    require(scan["commit_sha"] == source and scan["ref"] == "refs/heads/main" and not scan["error"]
            and scan["rules_count"] > 0, "processed scan is not for the app commit or validated query category")
    return {"targetedRun": current, "codeqlJob": codeql["id"], "sarifId": sarif,
            "codeqlAnalysisId": scan["id"], "rulesCount": scan["rules_count"], "resultsCount": scan["results_count"],
            "codeqlSourceCommit": scan["commit_sha"], "fullWindowsChecksRecovered": True}


def main():
    [mode] = sys.argv[1:]
    require(mode in {"admit", "seal"}, "unsupported operation")
    env = os.environ
    require(env.get("GITHUB_REPOSITORY") == REPO and env.get("GITHUB_REPOSITORY_ID") == str(REPO_ID)
            and env.get("GITHUB_EVENT_NAME") == "workflow_dispatch" and env.get("GITHUB_ACTOR_ID") == OWNER_ID
            and env.get("GITHUB_REF") == "refs/heads/main" and env.get("GITHUB_RUN_ATTEMPT") == "1",
            "this retry requires an owner-dispatched first attempt on the canonical main")
    control = oid(env["GITHUB_SHA"])
    original = number(env["GSW_CODEQL_RECHECK_RUN"])
    sealed_from = env.get("GSW_CODEQL_EVIDENCE_RUN", "")
    if sealed_from:
        require(mode == "seal", "verification-only input must never start another CodeQL build")
        scan_run = number(sealed_from)
        scan_control = oid(api(f"actions/runs/{scan_run}")["head_sha"])
        presentation = presentation_successor(scan_control, control)
        receipt = original_proof(original, scan_control, control)
    else:
        scan_run = number(env["GITHUB_RUN_ID"])
        scan_control = control
        presentation = []
        receipt = original_proof(original, control)
    if mode == "admit":
        with Path(env["GITHUB_OUTPUT"]).open("a", encoding="utf-8") as out:
            print("source=" + receipt["sourceCommit"], file=out)
            print("tree=" + receipt["sourceTree"], file=out)
        print("Previously passed Windows jobs and exact app source bound:", receipt["sourceCommit"])
    else:
        sarif = None if sealed_from else env["GSW_RECHECK_SARIF_ID"]
        result = {**receipt, **confirm_scan(receipt, scan_control, scan_run, sarif), "controlCommit": scan_control,
                  "evidenceRun": number(env["GITHUB_RUN_ID"]), "evidenceControlCommit": control,
                  "preservedPresentationOrEvidencePaths": presentation,
                  "schema": "gsw.exact_source_codeql_recheck/1", "publicReleaseAcceptance": False}
        root = Path(env["RUNNER_TEMP"]) / "gsw-codeql-recheck"
        root.mkdir(exist_ok=False)
        with (root / "full-windows-recheck.json").open("x", encoding="utf-8") as out:
            json.dump(result, out, indent=2)
        print("Full Windows checks now covered for exact app source:", receipt["sourceCommit"])


if __name__ == "__main__":
    main()
