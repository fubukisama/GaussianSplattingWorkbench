#!/usr/bin/env python3
"""Linux Qt scan cancellation QA. Print one JSON record per process, failures included."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

CASES = [(profile, fmt, mode) for fmt in ("ptx", "e57") for profile, mode in (
    ("late", "checkpoint"), ("gate", "checkpoint"), ("gate", "handoff"), ("gate", "finished"))]


def check(result, profile, fmt, mode):
    """Validate ordering across the GUI and worker, independent of machine speed."""
    def require(condition, detail):
        if not condition:
            raise ValueError(detail)

    require((result["profile"], result["format"], result["mode"]) == (profile, fmt, mode), "wrong case")
    if mode == "cancel":  # Existing timed probe without a synchronization point
        require(result["unchanged"] and result["added"] == 0 and result["cancel_ms"] >= 0, "timed cancel")
        return "timed_cancel"
    rows = result["timeline_us"]
    times = [t for t, _, _ in rows]
    require(times == sorted(times), "non-monotonic trace")
    events = {name: (i, t, value) for i, (t, name, value) in enumerate(rows)}
    order = ["drop.begin", "reader.begin"]
    if mode == "finished":
        order += ["reader.decoded", "reader.return", "drop.return", "intent.after.return"]
        require(result["clicks"] == result["canceled_signals"] == 0, "unexpected cancellation")
        category = "already_finished"
    else:
        if mode == "handoff":
            order.append("reader.decoded")
        order += ["reader.wait", "staged.stations", "button.click", "button.pressed",
                  "dialog.canceled", "button.return", "reader.resume"]
        require(result["clicks"] == result["canceled_signals"] == 1, "cancel event missing")
        _, click, pct = events["button.click"]
        require(events["reader.wait"][2] == pct and
                (90 <= pct < 100 if mode == "checkpoint" else pct == 100), "wrong checkpoint")
        require(any(name == "dialog.value" and value == pct and click - t >= 38000
                    for t, name, value in rows), "visible progress interval")
        if mode == "checkpoint":
            order += ["callback.stop", "reader.canceled"]
            category = "reader_stopped"
        else:
            category = "adoption_stopped"
        order += ["reader.return", "drop.return"]
    require(result["reader_canceled"] == (mode == "checkpoint") and
            result["reader_decoded"] == (mode != "checkpoint") and
            result["stop_callbacks"] == int(mode == "checkpoint"), "reader outcome")
    order.append("drop.checked")
    if profile == "gate":
        if mode != "finished":
            order += ["retry.begin", "retry.return"]
        order += ["save.return", "reopen.checked"]
        require(events["reopen.checked"][2] == 4, "lost edits")
    order.append("verified")
    indices = [events[event][0] for event in order]
    require(indices == sorted(indices), "incorrect event order")
    return category


def trial(exe, data, env, case, locale):
    started = time.monotonic()
    record = {"case": ".".join(case), "locale": locale, "ok": False, "category": "inconclusive"}
    try:
        proc = subprocess.run([exe, data, *case, locale], env=env, capture_output=True,
                              text=True, encoding="utf-8", timeout=35)
        record["exit"] = proc.returncode
        if proc.returncode:
            record["evidence"] = [line for line in proc.stderr.splitlines()
                                  if line.startswith(("FAIL ", "trace ", "Cancel observation:"))]
            if "Cancel observation: clicked=0 added=1024 stages=1 modified=1 " in proc.stderr:
                record["category"] = "missed_before_completion"
        else:
            record["result"] = json.loads(proc.stdout)
            record["category"] = check(record["result"], *case)
            record["ok"] = True
    except (ValueError, KeyError, subprocess.TimeoutExpired, OSError) as exc:
        record["error"] = type(exc).__name__ if isinstance(exc, (OSError, subprocess.TimeoutExpired)) else str(exc)
    record["wall_ms"] = round(1000 * (time.monotonic() - started))
    print(json.dumps(record, ensure_ascii=False), flush=True)
    return int(record["ok"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path, help="standalone probe built with GSW_SCAN_CANCEL_QA=ON")
    parser.add_argument("--runs", type=int, default=3, help="repeat each case, rotating zh_CN, en_US, ja_JP")
    parser.add_argument("--late-ptx-only", action="store_true", help="only the 1024-station PTX checkpoint")
    parser.add_argument("--timed-probe", type=Path, help="instead run the original, ungated late PTX case with this executable")
    args = parser.parse_args()
    if args.runs < 1 or (args.timed_probe and args.late_ptx_only):
        parser.error("choose one series and a positive run count")
    cases = [("late", "ptx", "cancel")] if args.timed_probe else CASES[:1] if args.late_ptx_only else CASES
    started = time.monotonic()
    passed = 0
    with tempfile.TemporaryDirectory(prefix="scan-cancel-") as folder:
        work = Path(folder).resolve()
        data = work / "fixtures"
        env = dict(os.environ, HOME=str(work), TMPDIR=str(work), XDG_CONFIG_HOME=str(work / "config"),
                   XDG_CACHE_HOME=str(work / "cache"), XDG_DATA_HOME=str(work / "data"),
                   GS_EDITOR_WORKSPACE_ROOT=str(work / "editor"), GSW_UNTITLED_ROOT=str(work / "untitled"))
        subprocess.run([args.probe.resolve(), data, "--generate-cancel"], env=env, check=True, timeout=35)
        for i in range(args.runs):
            for case in cases:
                passed += trial((args.timed_probe or args.probe).resolve(), data, env, case,
                                ("zh_CN", "en_US", "ja_JP")[i % 3])
    total = len(cases) * args.runs
    print(f"{passed}/{total} passed in {time.monotonic() - started:.2f} seconds", file=sys.stderr)
    return int(passed != total)


if __name__ == "__main__":
    sys.exit(main())
