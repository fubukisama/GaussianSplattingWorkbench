"""Offline consistency check for two independent Windows QA records.

Standard library only. Read the named files in an explicit, local, synthetic
fixture directory. Never run a candidate, unpack a file or authorize updates.
"""
import hashlib
import json
from pathlib import Path
import re
import stat
import sys


CORE = {
    "workspace": "desktop_gpu zh_CN en_US ja_JP save_as_cancel move_reopen original_hashes",
    "history": "short_copy_rejected unsaved_kept save_blocked restore_retry",
    "units": "source_cm fitted_0_02 conflict_warning dimension_report",
    "scans": "e57_pose_once raw_intensity missing_vs_zero rgb_roundtrip ptx_metres_cells",
    "navigation": "hidden_active_fit wheel_preserved home_reset edited_reopen",
    "ctrl_e": "keyboard " + " ".join(f"{lang}_west_{ext}"
                                    for lang in ("zh_CN", "en_US", "ja_JP")
                                    for ext in ("ply", "las", "laz")),
    "geometry": "readonly_legacy role_mismatch cancel_preserves moved_replay rmse_0_125 distances",
    "image_pairs": "changed_pairs_blocked refresh_required split_count mask_metrics saved_compare",
}
RC25_EXTRA = {
    "group_move": "both_1mm both_5mm m_cm_either_active one_undo redo_both save_reopen",
    "restore_inspector": "zh_CN en_US ja_JP exported_pose",
    "desktop_scale": ("size_1366_768_100 size_1366_768_125 size_1920_1080_100 size_1920_1080_150 "
                      "buttons_reachable observation_csv zh_warning_first zh_warning_repeat active_layer_kept"),
    "camera_boundary": "external_absent internal_preserved save_as_cancel no_external_copy reopen_clean",
    "near_vertical": "up_pole down_pole image_up optical_center cpu_m_cm restore_view",
}

RC26_EXTRA = {
    "review_helpers": "zh_CN en_US ja_JP close_during_check restart_isolated release_after_exit no_late_result",
    "scan_cancel": ("e57_click ptx_click progress_stays_closed no_partial_station old_state_kept "
                    "completed_file_kept save_close_reopen retry"),
    "orbit_center": "nearest_pixel depth_tie hidden_layer order_swap active_kept large_offset save_reopen",
    "photo_review": " ".join(f"photo_{i:02d}" for i in range(1, 13)),
    "depth_writeback": ("same_pixel eye_position metric_writeback centimetre_writeback "
                        "numeric_delta frozen_tolerance"),
}
# Historical Linux observations cannot be dismissed by a Windows evidence file.
RC26_OPEN_ISSUES = {
    "photoChecks": {"rc25Passed": 8, "rc26Passed": 8, "totalEach": 12, "existingFailuresEach": 4},
    "ptxUnconfirmedClicksExcluded": 5,
    "orbitDepth": {"distanceMetresApprox": 100, "mVsCmDeltaMmApprox": 48.8},
}

# Never infer inclusion from a label, a public preview version or a branch tip.
# Append new verified commit/tree pairs with their cumulative extra requirements.
REVISIONS = {
    "RC24": ("82c7703e841ef04595f4ebb3e1c43f4948212c1b",
             "9fdb39bd592d8b5a93109d04d9cc18fb7fc81f2b", {}),
    "RC25": ("c1ecc7314d89408c9c73b1357ef0ccd0718c380b",
             "00d24022ed532850249fed2dc6dbe0d5add1b24f", RC25_EXTRA),
    "RC26": ("a31f9bbcc05b48abb639d8768d6861ca0ab2be2f",
             "f174a35d047768472ec3904de62644315e132967", RC25_EXTRA | RC26_EXTRA),
}
STATES = ("failed", "not_run", "skipped", "passed")
LIMIT = 256 * 1024


class Invalid(ValueError):
    def __init__(self, reason, filename=None):
        super().__init__(reason)
        self.filename = filename


def require(ok, reason, filename=None):
    if not ok:
        raise Invalid(reason, filename)


def unique(pairs):
    obj = dict(pairs)
    require(len(obj) == len(pairs), "duplicate_key")
    return obj


def fields(obj, keys):
    require(type(obj) is dict and set(obj) == set(keys.split()), "fields")


def local_file(path):
    try:
        info = path.lstat()
    except OSError:
        raise Invalid("missing_or_unreadable", path.name) from None
    require(stat.S_ISREG(info.st_mode) and not linked(info), "regular_file_required", path.name)


def linked(info):
    return stat.S_ISLNK(info.st_mode) or bool(
        getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT)


def digest(value):
    require(isinstance(value, str) and re.fullmatch("[0-9a-f]{64}", value), "sha256")
    return value


def verify_bytes(path, expected):
    digest(expected)
    local_file(path)
    h = hashlib.sha256()
    with path.open("rb") as fp:
        for chunk in iter(lambda: fp.read(65536), b""):
            h.update(chunk)
    require(path.stat().st_size and h.hexdigest() == expected, "file_mismatch", path.name)


def record(path, expected=None):
    local_file(path)
    with path.open("rb") as fp:
        data = fp.read(LIMIT + 1)
    require(len(data) <= LIMIT, "record_size", path.name)
    if expected is not None:
        require(hashlib.sha256(data).hexdigest() == digest(expected), "record_mismatch", path.name)
    try:
        return json.loads(data.decode("utf-8-sig"), object_pairs_hook=unique)
    except Invalid as error:
        raise Invalid(str(error), path.name) from None
    except (ValueError, RecursionError):
        raise Invalid("bad_json", path.name) from None


def validate_plan(root, pin, target):
    plan = record(root / "plan.json", digest(pin))
    fields(plan, "schema rc sourceCommit sourceTree compiledExecutableSha256 cases")
    require(plan["schema"] == "gsw.windows_plan/1" and plan["rc"] in REVISIONS, "unknown_plan")
    require(plan["rc"] == target, "target_mismatch")
    commit, tree, extra = REVISIONS[target]
    require((plan["sourceCommit"], plan["sourceTree"]) == (commit, tree), "revision")
    verify_bytes(root / "workbench.bin", plan["compiledExecutableSha256"])
    cases = plan["cases"]
    require(not (CORE.keys() & extra.keys() or RC25_EXTRA.keys() & RC26_EXTRA.keys()), "overlapping_policy")
    required = CORE | extra
    require(isinstance(cases, dict) and set(cases) == set(required), "case_set")
    projects = set()
    for name, checks in required.items():
        item = cases[name]
        fields(item, "projectSha256 inputsSha256 checks")
        require(item["checks"] == checks.split(), "check_list")
        require(digest(item["projectSha256"]) not in projects, "shared_project")
        projects.add(item["projectSha256"])
        verify_bytes(root / (name + ".gsw"), item["projectSha256"])
        verify_bytes(root / (name + ".inputs.zip"), item["inputsSha256"])
    return plan


def machine(root, slot, plan, pin, runs, outstanding):
    # Names come exclusively from the registered cases and two fixed slots.
    path = root / (slot + ".json")
    output = {key: "not_run" for key in plan["cases"]}
    try:
        path.lstat()
    except FileNotFoundError:
        return output
    run = record(path)
    fields(run, "schema slot platform runId planSha256 sourceCommit sourceTree compiledExecutableSha256 cases")
    require(run["schema"] == "gsw.windows_run/1" and run["slot"] == slot
            and run["platform"] == "windows-x64" and run["planSha256"] == pin, "run_binding")
    for key in ("sourceCommit", "sourceTree", "compiledExecutableSha256"):
        require(run[key] == plan[key], "candidate_mismatch")
    tag = run["runId"]
    require(isinstance(tag, str) and re.fullmatch("[0-9a-f]{32}", tag) and tag not in runs, "run_id")
    runs.add(tag)
    require(isinstance(run["cases"], dict) and set(run["cases"]) <= set(output), "case_index")
    for name in output:
        if name not in run["cases"]:
            continue
        prefix = slot + "-" + name
        case = record(root / (prefix + ".json"), digest(run["cases"][name]))
        fields(case, "schema slot runId planSha256 case projectSha256 inputsSha256 checks proofSha256")
        require(case["schema"] == "gsw.windows_case/1" and case["slot"] == slot
                and case["runId"] == tag and case["case"] == name and case["planSha256"] == pin,
                "case_binding")
        expected = plan["cases"][name]
        for key in ("projectSha256", "inputsSha256"):
            require(case[key] == expected[key], "fixture_mismatch")
        checks = case["checks"]
        require(isinstance(checks, dict) and set(checks) == set(expected["checks"])
                and all(v in STATES for v in checks.values()), "check_status")
        verify_bytes(root / (prefix + ".proof"), case["proofSha256"])
        for key, status in checks.items():
            if status != "passed":
                outstanding[f"{prefix}.{key}"] = status
        output[name] = next(state for state in STATES if state in checks.values())
    return output


def check(directory, pin, target="RC24"):
    # Preserve existing two-argument RC24 calls. Never infer a new target from the records.
    require(target in REVISIONS, "unknown_target")
    root = Path(directory)
    require(root.is_absolute() and root != root.parent and ".." not in root.parts
            and not root.drive.startswith("\\\\") and not str(root).startswith("//"), "local_directory")
    for folder in (*reversed(root.parents), root):
        info = folder.lstat()
        require(stat.S_ISDIR(info.st_mode) and not linked(info), "directory_link")
    plan = validate_plan(root, pin, target)
    runs = set()
    outstanding = {}
    slots = {slot: machine(root, slot, plan, pin, runs, outstanding) for slot in ("A", "B")}
    states = {s for result in slots.values() for s in result.values()}
    if "failed" in states:
        status, code = "failed", 1
    elif states == {"passed"}:
        status, code = "records_complete", 0
    else:
        status, code = "incomplete", 3
    return code, {"status": status, "rc": plan["rc"], "planSha256": pin,
                  "sourceCommit": plan["sourceCommit"], "sourceTree": plan["sourceTree"], "slots": slots,
                  "reportedExceptions": outstanding}


def main(args):
    try:
        require(len(args) in (2, 3),
                "usage check_windows_acceptance.py ABSOLUTE_DIRECTORY TRUSTED_PLAN_SHA256 [RC24|RC25|RC26]")
        code, result = check(*args)
    except Invalid as error:
        code, result = 2, {"status": "invalid", "reason": str(error)}
        if error.filename:
            result["file"] = error.filename
    except (OSError, ValueError, TypeError, RecursionError, OverflowError):
        code, result = 2, {"status": "invalid", "reason": "missing_unreadable_or_bad_record"}
    if len(args) == 3 and args[2] == "RC26":
        result["openLinuxIssues"] = RC26_OPEN_ISSUES
    print(json.dumps(dict(result, authorizesUpdate=False), sort_keys=True))
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
