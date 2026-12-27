"""CPU-only RC48 comparison. Run without -O and pass the original source root."""
import json
from pathlib import Path
import runpy
import statistics
import sys
import tempfile
from time import perf_counter_ns
import tracemalloc
from unittest.mock import patch

import numpy as np
import scipy.spatial

ROOT = Path(__file__).resolve().parents[2]
helpers = runpy.run_path(str(Path(__file__).with_name("rc45-cpu-io-efficiency-2026-12-27.py")))
load, cli, digest = (helpers[key] for key in ("load_module", "cli", "digest"))
write_ply, identity = helpers["write_ply"], helpers["identity"]
names = ("rc48", "candidate")


def make_inputs(folder, case):
    a, b = folder / "points.ply", folder / "survey.ply"
    left = [(x, 0., 0.) for x in (0., 2., 0., 1.)]
    right = [(x, 0., 0.) for x in (-.25, 1., 3., 1.)]
    count, faces = 4, ()
    if case == "empty":
        left = []
    if case == "diagnostic":
        left = np.array([[0., 0., 0.], [1., 0., 0.], [1., 1., 0.], [0., 1., 0.]])
        right = left + [.25, -.5, 1.]
    if case in ("seeded", "profile"):
        n, count = (47, 17) if case == "seeded" else (2048, 2048)
        left = np.random.RandomState(4811).random_sample((n, 3))
        right = left + [.02, 0., 0.]
    if case in ("mesh", "bvh"):
        count = 33
        left = [(.25, .25, z) for z in (0., .125, .25, np.nextafter(.25, 1.))]
        right = [(0., 0., 0.), (2., 0., 0.), (0., 2., 0.)]
        faces = [(0, 1, 2)] * 17
    write_ply(a, left)
    write_ply(b, right, faces)

    def source(path):
        return dict(path=str(path), sha256=digest(path), frame="survey", unit="m", to_evaluation=identity())

    request = dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="survey", unit="m"),
                   candidate=source(a), reference=dict(source(b), provenance=dict(
                       role="independent_reference", source="generated control")),
                   sampling=dict(count=count, seed=0), coverage_threshold=.01 if case == "profile" else .25)
    if case == "roi":
        request["roi"] = dict(frame="survey", unit="m", min=[0, -1, -1], max=[1, 1, 1])
    if case == "diagnostic":
        request["diagnostic_registration"] = dict(kind="rigid", candidate_indices=[0, 1, 2, 3],
            reference_indices=[0, 1, 2, 3], region=dict(frame="survey", unit="m", min=[-2] * 3, max=[2] * 3))
    cfg = folder / "request.json"
    cfg.write_text(json.dumps(request, allow_nan=False), encoding="utf-8")
    return a, b, cfg, request


def observed(module, req, dest, search):
    sample, distances = module._sample, module._distances
    sampled, queries = [], []

    def collect(*args):
        points, info = sample(*args)
        sampled.append((points, points.tobytes()))
        return points, info

    def measure(points, *args):
        if len(queries) < 2:
            original = sampled[len(queries)][0]
            queries.append(dict(count=len(points), same_object=points is original,
                                new_query_bytes=0 if points is original else points.nbytes))
        return distances(points, *args)

    with patch.object(module, "_sample", collect), patch.object(module, "_distances", measure), \
            patch.object(module, "_in_roi", wraps=module._in_roi) as masks, \
            patch.object(module, "_sha", wraps=module._sha) as hashes, \
            patch.object(scipy.spatial, "cKDTree", wraps=scipy.spatial.cKDTree) as trees, \
            patch.object(module, "_build_mesh_bvh", wraps=module._build_mesh_bvh) as bvh:
        module.evaluate_geometry(req, dest, mesh_search=search)
    assert len(queries) == len(sampled) == 2 and all(p.tobytes() == raw for p, raw in sampled)
    paths = [str(c.args[0]) for c in hashes.call_args_list]
    assert len(paths) == 5 and sum(Path(p).name == "distances.npz" for p in paths) == 1
    assert all(paths.count(req[role]["path"]) == 2 for role in ("candidate", "reference"))
    return dict(queries=queries, full_masks=sum(c.args[1] is None for c in masks.call_args_list),
                box_masks=sum(c.args[1] is not None for c in masks.call_args_list),
                hashes=len(paths), trees=trees.call_count, bvh=bvh.call_count)


def check_case(roots, modules, case):
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp).resolve()
        a, b, cfg, req = make_inputs(folder, case)
        original = {p: digest(p) for p in (a, b, cfg)}
        search = "bvh" if case == "bvh" else "numpy"
        outputs, saved, counts = [], {}, {}
        for name in names:
            dest = folder / name
            cli(roots[name], dest, ["--config", cfg, "--mesh-search", search])
            outputs.append(dest)
            saved[dest / "report.json"] = digest(dest / "report.json")
            measured = folder / (name + "-observed")
            counts[name] = observed(modules[name], req, measured, search)
            outputs.append(measured)
        for name, other in (names, names[::-1]):
            report = folder / other / "report.json"
            dest = folder / (name + "-replay")
            cli(roots[name], dest, ["--replay-report", report, "--report-sha256", saved[report],
                                    "--candidate-input", a, "--reference-input", b])
            outputs.append(dest)
        for filename in ("report.json", "distances.npz"):
            assert len({(d / filename).read_bytes() for d in outputs}) == 1, (case, filename)
        for path, expected in {**original, **saved}.items():
            assert digest(path) == expected
        report = json.loads((outputs[0] / "report.json").read_bytes())
        archive = outputs[0] / "distances.npz"
        assert report["artifacts"]["distances"]["sha256"] == digest(archive)
        assert report["request"] == req
        for role in ("candidate", "reference"):
            assert report[role]["sha256"] == req[role]["sha256"]
        for key in ("trees", "bvh", "hashes", "box_masks"):
            assert counts["rc48"][key] == counts["candidate"][key]
        for name in names:
            same = case != "roi" and name == "candidate"
            assert all(q["same_object"] == same for q in counts[name]["queries"])
            assert counts[name]["full_masks"] == (2 if case != "roi" and name == "rc48" else 0)
        complete = report["completeness"]
        with np.load(archive, allow_pickle=False) as data:
            assert complete["reference_sample_count"] == len(data["reference_points"])
            if case in ("ties", "roi"):
                expected = ([.25, 1., .25, 0.], [.25, 0., 1., 0.]) if case == "ties" else ([.25, .25, 0.], [0., 0.])
                np.testing.assert_array_equal(data["candidate_distances"], expected[0])
                np.testing.assert_array_equal(data["reference_distances"], expected[1])
                assert complete["covered_count"] == (3 if case == "ties" else 2)
            if case in ("mesh", "bvh"):
                np.testing.assert_array_equal(data["candidate_distances"], [0., .125, .25, np.nextafter(.25, 1.)])
            if case == "empty":
                assert complete["missing_count"] == 4 and np.isposinf(data["reference_distances"]).all()
                assert report["reference_to_candidate"]["statistics"]["rmse"] is None
        return dict(case=case, pairs=len(outputs), counts=counts, completeness=complete,
                    sources=[original[a], original[b]], npz=digest(archive))


def profile(modules):
    """Measure the filter interval and the complete backend separately."""
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp).resolve()
        a, b, cfg, req = make_inputs(folder, "profile")
        original = {p: digest(p) for p in (a, b, cfg)}
        records = {name: dict(interval_us=[], peak_bytes=[], backend_us=[]) for name in names}
        pairs = set()

        def run(name, mode):
            mod = modules[name]
            roi, search = mod._roi, mod._distances
            begin = None

            def start(*args):
                nonlocal begin
                result = roi(*args)
                if mode == "peak_bytes":
                    tracemalloc.start()
                begin = perf_counter_ns()
                return result

            def stop(*args):
                nonlocal begin
                if begin is not None:
                    elapsed = perf_counter_ns() - begin
                    if mode == "peak_bytes":
                        value = tracemalloc.get_traced_memory()[1]
                        tracemalloc.stop()
                    else:
                        value = elapsed / 1000
                    records[name][mode].append(value)
                    begin = None
                return search(*args)

            with tempfile.TemporaryDirectory(dir=folder) as group:
                out = Path(group) / "evaluation"
                if mode == "counts":
                    records[name]["observed"] = observed(mod, req, out, "numpy")
                elif mode == "backend_us":
                    t = perf_counter_ns()
                    mod.evaluate_geometry(req, out)
                    records[name][mode].append((perf_counter_ns() - t) / 1000)
                else:
                    with patch.object(mod, "_roi", start), patch.object(mod, "_distances", stop):
                        try:
                            mod.evaluate_geometry(req, out)
                        finally:
                            if tracemalloc.is_tracing():
                                tracemalloc.stop()
                pairs.add((digest(out / "report.json"), digest(out / "distances.npz")))

        for mode, repeats in (("counts", 1), ("peak_bytes", 4), ("interval_us", 12), ("backend_us", 12)):
            for i in range(repeats):
                for name in (names if i % 2 == 0 else names[::-1]):
                    run(name, mode)
        assert len(pairs) == 1 and all(digest(p) == expected for p, expected in original.items())
        for name, values in records.items():
            obs = values["observed"]
            assert (obs["trees"], obs["hashes"]) == (2, 5)
            assert sum(q["new_query_bytes"] for q in obs["queries"]) == (98304 if name == "rc48" else 0)
            values["medians"] = {k: statistics.median(v) for k, v in values.items() if isinstance(v, list)}
        return records


def cpu_profile(modules):
    """Follow up the wall timings with 16 balanced blocks. Times include both searches."""
    from time import process_time_ns

    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp).resolve()
        a, b, cfg, req = make_inputs(folder, "profile")
        original = {p: digest(p) for p in (a, b, cfg)}
        pairs = set()
        blocks = []

        def run(name):
            mod = modules[name]
            search = mod._distances
            searches = []

            def measure(*args):
                start = process_time_ns()
                result = search(*args)
                searches.append(process_time_ns() - start)
                return result

            with tempfile.TemporaryDirectory(dir=folder) as group, patch.object(mod, "_distances", measure):
                out = Path(group) / "evaluation"
                wall = perf_counter_ns()
                start = process_time_ns()
                mod.evaluate_geometry(req, out)
                elapsed = process_time_ns() - start
                wall = perf_counter_ns() - wall
                assert len(searches) == 2
                pairs.add((digest(out / "report.json"), digest(out / "distances.npz")))
                return dict(version=name, backend_us=wall / 1000, cpu_us=elapsed / 1000,
                            searches_cpu_us=sum(searches) / 1000)

        for name in names:
            run(name)
        for i in range(16):
            first, second = names if i % 2 == 0 else names[::-1]
            blocks.append([run(name) for name in (first, second, second, first)])
        assert len(pairs) == 1 and all(digest(p) == expected for p, expected in original.items())
        summary = {}
        for field in ("backend_us", "cpu_us", "searches_cpu_us"):
            by_version = {n: [statistics.mean(r[field] for r in block if r["version"] == n)
                              for block in blocks] for n in names}
            deltas = [b - a for a, b in zip(by_version["rc48"], by_version["candidate"])]
            summary[field] = {n: statistics.median(values) for n, values in by_version.items()}
            summary[field].update(median_paired_delta=statistics.median(deltas),
                                  candidate_lower=sum(d < 0 for d in deltas))
        return dict(blocks=blocks, summary=summary, npz=pairs.pop()[1])


def main(previous):
    roots = dict(rc48=previous, candidate=ROOT)
    for path in ("native/worker/geometry_evaluation.py", "native/worker/camera_import.py",
                 "native/backend/atomic_file.py", "native/backend/__init__.py"):
        assert (previous / path).read_bytes() == (ROOT / path).read_bytes()
    modules = {key: load(root) for key, root in roots.items()}
    checks = [check_case(roots, modules, case) for case in
              ("ties", "roi", "seeded", "empty", "mesh", "bvh", "diagnostic")]
    assert checks[4]["npz"] == checks[5]["npz"]
    return dict(numpy=np.__version__, scipy=scipy.__version__, python=sys.version.split()[0],
                modules={key: digest(root / helpers["MODULE"]) for key, root in roots.items()},
                cases=checks, profile=profile(modules))


if __name__ == "__main__":
    cpu = sys.argv[2:] == ["--cpu-profile"]
    if not __debug__ or (not cpu and len(sys.argv) != 2):
        raise SystemExit("Run without -O and pass the RC48 source root, optionally followed by --cpu-profile.")
    previous = Path(sys.argv[1]).resolve()
    if cpu:
        result = cpu_profile(dict(rc48=load(previous), candidate=load(ROOT)))
    else:
        result = main(previous)
    print(json.dumps(result, indent=2, allow_nan=False, sort_keys=True))
