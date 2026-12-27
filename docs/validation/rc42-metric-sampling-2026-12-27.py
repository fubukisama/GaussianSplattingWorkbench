"""Small, independent CPU checks for geometry_evaluation/1. Run without -O."""
from fractions import Fraction
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend.tests.test_geometry_evaluation import identity, write_ply

WORKER = ROOT / "native/worker/geometry_evaluation.py"
LIMIT = .25
PROBS = (0, .5, .9, .95, .99, 1)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def cloud(rows):
    return list(rows), [], []


def sheets(top=0, lower=1):
    # Lower rectangle area 3. Optional upper square area 1, regardless of tessellation.
    points, faces, boxes = [], [], []
    for z, width, n in [(0, 3, lower), (2, 1, top)]:
        if not n:
            continue
        boxes.append((z, width))
        start = len(points)
        points.extend((width*x/n, y/n, z) for y in range(n+1) for x in range(n+1))
        for y in range(n):
            for x in range(n):
                i = start + y*(n+1) + x
                faces.extend([(i, i+1, i+n+2), (i, i+n+2, i+n+1)])
    return points, faces, boxes


def distance(point, target):
    points, _, boxes = target
    if not boxes:
        return min((math.dist(point, p) for p in points), default=math.inf)
    x, y, z = point
    return min(math.hypot(max(0, -x, x-width), max(0, -y, y-1), z-height)
               for height, width in boxes)


def close(actual, expected):
    if expected is None:
        assert actual is None
    else:
        assert math.isclose(actual, expected, rel_tol=1e-13, abs_tol=1e-13), (actual, expected)


def percentile(ordered, q):
    if not ordered:
        return None
    i, t = divmod((len(ordered)-1) * Fraction(str(q)), 1)
    return ordered[i] if not t else (1-float(t))*ordered[i] + float(t)*ordered[i+1]


def statistics(stats, distances):
    finite = sorted(d for d in distances if math.isfinite(d))
    n = len(finite)
    assert stats["sample_count"] == len(distances) and stats["finite_count"] == n
    assert stats["missing_or_nonfinite_count"] == len(distances) - n
    close(stats["mean"], math.fsum(finite)/n if n else None)
    close(stats["rmse"], math.sqrt(math.fsum(d*d for d in finite)/n) if n else None)
    close(stats["median"], percentile(finite, .5))
    assert tuple(row["probability"] for row in stats["quantiles"]) == PROBS
    for row in stats["quantiles"]:
        close(row["value"], percentile(finite, row["probability"]))
    return stats["quantiles"][3]["value"]


def check_samples(role, points, source, count, seed, cropped):
    vertices, _, boxes = source
    if not boxes:
        expected = vertices
        if len(vertices) > count:
            # Fixed 8-row controls. Indices refer to file rows, including repeated coordinates.
            assert len(vertices) == 8 and count == 3 and seed == 0
            indices = [6, 2, 1] if role == "candidate" else [1, 0, 5]
            expected = [vertices[i] for i in indices]
        if cropped:
            expected = [p for p in expected if 1 <= p[0] <= 5]
        np.testing.assert_array_equal(points, np.array(expected).reshape(-1, 3))
    else:
        assert len(points) == count and not cropped
        for p in points:
            close(distance(p, source), 0.)
        stream = seed if role == "candidate" else seed ^ 0x6A09E667
        rng = np.random.RandomState(stream)
        draws = rng.random_sample(count)
        if len(boxes) == 2:
            # Check the analytic area split without using face counts as weights.
            np.testing.assert_array_equal(points[:, 2] > 1., draws >= .75)
        elif len(source[1]) == 2:
            # Invert the uniform map on the two halves of a normalized square.
            u, v = points[:, 0]/3, points[:, 1]
            r = np.maximum(u, v)
            np.testing.assert_array_equal(u >= v, draws < .5)
            np.testing.assert_allclose(r*r, rng.random_sample(count), rtol=0, atol=1e-14)
            # The second triangle runs from the diagonal back towards the y-axis.
            along_edge = np.where(u >= v, v/r, 1. - u/r)
            np.testing.assert_allclose(along_edge, rng.random_sample(count), rtol=0, atol=1e-14)


def run(label, a, b, count, seed, *, cropped=False, bvh=False, replay=False):
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp).resolve()
        request = {"schema": "gsw.geometry_evaluation_request/1", "evaluation_frame": {"id": "survey", "unit": "m"},
                   "sampling": {"count": count, "seed": seed}, "coverage_threshold": LIMIT}
        if cropped:
            request["roi"] = dict(frame="survey", unit="m", min=[1, -1, -1], max=[5, 1, 1])
        for role, geometry in (("candidate", a), ("reference", b)):
            path = folder / (role + ".ply")
            write_ply(path, *geometry[:2])
            request[role] = dict(path=path.name, sha256=sha(path), frame="survey", unit="m", to_evaluation=identity())
        request["reference"]["provenance"] = {"role": "independent_reference", "source": "synthetic control"}
        config = folder / "request.json"
        config.write_text(json.dumps(request), encoding="utf-8")
        before = {p: sha(p) for p in folder.iterdir()}

        def worker(name, *args):
            out = folder / name
            result = subprocess.run([sys.executable, "-B", str(WORKER), *args, "--output-directory", str(out)],
                                    cwd=folder, input=b"", capture_output=True, timeout=30)
            assert result.returncode == 0, (label, result.stdout, result.stderr)
            receipt = json.loads(result.stdout)
            assert receipt["success"] and (name != "replay" or receipt["replayInputsVerified"])
            info = json.loads((out / "report.json").read_bytes())
            assert info["artifacts"]["distances"]["sha256"] == sha(out / "distances.npz")
            return info

        report = worker("first", "--config", str(config), "--mesh-search", "bvh" if bvh else "numpy")
        assert report["request"] == request and not report["physical_model_accuracy_certified"]
        meta = report["sampling"]
        assert meta["requested_count"] == count and meta["seed"] == seed
        assert meta["point_sampling"] == "all_points_or_seeded_without_replacement"
        assert meta["mesh_sampling"] == "triangle_area_weighted_uniform_barycentric"
        p95, sizes = [], []
        with np.load(folder / "first/distances.npz", allow_pickle=False) as samples:
            for role, source, target, other in (("candidate", a, b, "reference"), ("reference", b, a, "candidate")):
                points = samples[role + "_points"]
                check_samples(role, points, source, count, seed, cropped)
                sizes.append(len(points))
                pre_roi = count if source[1] else min(len(source[0]), count)
                assert len(points) + meta[role + "_outside_roi"] == pre_roi
                distances = [distance(p, target) for p in points]
                np.testing.assert_allclose(samples[role + "_distances"], distances, rtol=1e-13, atol=1e-13)
                row = report[role + "_to_" + other]
                p95.append(statistics(row["statistics"], distances))
                if role == "reference":
                    mask = [math.isfinite(d) and d <= LIMIT for d in distances]
                    np.testing.assert_array_equal(samples["reference_covered"], mask)
            arrays = {key: samples[key] for key in samples.files}
        totals = report["completeness"]
        assert totals["threshold"] == LIMIT and totals["reference_sample_count"] == len(mask)
        assert totals["covered_count"] == sum(mask) and totals["missing_count"] == len(mask)-sum(mask)
        close(totals["coverage_fraction"], sum(mask)/len(mask) if mask else None)
        assert report["status"] == ("measured" if a[0] else "no_reconstruction")
        if replay:
            path = folder / "first/report.json"
            before.update({p: sha(p) for p in path.parent.iterdir()})
            repeated = worker("replay", "--replay-report", str(path), "--report-sha256", sha(path),
                              "--candidate-input", str(folder / "candidate.ply"),
                              "--reference-input", str(folder / "reference.ply"))
            for key in ("artifacts", "sampling", "candidate_to_reference", "reference_to_candidate", "completeness"):
                assert repeated[key] == report[key]
        assert all(sha(path) == digest for path, digest in before.items())
        print(json.dumps(dict(case=label, seed=seed, count=count, queries=sizes, p95_m=p95,
                              covered=sum(mask), denominator=len(mask), replay=replay)))
        return arrays


def main():
    origin, far = (0, 0, 0), (0, 0, 2)
    one, dense = cloud([origin]), cloud([origin]*19 + [far])
    run("two-sites", one, cloud([origin, far]), 32, 0)
    run("dense-near", one, dense, 32, 0, replay=True)
    run("dense-far", one, cloud([origin] + [far]*19), 32, 0)
    run("one-more-near", one, cloud([origin]*20 + [far]), 32, 0)
    run("swap", dense, one, 32, 0)
    run("empty", cloud([]), dense, 32, 0)
    line = [(i, 0, 0) for i in range(8)]
    run("cap", cloud(line), cloud(reversed(line)), 3, 0)
    run("cap-then-crop", cloud(line), cloud(reversed(line)), 3, 0, cropped=True)
    run("cap-repeated", one, cloud([origin]*6 + [far]*2), 3, 0)
    distinct = cloud([((i + .5) / 20, .5, 2 if i == 19 else 0) for i in range(20)])
    run("distinct-to-face", sheets(), distinct, 32, 0)
    coarse = run("coarse", sheets(), sheets(1), 20, 0)
    refined = run("refined", sheets(), sheets(4), 20, 0)
    indexed = run("refined-bvh", sheets(), sheets(4), 20, 0, bvh=True, replay=True)
    other = run("refined-candidate", sheets(lower=4), sheets(4), 20, 0)
    for key in refined:
        np.testing.assert_array_equal(refined[key], indexed[key])
    for result, changed in [(coarse, "reference_points"), (other, "candidate_points")]:
        for key in refined:
            if key == changed:
                assert not np.array_equal(refined[key], result[key])
            else:
                np.testing.assert_allclose(refined[key], result[key], rtol=0, atol=1e-13)
    run("changed-seed", sheets(), sheets(4), 20, 1)
    run("extra-sheet", sheets(4), sheets(), 20, 0)
    for count in (4, 256):
        for seed in range(5):
            run("fixed-seeds", sheets(), sheets(4), count, seed)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    main()
