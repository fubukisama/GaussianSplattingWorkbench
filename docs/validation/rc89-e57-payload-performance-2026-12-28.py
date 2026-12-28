"""RC89 Linux CPU comparison. Use fresh native executables, in RC87/88/89 order."""
from itertools import permutations
import json
from pathlib import Path
from statistics import median
import subprocess
import sys

STAGES = ("reader", "adopt", "save_link", "open_link", "save_pack", "open_pack", "resave_pack")
CASES = [(8192, 3), (131072, 3), (24577, 5)]
VERSIONS = ("rc87", "rc88", "rc89")


def invoke(executable, label, n, stations):
    args = [executable, "rc87" if label == "rc87" else "bound", str(n), str(stations)]
    row = json.loads(subprocess.check_output(args))
    identity = {k: row.pop(k) for k in ("source_sha256", "sha256", "bytes")}
    if len(identity["sha256"]) != stations or len(set(identity["sha256"])) != stations:
        raise ValueError("Missing or duplicate stations")
    if "blocks" in row or row["process_peak_kib"] <= 0:
        raise ValueError("Use uninstrumented executables with RSS reporting")
    row["total"] = [sum(x) for x in zip(*(row[k] for k in STAGES))]
    return row, identity


def summarize(rounds):
    med = {}
    for label in VERSIONS:
        values = [r[label] for r in rounds]
        m = {k: [median(x) for x in zip(*(v[k] for v in values))]
             for k in (*STAGES, "total")}
        m["process_peak_kib"] = median(v["process_peak_kib"] for v in values)
        med[label] = m
    guard = []
    delta = {}
    for k in (*STAGES, "total"):
        before, after = med["rc88"][k], med["rc89"][k]
        delta[k] = [b - a for a, b in zip(before, after)]
        if k in STAGES:
            for metric, (fraction, limit) in enumerate(((1.15, 5000), (1.10, 2000))):
                if after[metric] > before[metric]*fraction and delta[k][metric] > limit:
                    guard.append([k, metric])
    rss_change = med["rc89"]["process_peak_kib"] - med["rc88"]["process_peak_kib"]
    faster = [sum(r["rc89"]["total"][i] < r["rc88"]["total"][i] for r in rounds)
              for i in (0, 1)]
    reduction = [1 - b / a for a, b in zip(med["rc88"]["total"], med["rc89"]["total"])]
    return dict(medians=med, change_us_vs_rc88=delta, rss_change_kib=rss_change,
                faster_total_rounds=faster, total_reduction_fraction=reduction,
                stage_regressions=guard, timing_gate=not guard and min(faster) >= 5
                and min(reduction) >= .15 and rss_change <= 8192)


def compare(n, stations, paths):
    reference = None
    rounds = []
    for order in permutations(VERSIONS):
        row = {}
        for label in order:
            data, identity = invoke(paths[label], label, n, stations)
            if reference is not None and identity != reference:
                raise ValueError("Mismatch of E57 or working PLY bytes")
            reference = identity
            row[label] = data
        rounds.append(row)
        print(n, stations, order, [row[v]["total"][0] for v in order],
              file=sys.stderr, flush=True)
    return dict(points_per_station=n, stations=stations, identity=reference,
                summary=summarize(rounds), rounds_in_run_order=rounds)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        raise SystemExit("Expected RC87 RC88 RC89 benchmark executables")
    paths = {v: Path(p).resolve(strict=True) for v, p in zip(VERSIONS, sys.argv[1:])}
    print(json.dumps([compare(n, k, paths) for n, k in CASES], indent=2))
