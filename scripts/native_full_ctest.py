"""Split the complete Release CTest inventory across isolated hosted desktops.

The producer owns the compiled bytes. Every consumer configures its own CMake
paths, checks the same discovery and timeout inventory, and uses those bytes.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parent))
from native_viewport_shards import check_junit, selector  # noqa: E402

COUNT = 3
BUILD = Path("native/build-ci")
RELEASE = BUILD / "Release"
APP = "Gaussian Scene Workbench.exe"
CTEST = ["ctest", "--test-dir", str(BUILD), "-C", "Release", "--no-tests=error"]


def require(ok, message):
    if not ok:
        raise ValueError(message)


def costs():
    weights = {}
    for row in Path(__file__).with_name("native_full_ctest_costs.txt").read_text(encoding="utf-8").splitlines():
        if row and not row.startswith("#"):
            name, weight = row.split()
            require(name not in weights and int(weight) > 0, f"invalid baseline: {name}")
            weights[name] = int(weight)
    require(len(weights) == 195, "incomplete Windows baseline")
    return weights


def plan(names):
    weights = costs()
    require(len(names) == len(set(names)), "duplicate CTest name")
    missing = weights.keys() - set(names)
    require(not missing, f"required CTest cases missing: {sorted(missing)}")
    # Keep the capture and its pixel reader together. Discovery below catches
    # any future CTest fixture expansion that crosses a partition boundary.
    groups = {}
    for name in sorted(names):
        key = "native_ui_clarity_capture" if name == "native_ui_clarity_edges" else name
        groups.setdefault(key, []).append(name)
    parts = [[] for _ in range(COUNT)]
    loads = [0] * COUNT
    work = [(sum(weights.get(n, 10) for n in group), group) for group in groups.values()]
    for seconds, group in sorted(work, key=lambda item: (-item[0], item[1])):
        index = min(range(COUNT), key=loads.__getitem__)
        parts[index].extend(group)
        loads[index] += seconds
    return [sorted(p) for p in parts]


def verify(root, identity, names):
    expected = plan(names)
    dirs = [f"native-full-ctest-{identity['attempt']}-{i}" for i in range(1, COUNT + 1)]
    require(sorted(p.name for p in root.iterdir()) == dirs, "wrong full CTest receipt directories")
    executed, starts, finishes = [], [], []
    for i, (folder, part) in enumerate(zip(dirs, expected), 1):
        # The shard upload includes full-shard/ and build-ci/ diagnostics
        # under the same native/ parent.
        directory = root / folder / "full-shard"
        binding = json.loads((directory / "binding.json").read_text(encoding="utf-8"))
        start, end = binding.pop("started", None), binding.pop("finished", None)
        require(type(start) is int and type(end) is int and 0 < start <= end, "bad CTest interval")
        starts.append(start)
        finishes.append(end)
        require(binding == {**identity, "shard": i}, f"stale or foreign CTest shard: {folder}")
        executed.extend(check_junit(directory / "results.xml", part))
    require(sorted(executed) == sorted(names), "not an exact partition of all CTest cases")
    elapsed = max(finishes) - min(starts)
    require(elapsed <= 50 * 60, "combined full suite exceeded the 50-minute limit")
    return {**identity, "passed": len(executed), "shardCounts": list(map(len, expected)),
            "wallSeconds": elapsed, "cases": sorted(executed)}


def inventory(selection=()):
    raw = subprocess.check_output([*CTEST, "--show-only=json-v1", *selection], encoding="utf-8")
    tests = json.loads(raw)["tests"]
    result = {}
    for test in tests:
        name = test["name"]
        require(name not in result and re.fullmatch("[A-Za-z0-9_]+", name), f"bad test name: {name}")
        props = {p["name"]: p["value"] for p in test.get("properties", [])}
        require(not props.get("DISABLED") and test.get("command"), f"unavailable test: {name}")
        result[name] = {k: props[k] for k in ("TIMEOUT", "RUN_SERIAL", "FIXTURES_SETUP",
                                              "FIXTURES_REQUIRED", "FIXTURES_CLEANUP") if k in props}
    return result


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def binaries(root):
    return {p.name: digest(p) for p in root.iterdir()
            if p.is_file() and p.suffix.lower() in {".exe", ".dll"}}


def save(path, record):
    with path.open("x", encoding="utf-8") as stream:
        json.dump(record, stream, indent=2, sort_keys=True)


def pack(root, identity):
    catalog = inventory()
    parts = plan(catalog)
    files = binaries(RELEASE)
    required = {APP, "Gaussian Scene Workbench Launcher.exe", "GSW GitHub Preview Update.exe",
                "gsw_native_shortcut_fixture.exe", "gsw_process_output_fixture.exe"}
    require(required <= files.keys(), f"missing native targets: {required - files.keys()}")
    root.mkdir(parents=True, exist_ok=False)
    for name in files:
        shutil.copyfile(RELEASE / name, root / name)
    manifest = root / "manifest.json"
    save(manifest, {**identity, "tests": catalog, "files": files})
    with Path(os.environ["GITHUB_OUTPUT"]).open("a", encoding="utf-8") as output:
        print("manifest=" + digest(manifest), file=output)
    print(f"Full CTest: {len(files)} binaries, {len(catalog)} cases; partitions {list(map(len, parts))}")


def restore(root, identity):
    manifest = root / "manifest.json"
    require(digest(manifest) == identity["manifest"], "producer manifest hash differs")
    package = json.loads(manifest.read_text(encoding="utf-8"))
    files = binaries(root)
    require(files == package["files"] and APP in files and
            {p.name for p in root.iterdir()} == set(files) | {"manifest.json"}, "binary inputs differ")
    require(all(package[k] == identity[k] for k in ("source", "run", "attempt")), "foreign producer")
    RELEASE.mkdir(parents=True, exist_ok=True)
    for name in files:
        with (root / name).open("rb") as source, (RELEASE / name).open("xb") as target:
            shutil.copyfileobj(source, target)
    require(binaries(RELEASE) == files, "restored Release binaries differ")
    require(inventory() == package["tests"], "local CTest inventory or limits differ from producer")
    return package


def run(part, number, out, identity, expected_files):
    start = int(time.time())
    selection = ["-R", selector(part)]
    require(sorted(inventory(selection)) == part, "selection or fixture expanded across shards")
    out.mkdir(parents=True, exist_ok=False)
    report = out / "results.xml"
    subprocess.run([*CTEST, "--output-on-failure", "--output-log", str((out / "full-tests.log").resolve()),
                    "--output-junit", str(report.resolve()), *selection], check=True)
    check_junit(report, part)
    require(binaries(RELEASE) == expected_files, "test binaries changed during execution")
    save(out / "binding.json", {**identity, "shard": number, "started": start,
                                "finished": int(time.time())})
    print(f"Full CTest shard {number}/{COUNT}: {len(part)} cases passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("pack", "run", "restore", "verify"))
    parser.add_argument("--shard", type=int, choices=range(1, COUNT+1))
    args = parser.parse_args()
    require(os.name == "nt" and os.environ.get("GITHUB_ACTIONS") == "true"
            and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted", "hosted Windows required")
    identity = {k: os.environ[v] for k, v in
                (("source", "GITHUB_SHA"), ("run", "GITHUB_RUN_ID"), ("attempt", "GITHUB_RUN_ATTEMPT"))}
    require(re.fullmatch("[0-9a-f]{40}", identity["source"]) and
            all(re.fullmatch("[1-9][0-9]*", identity[k]) for k in ("run", "attempt")) and
            subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip() == identity["source"],
            "workflow identity or checkout differs")
    root = Path(os.environ["RUNNER_TEMP"]) / "gsw-ctest-input"
    if args.mode == "pack":
        pack(root, identity)
        return
    identity["manifest"] = os.environ["GSW_TEST_MANIFEST"]
    if args.mode in ("restore", "run"):
        package = restore(root, identity)
        if args.mode == "run":
            require(args.shard is not None, "missing shard number")
            run(plan(package["tests"])[args.shard - 1], args.shard, Path("native/full-shard"),
                identity, package["files"])
        return
    manifest = root / "manifest.json"
    require(digest(manifest) == identity["manifest"], "producer manifest changed before packaging")
    package = json.loads(manifest.read_text(encoding="utf-8"))
    require(binaries(RELEASE) == package["files"] and inventory() == package["tests"],
            "build inputs changed before packaging")
    receipt = verify(Path("native/full-results"), identity, package["tests"])
    receipt["executableSha256"] = package["files"][APP]
    save(Path("native/full-coverage.json"), receipt)
    print(f"Full Windows CTest coverage: {receipt['passed']}/{len(package['tests'])} passed exactly once")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, TypeError, OSError, ET.ParseError, subprocess.CalledProcessError) as exc:
        sys.exit(f"Full Windows CTest failed: {exc}")
