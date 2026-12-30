"""Offline RC28 supplemental receipts. Never starts a probe, build or update."""
import argparse
import json
from pathlib import Path
import re
import runpy
import stat
import sys

# Reuse the old checker's bounded, duplicate-key rejecting local JSON reader.
base = runpy.run_path(str(Path(__file__).with_name("check_windows_acceptance.py")))
require, fields = base["require"], base["fields"]
PINS = {
    "product": ("aba4ad1540495ed7a01639a99a4bb69d1b725729", "f8c3c37128699f84707cd5cddea4a23d908e151e"),
    "test-only": ("6a15ab7aca11ae83ab4b9a59acf1ed1b2387ca79", "54daf25aa42428a2061b1b6161236bbd0a7bb6f3"),
}
PRODUCT = set(("unpackaged_rejected unsaved_layers_kept active_dirty_kept equal_length_rejected valid_restore_reopen las_cancel_no_partial "
               "las_error_no_dialog las_retry navigation_hit_miss diagnostic_default_off depth_difference_recorded ctrl_e_keyboard_export").split())
STATES = {*base["STATES"], "unknown"}
SOFTWARE = re.compile(r"llvmpipe|swiftshader|softpipe|software|basic render|gdi generic|\bwarp\b", re.I)


def check_slot(row, role, expected, used):
    keys = ("execution machineTag platform gpuKind renderer driver gpuEvidenceSha256 "
            "executableSha256 proofSha256 checks photos")
    require(type(row) is dict and row.keys() <= set(keys.split()), "machine_fields")
    execution = row.get("execution", "not_run")
    require(execution in ("executed", "not_run", "skipped", "planned", "unknown"), "execution")
    needed = PRODUCT if role == "product" else set()
    checks, photos = row.get("checks", {}), row.get("photos", [])
    require(type(checks) is dict and checks.keys() <= needed and type(photos) is list
            and len(photos) <= 12, "case_set")
    results = {k: checks.get(k, "unknown") for k in sorted(needed)}
    results.update({f"photo_{i+1:02d}": photos[i] if i < len(photos) else "unknown" for i in range(12)})
    require(all(type(s) is str and s in STATES for s in results.values()), "status")
    if execution != "executed":
        require(not {"passed", "failed"}.intersection(results.values()), "not_executed")
    gaps = []
    if execution != "executed":
        gaps.append("execution")
    for k in ("machineTag", "gpuEvidenceSha256", "proofSha256", "executableSha256"):
        value = row.get(k)
        if value is None:
            gaps.append(k)
            continue
        if k == "machineTag":
            require(type(value) is str and re.fullmatch("[0-9a-f]{32}", value), "machine_tag")
        else:
            base["digest"](value)
        if k == "executableSha256":
            require(expected is None or expected == value, "binary_mismatch")
        else:
            require(value not in used, "reused_machine_or_proof")
            used.add(value)
    require(row.get("platform") in (None, "unknown", "windows-x64"), "platform")
    require(row.get("gpuKind") in (None, "unknown", "physical", "software"), "gpu_type")
    if row.get("platform") != "windows-x64":
        gaps.append("platform")
    for key in ("renderer", "driver"):
        v = row.get(key)
        require(v is None or type(v) is str, "gpu_fields")
        if not v or v.strip().lower() in ("", "unknown", "n/a"):
            gaps.append(key)
    if row.get("gpuKind") != "physical" or SOFTWARE.search(row.get("renderer") or ""):
        gaps.append("physical_gpu")
    exceptions = {k: s for k, s in results.items() if s != "passed"}
    return dict(execution=execution, gaps=gaps, exceptions=exceptions, photoPassed=photos.count("passed"))


def check(path, role, expected):
    require(path.is_absolute() and ".." not in path.parts and not path.drive.startswith("\\\\")
            and not str(path).startswith("//"), "absolute_local_file")
    for folder in path.parents:
        info = folder.lstat()
        require(stat.S_ISDIR(info.st_mode) and not base["linked"](info), "local_directory")
    data = base["record"](path)
    fields(data, "schema role commit tree cleanWorktree machines")
    require(data["schema"] == "gsw.rc28.receipt/1" and data["role"] == role
            and (data["commit"], data["tree"]) == PINS[role], "source_or_role_mismatch")
    require(data["cleanWorktree"] is None or type(data["cleanWorktree"]) is bool, "clean_state")
    require(data["cleanWorktree"] is not False, "modified_source")
    if expected is not None:
        base["digest"](expected)
    machines = data["machines"]
    require(type(machines) is dict and machines.keys() <= {"A", "B"}, "slots")
    used = set()
    slots = {k: check_slot(machines.get(k, {}), role, expected, used) for k in ("A", "B")}
    gaps = []
    if not data["cleanWorktree"]:
        gaps.append("cleanWorktree")
    if expected is None:
        gaps.append("trusted_binary_sha256")
    if any("failed" in r["exceptions"].values() for r in slots.values()):
        code, state = 1, "failed"
    elif gaps or any(r["gaps"] or r["exceptions"] for r in slots.values()):
        code, state = 3, "unknown"
    else:
        code, state = 0, "records_complete" if role == "product" else "test_only_records_complete"
    return code, dict(status=state, slots=slots, gaps=gaps)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("receipt", type=Path)
    parser.add_argument("--test-only", action="store_true")
    parser.add_argument("--binary-sha256", help="Independent expected executable SHA-256 for this role")
    args = parser.parse_args()
    role = "test-only" if args.test_only else "product"
    try:
        code, result = check(args.receipt, role, args.binary_sha256)
    except base["Invalid"] as exc:
        code, result = 2, dict(status="invalid", reason=str(exc))
    except (OSError, TypeError, ValueError, RecursionError, OverflowError):
        code, result = 2, dict(status="invalid", reason="unreadable_or_invalid")
    print(json.dumps(dict(result, role=role, authorizesUpdate=False, hardwareVerified=False,
                          windowsAcceptance="unverified"), sort_keys=True))
    return code


if __name__ == "__main__":
    sys.exit(main())
