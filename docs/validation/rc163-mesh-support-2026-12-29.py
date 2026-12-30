# SPDX-License-Identifier: MIT
"""Bounded RC163 Linux CPU profile and alternating paired CLI trials."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import pstats
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from scripts.test_audit_mesh_roi_support import MeshSupportTest, sha, TOOL, vertical


def create_case(n, queries, overlap=False):
    t = MeshSupportTest()
    t.setUp()
    try:
        walls = [vertical(0 if overlap else i/n) for i in range(n)]
        probes = [((i+.125)/n, .5, 0) for i in range(queries)]
        t.make(faces=walls, probes=probes, count=queries, indexed=True)
        return t
    except BaseException:
        t.doCleanups()
        raise


def command(t):
    return [TOOL, "--evaluator-records", t.records, "--label", "synthetic",
            "--records-sha256", sha(t.records), "--report", t.report, "--distances", t.archive,
            "--candidate", t.a, "--reference", t.b]


def profile():
    t = create_case(64, 64)
    try:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/"stats"
            p = subprocess.run([sys.executable, "-B", "-m", "cProfile", "-o", path, *command(t)],
                               input=b"", capture_output=True, check=True, timeout=45)
            assert json.loads(p.stdout)["archive_bytes_match"]
            stats = pstats.Stats(str(path))
            result = {"total_s": stats.total_tt, "calls_and_inclusive_s": {}}
            for (file, _, fn), (_, nc, _, ct, _) in stats.stats.items():
                if fn in ("_replay", "nearest", "locate", "_distances", "classify",
                          "_triangle_squared", "_load", "_sample", "_source_digest") and (
                        "audit_" in file or "geometry_evaluation.py" in file or "run_geometry" in file):
                    result["calls_and_inclusive_s"][fn] = [nc, ct]
            return result
    finally:
        t.doCleanups()


def timed(args):
    # wait4 reports the individual Linux child, unlike cumulative RUSAGE_CHILDREN.
    with tempfile.TemporaryFile() as stream:
        start = time.perf_counter()
        with subprocess.Popen([sys.executable, "-B", *args], stdin=subprocess.DEVNULL,
                              stdout=stream) as p:
            _, status, usage = os.wait4(p.pid, 0)
            p.returncode = os.waitstatus_to_exitcode(status)
        seconds = time.perf_counter()-start
        stream.seek(0)
        result = json.load(stream)
    assert p.returncode == 0 and result["archive_bytes_match"]
    return result, dict(wall_s=seconds, cpu_s=usage.ru_utime+usage.ru_stime, rss_KiB=usage.ru_maxrss)


def bench(n, q, overlap=False):
    t = create_case(n, q, overlap)
    try:
        before = {p: sha(p) for p in t.root.rglob("*") if p.is_file()}
        args = command(t)
        runs = []
        expected = None
        work = None
        for index in range(4):
            paired = {}
            for mode in (("default", "boxes") if index % 2 == 0 else ("boxes", "default")):
                obj, paired[mode] = timed(args + (["--certify-boxes"] if mode == "boxes" else []))
                if mode == "boxes":
                    log = obj.pop("box_work")
                    if work is None:
                        work = log
                    assert work == log
                if expected is None:
                    expected = obj
                assert obj == expected
            runs.append(paired)
        assert before == {p: sha(p) for p in t.root.rglob("*") if p.is_file()}
        return dict(faces=n, queries=q, overlap=overlap, archive=sha(t.archive), work=work, trials=runs)
    finally:
        t.doCleanups()


if __name__ == "__main__":
    if not __debug__ or sys.platform != "linux":
        raise SystemExit("Linux only. Enable assertions.")
    parser = argparse.ArgumentParser()
    parser.add_argument("--profile", action="store_true")
    args = parser.parse_args()
    if args.profile:
        print(json.dumps(profile(), indent=2))
    else:
        print(json.dumps(dict(separated=bench(128, 96), overlap=bench(64, 64, True)), indent=2))
