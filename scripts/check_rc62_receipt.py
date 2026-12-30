"""RC62 two-PC record check / 双机回执核对 / 2台の記録照合. Never installs or launches."""
import argparse
import json
from pathlib import Path, PureWindowsPath
import re
import runpy
import stat
import sys

# Unmodified RC26 reader, also used by RC28. No legacy revision is repinned.
base = runpy.run_path(str(Path(__file__).with_name("check_windows_acceptance.py")))
require, digest = base["require"], base["digest"]
COMMIT = "682e83863c9ed8a8ce1d01298c4417940a4faa44"
TREE = "02cae5486e002bd246ff34acd2ecff1217a0d982"
APP = "gaussian scene workbench.exe"
LAUNCHER = "gaussian scene workbench launcher.exe"
CHECKS = ("cleanSource fullBuild signature backupRestorable rollbackReady userDataPreserved "
          "normalLaunch windows qtGui hardwareGpu training cameraLensRetry").split()
PATHS = "plannedShortcutTarget shortcutTarget plannedMainExe runningMainExe".split()
PROOFS = "backupManifestSha256 launchProofSha256 gpuProofSha256".split()
DIGESTS = PROOFS + "buildLogSha256 oldExeSha256 packageExeSha256 runningExeSha256".split()
META = "windowsVersion compiler qtVersion renderer driver".split()
SLOT = "slot machineTag sourceCommit sourceTree buildCommit buildTree platform configuration execution checks".split()
SOFTWARE = re.compile(r"llvmpipe|swiftshader|softpipe|software|basic render|gdi generic|\bwarp\b", re.I)


def read(path):
    require(path.is_absolute() and ".." not in path.parts and not path.drive.startswith("\\\\")
            and not str(path).startswith("//"), "absolute_local_file")
    for folder in path.parents:
        info = folder.lstat()
        require(stat.S_ISDIR(info.st_mode) and not base["linked"](info), "local_directory")
    return base["record"](path)


def location(value, names):
    # Compare declarations lexically. Never open or resolve a recorded Windows path.
    p = PureWindowsPath(value)
    require(p.is_absolute() and re.fullmatch("[A-Za-z]:", p.drive)
            and ".." not in p.parts and p.name.lower() in names, "exe_path")
    return p


def check(data, slot, expected):
    require(type(data) is dict and data.keys() <= set(SLOT + META + PATHS + DIGESTS + ["schema"]),
            "fields")
    require(data.get("schema") == "gsw.rc62.windows/1", "schema")
    gaps, failed = [], []
    for key, fixed in (("slot", slot), ("platform", "windows-x64"), ("sourceCommit", COMMIT),
                       ("sourceTree", TREE), ("buildCommit", COMMIT), ("buildTree", TREE)):
        if data.get(key) is None:
            gaps.append(key)
        else:
            require(data[key] == fixed, key)
    tag = data.get("machineTag")
    if tag is None:
        gaps.append("machineTag")
    else:
        require(type(tag) is str and re.fullmatch("[0-9a-f]{32}", tag), "machine_tag")
    config = data.get("configuration")
    if config is None:
        gaps.append("configuration")
    else:
        require(config in ("Release", "RelWithDebInfo", "Debug", "MinSizeRel"), "configuration")
    for key in META:
        value = data.get(key)
        require(value is None or type(value) is str, "metadata")
        if not value or value.strip().lower() in ("", "unknown", "n/a", "not_verified"):
            gaps.append(key)
    if SOFTWARE.search(data.get("renderer") or ""):
        gaps.append("physical_gpu")
    for key in DIGESTS:
        if data.get(key) is None:
            gaps.append(key)
        else:
            digest(data[key])
    if expected is None:
        gaps.append("independent_exe_sha256")
    else:
        digest(expected)
    ids = {x for x in (expected, data.get("packageExeSha256"), data.get("runningExeSha256"))
           if x is not None}
    require(len(ids) <= 1, "exe_mismatch")
    paths = {}
    for key in PATHS:
        if data.get(key) is None:
            gaps.append(key)
        else:
            paths[key] = location(data[key], (APP, LAUNCHER) if key in PATHS[:2] else (APP,))
    for left, right in (PATHS[:2], PATHS[2:]):
        if left in paths and right in paths:
            require(paths[left] == paths[right], "target_mismatch")
    target, process = paths.get("shortcutTarget"), paths.get("runningMainExe")
    if target and process and target.name.lower() == APP:
        require(target == process, "direct_shortcut_mismatch")
    execution = data.get("execution", "not_run")
    require(execution in ("executed", "not_run", "not_verified", "skipped"), "execution")
    if execution != "executed":
        gaps.append("execution")
    checks = data.get("checks", {})
    require(type(checks) is dict and checks.keys() <= set(CHECKS), "checks")
    for key in CHECKS:
        value = checks.get(key, "not_verified")
        require(value in (*base["STATES"], "not_verified"), "status")
        if value == "failed":
            failed.append(key)
        elif value != "passed":
            gaps.append(key)
        elif key in ("normalLaunch", "windows", "qtGui", "hardwareGpu", "training", "cameraLensRetry"):
            require(execution == "executed", "not_executed")
    return {"gaps": gaps, "failed": failed}


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    for name in ("a", "b"):
        parser.add_argument("--" + name, type=Path, help="Local absolute JSON path")
        parser.add_argument("--sha-" + name, help="Independent package main EXE SHA-256")
    args = parser.parse_args()
    if args.a is None and args.b is None:
        parser.error("Supply --a or --b")
    slots, seen = {}, set()
    for slot, path, expected in (("A", args.a, args.sha_a), ("B", args.b, args.sha_b)):
        if path is None:
            slots[slot] = {"gaps": ["receipt"], "failed": []}
            continue
        try:
            data = read(path)
            slots[slot] = check(data, slot, expected)
            for key in ["machineTag"] + PROOFS:
                value = data.get(key)
                if value is not None:
                    require(value not in seen, "reused_machine_or_proof")
                    seen.add(value)
        except base["Invalid"] as exc:
            slots[slot] = {"invalid": str(exc)}
        except (OSError, TypeError, ValueError, RecursionError, OverflowError):
            slots[slot] = {"invalid": "unreadable_or_invalid"}
    code = (2 if any("invalid" in row for row in slots.values()) else
            1 if any(row["failed"] for row in slots.values()) else
            3 if any(row["gaps"] for row in slots.values()) else 0)
    print(json.dumps(dict(status=("records_complete", "failed", "invalid", "not_verified")[code],
                          slots=slots, installation="not_verified", windowsAcceptance="not_verified",
                          hardwareVerified=False, authorizesUpdate=False), sort_keys=True))
    return code


if __name__ == "__main__":
    sys.exit(main())
