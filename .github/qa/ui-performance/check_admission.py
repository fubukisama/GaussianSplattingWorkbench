"""Fail closed on missing or mismatched Windows clock receipts."""
import json
import sys
from pathlib import Path


def verify(host, before=None):
    if (host["schema"] != "gsw.ui_performance_host/2" or host["qualified"] is not True
            or host["exitCode"] != 0 or host["trace"]["reason"]):
        raise ValueError("host rejected")
    trace = host["trace"]
    frames, windows, hz = trace["completions"], trace["windows"], trace["qpcHz"]
    if (trace["clock"] != "dxgi-marker-vblank/1" or hz <= 0 or trace["cooldownSeconds"] != 30
            or len(windows) != 8 or len(frames) != 1 + sum(w["refreshes"] for w in windows)):
        raise ValueError("incomplete clock trace")
    pos = 0
    for window in windows:
        n, period = window["refreshes"], window["periodMs"]
        if n <= 0 or not period > 0 or abs(period - windows[0]["periodMs"]) > 0.001:
            raise ValueError("invalid display period or count")
        elapsed = (frames[pos + n][1] - frames[pos][1]) * 1000 / hz
        if (not 950 <= elapsed <= 1250 or abs(elapsed / period - n) > 3
                or not abs(window["elapsedMs"] - elapsed) < 1e-6):
            raise ValueError("clock window mismatch")
        for i in range(pos, pos + n):
            a, b = frames[i], frames[i + 1]
            ms = (b[1] - a[1]) * 1000 / hz
            if (b[0] != a[0] + 1 or b[2] <= a[2] or b[3] < a[3]
                    or not a[1] <= b[4] < b[1] or (b[1] - b[4]) * 1000 / hz < 0.05
                    or not period / 20 <= ms <= period * 3
                    or abs(ms - (b[2] - a[2]) / 10000) > 2 or abs(ms - (b[3] - a[3])) > 32):
                raise ValueError("discontinuous or unpaced output clock")
        pos += n
    busy = [w["busyPercent"] for w in windows]
    if not all(0 <= x <= 30 for x in busy) or sum(busy) > 15 * len(busy):
        raise ValueError("busy host")
    if before is not None:
        verify(before)
        for key in ("sourceCommit", "runId", "attempt", "job", "runner", "windowsBuild",
                    "logicalProcessors", "probeSha256", "generator"):
            if not host[key] or host[key] != before[key]:
                raise ValueError(f"changed host identity: {key}")
        prior = before["trace"]
        if (hz != prior["qpcHz"] or abs(windows[0]["periodMs"] - prior["windows"][0]["periodMs"]) > 0.001
                or any(frames[0][i] <= prior["completions"][-1][i] for i in (1, 2, 3))):
            raise ValueError("replayed trace or different clock")


if __name__ == "__main__":
    current, *earlier = (json.loads(Path(path).read_bytes()) for path in sys.argv[1:])
    verify(current, *earlier)
    print("Verified raw Windows display clock records:", 1 + len(earlier))
