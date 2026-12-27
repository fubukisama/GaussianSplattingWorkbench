"""RC55 report writer A/B on synthetic planes. Run from the source root with -B."""
import hashlib
import importlib.util
from itertools import islice
import json
from pathlib import Path
import platform
from statistics import median
import subprocess
import sys
import tempfile
from time import perf_counter_ns
import tracemalloc
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from scripts.test_run_geometry_with_record import config

SOURCE = ROOT / "native/backend/geometry_evaluation.py"
WRITER_OPTIONS = dict(sort_keys=True, ensure_ascii=False, allow_nan=False, indent=2)


def batched(obj, stream, **options):
    tokens = json.JSONEncoder(**options).iterencode(obj)
    while parts := list(islice(tokens, 128)):
        stream.write("".join(parts))


def backend(writer):
    spec = importlib.util.spec_from_file_location("geometry_writer_trial", SOURCE)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    # Private module binding only. Preserve all other backend and json functions.
    module.json = SimpleNamespace(**{**vars(json), "dump": writer})
    return module.evaluate_geometry


class Calls:
    count = 0

    def write(self, text):
        self.count += 1
        return len(text)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def trial(folder, levels):
    req = config()
    req["sampling"].update(count=256, reference_grid_shape=[16, 16])
    if levels == 513:
        req["quantiles"] = [i / 512 for i in range(513)]
    path = folder / "request.json"
    original = json.dumps(req, ensure_ascii=False).encode()
    path.write_bytes(original)
    cmd = [sys.executable, "-B", ROOT / "native/worker/geometry_evaluation.py", "--config", path,
           "--output-directory", folder / "cli"]
    receipt = json.loads(subprocess.check_output(cmd, stdin=subprocess.DEVNULL, timeout=30))
    assert receipt["success"] and receipt["summary"] == "measured"
    report, archive = [Path(receipt[k]).read_bytes() for k in ("reportPath", "distancesPath")]
    doc = json.loads(report)
    assert doc["artifacts"]["distances"]["sha256"] == sha(archive)
    assert doc["completeness"]["covered_count"] == 256
    for direction in ("candidate_to_reference", "reference_to_candidate"):
        assert doc[direction]["statistics"]["rmse"] == .125

    writers = [json.dump, batched]
    evaluate = list(map(backend, writers))
    calls = []
    for writer in writers:
        dest = Calls()
        writer(doc, dest, **WRITER_OPTIONS)
        calls.append(dest.count)

    def measure(which, full, trace):
        with tempfile.TemporaryDirectory(dir=folder) as tmp:
            root = Path(tmp)
            out = root / "out"
            target = root / "report.json"
            if trace:
                tracemalloc.start()
            start = perf_counter_ns()
            if full:
                result = evaluate[which](req, out, base_directory=folder)
            else:
                with target.open("x", encoding="utf-8") as stream:
                    writers[which](doc, stream, **WRITER_OPTIONS)
            elapsed = perf_counter_ns() - start
            if trace:
                peak = tracemalloc.get_traced_memory()[1]
                tracemalloc.stop()
            if full:
                assert result["success"] and result["summary"] == "measured"
                assert Path(result["distancesPath"]).read_bytes() == archive
                assert req == json.loads(original)
                target = Path(result["reportPath"])
            assert target.read_bytes() == report
            return peak if trace else elapsed

    rows = []
    for full in (False, True):
        for i in (0, 1):
            measure(i, full, False)
        for run in range(2):
            samples = [[[], []], [[], []]]
            for trace, repeats in ((False, 16), (True, 3)):
                pair = samples[int(trace)]
                for k in range(repeats):
                    for i in ((1, 0) if (run + k) % 2 else (0, 1)):
                        pair[i].append(measure(i, full, trace))
            a, b = map(median, samples[0])
            rows.append(dict(scope="backend" if full else "json", run=run + 1, ns=samples[0],
                             peak_bytes=samples[1], median_ns=[a, b], median_peak=list(map(median, samples[1])),
                             time_change_pct=round(100 * (b / a - 1), 2),
                             faster_pairs=sum(y < x for x, y in zip(*samples[0]))))
    assert path.read_bytes() == original and Path(receipt["reportPath"]).read_bytes() == report
    assert Path(receipt["distancesPath"]).read_bytes() == archive
    return dict(levels=levels, writes=calls, json_bytes=len(report), npz_bytes=len(archive),
                report_sha256=sha(report), npz_sha256=sha(archive), rows=rows)


if __name__ == "__main__":
    if not __debug__:
        sys.exit("Run without -O")
    results = []
    for levels in (6, 513):
        with tempfile.TemporaryDirectory() as tmp:
            results.append(trial(Path(tmp), levels))
    print(json.dumps(dict(python=platform.python_version(), numpy=np.__version__,
                          backend_sha256=sha(SOURCE.read_bytes()), results=results), indent=2))
