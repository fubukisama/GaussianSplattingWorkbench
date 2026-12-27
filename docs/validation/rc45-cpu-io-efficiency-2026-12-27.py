"""Compare RC45 and a candidate on synthetic geometry. No trainer or GUI."""
import hashlib
import importlib.util
import json
import platform
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time
import tracemalloc
from unittest.mock import patch

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend.tests.test_geometry_evaluation import identity, write_ply

DEFAULT = [0., .5, .9, .95, .99, 1.]
MODULE = "native/backend/geometry_evaluation.py"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load_module(root):
    spec = importlib.util.spec_from_file_location("geometry", root / MODULE)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def profile(modules, name, values, probabilities):
    original = values.tobytes()
    values.setflags(write=False)
    samples = {key: [] for key in modules}
    report = {}
    expected = None
    for key, module in modules.items():
        fn = module._statistics
        with patch.object(np, "quantile", wraps=np.quantile) as calls:
            current = json.dumps(fn(values, probabilities), sort_keys=True, allow_nan=False)
            report[key] = {"quantile_calls": calls.call_count,
                           "shares_input": bool(calls.call_count and np.shares_memory(
                               calls.call_args.args[0], values))}
        if expected is None:
            expected = current
        assert current == expected, name
        del calls
        peaks = []
        for _ in range(3):
            tracemalloc.start()
            fn(values, probabilities)
            peaks.append(tracemalloc.get_traced_memory()[1])
            tracemalloc.stop()
        report[key]["median_traced_peak_bytes"] = statistics.median(peaks)

    # Timings exclude input creation, instrumentation, tracing and serialization.
    for k in range(16):
        order = list(modules) if k % 2 == 0 else list(reversed(modules))
        for key in order:
            start = time.perf_counter_ns()
            modules[key]._statistics(values, probabilities)
            samples[key].append(time.perf_counter_ns() - start)
    for key, ns in samples.items():
        report[key]["median_us"] = statistics.median(ns) / 1000
        report[key]["timings_ns"] = ns
    assert values.tobytes() == original
    return dict(case=name, count=len(values), probabilities=len(probabilities), **report)


def cli(root, dest, arguments):
    cmd = [sys.executable, "-B", root / "native/worker/geometry_evaluation.py", *arguments,
           "--output-directory", dest]
    run = subprocess.run(cmd, cwd=root, input=b"", capture_output=True, timeout=30)
    assert run.returncode == 0, (run.stdout, run.stderr)
    receipt = json.loads(run.stdout)
    assert receipt["success"] and ("--replay-report" not in arguments or receipt["replayInputsVerified"])


def check_files(roots, modules):
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        candidate, reference, request = folder/"cloud.ply", folder/"mesh.ply", folder/"request.json"
        points = [(i % 16 / 15, i // 16 / 15, ((i % 13) - 6) / 64) for i in range(256)]
        write_ply(candidate, points)
        write_ply(reference, [(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)], [(0, 1, 2), (0, 2, 3)])
        def source(path):
            return dict(path=str(path), sha256=digest(path), to_evaluation=identity(), frame="survey", unit="m")
        cfg = dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="survey", unit="m"),
                   candidate=source(candidate), reference=dict(source(reference), provenance=dict(
                       role="independent_reference", source="synthetic plane")),
                   sampling=dict(count=256, seed=19), coverage_threshold=.03125)
        request.write_text(json.dumps(cfg), encoding="utf-8")
        original = {f: digest(f) for f in (candidate, reference, request)}
        stats, saved = {}, {}
        folders = []
        for name, root in roots.items():
            output = folder / name
            cli(root, output, ["--config", request])
            folders.append(output)
            saved[output/"report.json"] = digest(output/"report.json")
            m = modules[name]
            measured = folder / (name + "-counted")
            with patch.object(m, "_sha", wraps=m._sha) as hashes, patch.object(
                    np, "quantile", wraps=np.quantile) as calls:
                m.evaluate_geometry(cfg, measured)
                paths = [item.args[0] for item in hashes.call_args_list]
                stats[name] = dict(quantile_calls=calls.call_count, candidate_hashes=paths.count(candidate),
                                   reference_hashes=paths.count(reference), hashes=hashes.call_count)
            folders.append(measured)
        assert stats["rc45"]["candidate_hashes"] == stats["new"]["candidate_hashes"] == 2
        assert stats["rc45"]["reference_hashes"] == stats["new"]["reference_hashes"] == 2
        assert stats["rc45"]["hashes"] == stats["new"]["hashes"]
        for name, source_version in [("new", "rc45"), ("rc45", "new")]:
            src = folder / source_version / "report.json"
            out = folder / (name + "-replay")
            cli(roots[name], out, ["--replay-report", src, "--report-sha256", saved[src],
                                    "--candidate-input", candidate, "--reference-input", reference])
            folders.append(out)
        for filename in ("report.json", "distances.npz"):
            assert len({(f / filename).read_bytes() for f in folders}) == 1, filename
        for path, expected in {**original, **saved}.items():
            assert digest(path) == expected
        report = json.loads((folders[0] / "report.json").read_bytes())
        archive = folders[0] / "distances.npz"
        assert digest(archive) == report["artifacts"]["distances"]["sha256"]
        with np.load(archive, allow_pickle=False) as data:
            np.testing.assert_array_equal(data["candidate_points"], points)
            np.testing.assert_allclose(data["candidate_distances"], np.abs(np.array(points)[:, 2]),
                                       atol=1.e-14, rtol=0)
        return dict(stats, identical_pairs=len(folders), npz_sha256=digest(archive))


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit("Run without -O and pass the RC45 source root.")
    roots = {"rc45": Path(sys.argv[1]).resolve(), "new": ROOT}
    for relative in ("native/backend/atomic_file.py", "native/worker/geometry_evaluation.py"):
        assert len({digest(root / relative) for root in roots.values()}) == 1
    modules = {k: load_module(root) for k, root in roots.items()}
    results = check_files(roots, modules)
    rng = np.random.RandomState(20261227)
    cases = []
    for n in (17, 4096, 65536):
        data = np.abs(rng.normal(size=n))
        cases.append(profile(modules, "default", data, DEFAULT))
        if n == 65536:
            cases.append(profile(modules, "single", data, [.95]))
            mixed = data.copy()
            mixed[::8] = np.inf
            cases.append(profile(modules, "missing", mixed, DEFAULT))
    print(json.dumps(dict(python=platform.python_version(), numpy=np.__version__, entry=results,
                          sources={k: digest(root / MODULE) for k, root in roots.items()},
                          aggregation=cases), indent=2, allow_nan=False))
