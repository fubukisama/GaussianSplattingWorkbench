"""Run the RC87 and RC88 native probes. Timings are microseconds, wall then CPU."""
import json
from pathlib import Path
from statistics import median
import subprocess
import sys

stages = ("reader", "adopt", "save_link", "open_link", "save_pack", "open_pack", "resave_pack")


def paired(n):
    rows = []
    identity = None
    for j in range(6):
        order = ["rc87", "candidate"][::(-1 if j % 2 else 1)]
        pair = {}
        for label in order:
            exe = Path(sys.argv[1 if label == "rc87" else 2]).resolve()
            result = json.loads(subprocess.check_output([exe, label, "bench", str(n)]))
            ids = {k: result.pop(k) for k in ("source_sha256", "sha256", "bytes")}
            if identity is not None and ids != identity:
                raise ValueError("Different fixture or working bytes")
            identity = ids
            pair[label] = result
        rows.append(pair)
    summary = {}
    for stage in stages:
        summary[stage] = {}
        for label in ("rc87", "candidate"):
            obs = [p[label][stage] for p in rows]
            summary[stage][label] = [median(x) for x in zip(*obs)]
    return dict(rows_per_station=n, stations=3, identity=identity,
                median_wall_cpu_us=summary, pairs_in_run_order=rows)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Provide the RC87 then candidate executable")
    print(json.dumps([paired(n) for n in (8192, 131072)], indent=2))
