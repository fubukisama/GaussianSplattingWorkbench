#!/usr/bin/env python3
"""Run bounded RC26 native Linux checks under an isolated Xvfb server."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

BASE = "a31f9bbcc05b48abb639d8768d6861ca0ab2be2f"
TREE = "f174a35d047768472ec3904de62644315e132967"
SCREENS = "-screen 0 1920x1080x24 -nolisten tcp"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("suite", choices=["core", "las", "photo", "photo-revised", "scan"])
    parser.add_argument("--probe", type=Path, help="separate one-object QA relink")
    args = parser.parse_args()
    src, build, out = (p.resolve() for p in (args.source, args.build, args.output))
    if (args.suite in ("photo-revised", "scan")) != bool(args.probe):
        parser.error("--probe is required only for photo-revised and scan")
    if any(out.is_relative_to(p) for p in (src, build)):
        parser.error("Choose a fresh directory outside the source and build trees")

    def git(*command):
        return subprocess.check_output(["git", "-C", src, *command], text=True).strip()

    if git("log", "-1", "--format=%H %T") != BASE + " " + TREE or git("status", "--porcelain"):
        parser.error("Expected a clean RC26 input checkout")
    app = build / "Gaussian Scene Workbench"
    exe = args.probe.resolve() if args.probe else app
    if not exe.is_file() or (args.probe and app.samefile(exe)):
        parser.error("Missing executable or probe is the original application")
    out.mkdir(parents=True, exist_ok=False)
    summary = {"suite": args.suite, "revision": BASE, "tree": TREE,
               "executable_sha256": hashlib.sha256(exe.read_bytes()).hexdigest(), "cases": []}

    def run(name, command, seconds=90, **extra):
        case = out / name
        case.mkdir()
        env = {k: v for k, v in os.environ.items() if not k.startswith("GSW_")}
        for key in ["HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME",
                    "XDG_RUNTIME_DIR", "TMPDIR", "GSW_TEST_ROOT", "GSW_UNTITLED_ROOT"]:
            folder = case / key
            folder.mkdir(mode=0o700)
            env[key] = str(folder)
        env.update(QT_QPA_PLATFORM="xcb", LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe",
                   LP_NUM_THREADS="2", OPENBLAS_NUM_THREADS="1", PYTHONDONTWRITEBYTECODE="1",
                   GSW_BACKEND_ROOT=str(src), GSW_USE_NON_NATIVE_DIALOGS="1",
                   GSW_PREFLIGHT_TEST_PYTHON=sys.executable)
        if name.startswith("photo"):
            # BackendLocator searches for this exact basename, including on Linux.
            interpreter = case / "python.exe"
            interpreter.symlink_to(sys.executable)
            env["GSW_PREFLIGHT_TEST_PYTHON"] = str(interpreter)
        env.update({k: str(v) for k, v in extra.items()})
        log = case / "output.log"
        started = time.monotonic()
        with log.open("wb") as stream:
            result = subprocess.run(["timeout", "-k", "5s", f"{seconds}s",
                                     "xvfb-run", "-a", "-s", SCREENS, *command],
                                    env=env, cwd=case, stdout=stream, stderr=subprocess.STDOUT)
        record = {"name": name, "exit": result.returncode,
                  "seconds": round(time.monotonic() - started, 3)}
        if name.startswith("photo"):
            text = log.read_text(errors="replace")
            stages = re.findall(r"REVIEW_STAGE end=([\w-]+) elapsed_ms=([0-9]+) pass=([01])", text)
            record["stages"] = {s: {"ms": int(ms), "passed": ok == "1"} for s, ms, ok in stages}
        summary["cases"].append(record)
        (out / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
        print(name, "exit", result.returncode, "seconds", record["seconds"], flush=True)
        return result.returncode == 0

    if args.suite == "core":
        run("window", [app, "--smoke-test", "--language", "zh_CN"], 30)
        run("history", [app, "--smoke-test-generation-history", "--language", "zh_CN"])
        run("units", [app, "--smoke-test-scene-coordinates", "--language", "zh_CN"])
        for mode, paging in (("resident", "0"), ("paged", "1")):
            run("e57-" + mode, [sys.executable, "-B", src / "native/tests/e57/run_ui.py", app], 115,
                GSW_FORCE_POINT_PAGING=paging, GSW_E57_EVIDENCE=out / ("stations-" + mode))
            run("text-" + mode, [app, "--smoke-test-text-points", "--language", "en_US",
                                 "--theme", "dark"], 110,
                GSW_FORCE_POINT_PAGING=paging, GSW_TEXT_POINT_EVIDENCE=out / "text-evidence")
    elif args.suite == "las":
        site = Path(os.environ["GSW_LAS_QA_SITE"]).resolve(strict=True)
        for mode, paging in (("resident", "0"), ("paged", "1")):
            run("las-" + mode, [sys.executable, "-B", src / "native/tests/las/run.py", mode, app],
                155, GSW_FORCE_POINT_PAGING=paging, GSW_LAS_QA_SITE=site,
                GSW_LAS_QA_TMP=out, GSW_LAS_EVIDENCE=out / "exchange")
    elif args.suite == "scan":
        data = out / "synthetic"
        if run("generate", [exe, data, "--generate"], 60):
            for shape, fmt, action, lang in (("small", "e57", "batch", "en_US"),
                                             ("dense", "ptx", "menu", "zh_CN"),
                                             ("many", "e57", "drop", "ja_JP"),
                                             ("late", "ptx", "cancel", "en_US"),
                                             ("dense", "ptx", "retry", "ja_JP")):
                run(fmt + "-" + action, [exe, data, shape, fmt, action, lang], 35)
    else:
        run(args.suite, [exe, "--smoke-test-reconstruction-review", "--language", "zh_CN",
                         "--theme", "light"], 120, GSW_RECONSTRUCTION_REVIEW_ROOT=out / "fixtures")
    return int(any(c["exit"] != 0 or ("stages" in c and len(c["stages"]) != 12)
                   for c in summary["cases"]))


if __name__ == "__main__":
    sys.exit(main())
