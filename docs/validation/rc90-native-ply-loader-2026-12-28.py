"""Run isolated RC82/candidate checks on the generated PLYs only (Linux)."""
import hashlib
import json
from pathlib import Path
from statistics import median
import subprocess
import sys


def require(cond, detail):
    if not cond:
        raise RuntimeError(detail)


def invoke(exe, *args):
    return json.loads(subprocess.check_output([exe, *args], timeout=90))


def summary(records, phases):
    stats = {}
    for version in ("base", "candidate"):
        one = [pair[version] for pair in records]
        stats[version] = {
            "first": [median(x[phases[0]][k] for x in one) for k in range(2)],
            "repeat": [median((x[phases[1]][k]+x[phases[2]][k])/2 for x in one) for k in range(2)],
            "peak_kib": median(x[phases[2]][2] for x in one),
        }
    gain, wins = {}, {}
    guard = []
    for phase in ("first", "repeat"):
        gain[phase] = []
        wins[phase] = []
        for k in range(2):
            a, b = [stats[v][phase][k] for v in ("base", "candidate")]
            gain[phase].append(1-b/a)
            if b-a > 1000 and b > 1.15*a:
                guard.append([phase, k])
            def time(row):
                if phase == "first":
                    return row[phases[0]][k]
                return (row[phases[1]][k]+row[phases[2]][k])/2
            wins[phase].append(sum(time(r["candidate"]) < time(r["base"]) for r in records))
    if stats["candidate"]["peak_kib"]-stats["base"]["peak_kib"] > 4096:
        guard.append(["peak"])
    return dict(medians=stats, reduction=gain, faster_pairs=wins, guard=guard)


def profile(root, old, new):
    result = {}
    for kind in ("plain", "text", "station"):
        for n in (8192, 262147):
            path = root / str(n) / (kind+".ply")
            for mode in ("resident", "paged"):
                pair = [invoke(exe, mode, path) for exe in (old, new)]
                require(pair[0]["result"] == pair[1]["result"], "profile changed results")
                result[f"{n}-{kind}-{mode}"] = [
                    {k: v for k, v in run["times"].items() if k.endswith("_bytes")}
                    for run in pair]
    return result


def run(root, old, new):
    cases = []
    for mode in ("resident", "paged"):
        phases = ("first", "read2", "read3") if mode == "resident" else ("build", "hit1", "hit2")
        for n in (8192, 262147):
            for kind in ("plain", "text", "station"):
                path = root / str(n) / (kind+".ply")
                expected = hashlib.sha256(path.read_bytes()).hexdigest()
                reference = None
                pairs = []
                for iteration in range(6 if mode == "resident" else 4):
                    pair = {}
                    order = [("base", old), ("candidate", new)]
                    if iteration % 2:
                        order.reverse()
                    for label, exe in order:
                        row = invoke(exe, mode, path)
                        require(row["source"] == expected and row["result"]["n"] == n, "source mismatch")
                        if reference is None:
                            reference = row["result"]
                        require(row["result"] == reference, "output mismatch")
                        require(set(row["times"]) == set(phases), "instrumented binary")
                        pair[label] = row["times"]
                    pairs.append(pair)
                require(hashlib.sha256(path.read_bytes()).hexdigest() == expected, "source changed")
                stats = summary(pairs, phases)
                print(n, kind, mode, stats, file=sys.stderr, flush=True)
                cases.append(dict(points=n, kind=kind, mode=mode, sha256=expected,
                                  result=reference, pairs_in_run_order=pairs, summary=stats))
    large = [x["summary"] for x in cases if x["points"]==262147 and x["mode"]=="resident"]
    wins = sum(all(min(s["reduction"][k])>=.1 and min(s["faster_pairs"][k])>=4
                   for k in ("first","repeat")) for s in large)
    guards = [x["kind"]+"-"+str(x["points"]) for x in cases
              if x["mode"]=="resident" and x["summary"]["guard"]]
    return dict(cases=cases, large_resident_passes=wins, resident_guard_failures=guards,
                recommend_resident=bool(wins>=2 and not guards))


if __name__ == "__main__":
    if len(sys.argv) != 5 or sys.argv[1] not in ("profile","run"):
        raise SystemExit("profile|run synthetic-root baseline candidate")
    fn = profile if sys.argv[1]=="profile" else run
    print(json.dumps(fn(*(Path(p).resolve(strict=True) for p in sys.argv[2:])), indent=2))
