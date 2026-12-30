"""Compare a local RC46 source tree with RC47. Small correctness controls only."""
import hashlib
import json
from pathlib import Path
import runpy
import sys
from unittest.mock import patch

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
CPU = HERE / "rc45-cpu-io-efficiency-2026-12-27.py"
fixture = runpy.run_path(str(CPU))
digest = fixture["digest"]
default = fixture["DEFAULT"]


def sample_sets():
    rng = np.random.RandomState(20261227)
    yield "unsorted", np.array([3., 0., 2., 3., 1., 5., 4.]), default
    yield "empty", np.array([]), default
    yield "no-finite", np.array([np.inf, np.nan]), default
    yield "singleton", np.array([2.]), default
    yield "mixed", np.array([2., np.inf, .125, np.nan, 0., 1.]), default
    yield "reversed-stride", np.arange(17.)[::-3], default
    yield "tiny", np.array([2.**-537, 0.]), default
    yield "large", np.array([1.e154, 1.e154]), default
    yield "large-range", np.array([5.e307, 0., 2.**-537, .25]), default
    yield "one-quantile", rng.random_sample(17), [.95]
    for n in (255, 256, 257, 513):
        yield "descending-" + str(n), rng.random_sample(17), [i / (n-1) for i in reversed(range(n))]
    yield "mixed-513", np.array([1., np.inf, 1., 3.5, np.nan]), [i / 512 for i in range(513)]
    yield "finite-65536", rng.random_sample(65536), default


def compare_stats(old, new):
    rows = []
    for name, values, probabilities in sample_sets():
        original = values.tobytes()
        levels = list(probabilities)
        values.setflags(write=False)
        finite_count = int(np.isfinite(values).sum())
        shared = bool(finite_count and finite_count == len(values) and values.flags.c_contiguous)
        expected = None
        counts = []
        for module in (old, new):
            with patch.object(np, "quantile", wraps=np.quantile) as calls:
                stats = module._statistics(values, probabilities)
            assert values.tobytes() == original and not values.flags.writeable and levels == probabilities
            assert stats["sample_count"] == len(values) and stats["finite_count"] == finite_count
            assert stats["missing_or_nonfinite_count"] == len(values) - finite_count
            assert [q["probability"] for q in stats["quantiles"]] == levels
            if not finite_count:
                assert all(stats[k] is None for k in ("mean", "median", "rmse"))
                assert all(q["value"] is None for q in stats["quantiles"])
            if name == "tiny":
                assert stats["rmse"] == 2.**-537 * np.sqrt(.5)
            if name == "large":
                assert stats["rmse"] == 1.e154
            record = json.dumps(stats, sort_keys=True, allow_nan=False).encode()
            if module is old:
                expected = record
                assert calls.call_count == (len(levels) if finite_count else 0)
            else:
                assert record == expected
                batches = [c.args[1] for c in calls.call_args_list]
                assert batches == ([levels[i:i+256] for i in range(0, len(levels), 256)] if finite_count else [])
                for call in calls.call_args_list:
                    assert np.shares_memory(call.args[0], values) == shared
            counts.append(calls.call_count)
        rows.append(dict(case=name, n=len(values), finite=finite_count, quantiles=len(levels),
                         rc46_calls=counts[0], rc47_calls=counts[1], reused=shared,
                         statistics_sha256=hashlib.sha256(expected).hexdigest(),
                         distances_sha256=hashlib.sha256(original).hexdigest()))
    return rows


def main(previous):
    paths = ("native/worker/geometry_evaluation.py", "native/worker/camera_import.py",
             "native/backend/atomic_file.py", "native/backend/__init__.py")
    assert all((previous / p).read_bytes() == (ROOT / p).read_bytes() for p in paths)
    # The inherited fixture uses "rc45" as its old-side key. Supply RC46's entry here.
    roots = dict(rc45=previous, new=ROOT)
    modules = {name: fixture["load_module"](root) for name, root in roots.items()}
    controls = compare_stats(modules["rc45"], modules["new"])
    files = fixture["check_files"](roots, modules)
    files["rc46"] = files.pop("rc45")
    files["rc47"] = files.pop("new")
    for name, calls in (("rc46", 12), ("rc47", 2)):
        assert files[name] == dict(quantile_calls=calls, candidate_hashes=2, reference_hashes=2, hashes=5)
    assert files["identical_pairs"] == 6
    history = json.loads(CPU.with_suffix(".json").read_bytes())
    same_archive = [row["entry"]["npz_sha256"] == files["npz_sha256"] for row in history]
    assert len(same_archive) == 2
    receipts = runpy.run_path(str(HERE / "rc46-receipts-2026-12-27.py"))
    case, = [c for c in receipts["checks"].CASES if c[0] == "chinese"]
    current = receipts["check_case"](case)
    retained = json.loads((HERE / "rc46-receipts-2026-12-27.json").read_bytes())
    archived, = [r for r in retained["shared_cases"] if r["case"] == "chinese"]
    assert all(status == "ok" for kind in current.pop("receipts").values()
               for group in kind.values() for status in group.values())
    assert all(status == "ok" for status in current.pop("refusal").values())
    assert current == archived
    return dict(numpy=np.__version__, python=sys.version.split()[0], arrays=controls, cli=files,
                prior_npz_matches=same_archive, rc46_chinese_control=current,
                rc46_module=digest(previous / fixture["MODULE"]), rc47_module=digest(ROOT / fixture["MODULE"]))


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit("Run without -O and supply the RC46 source root.")
    print(json.dumps(main(Path(sys.argv[1]).resolve()), allow_nan=False, sort_keys=True, indent=2))
