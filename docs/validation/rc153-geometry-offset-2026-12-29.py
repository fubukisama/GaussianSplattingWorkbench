"""Small synthetic RC153 comparison. Use only the two trusted, pinned source trees."""
import argparse
from fractions import Fraction as F
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
ENGINE = "native/backend/geometry_evaluation.py"
CLI = "native/worker/geometry_evaluation.py"
GAP = 1 / 512
OFFSETS = (0., 6123456.25, -4310987.75)
FACE = [(0., 0., 0.), (6., 0., 0.), (1., 4., 3.)]
# Three interior offsets, one point on the face, one nearest an edge, one nearest a vertex.
PROBES = [(1.5, 1., .75125), (2.5, 2., 1.4975), (1.375, 1.5, 1.125),
          (3., -.004, .003), (-.006, 0., 0.), (3., 1., .75375)]
CENTRES = [(1.5, 1., .75), (2.5, 2., 1.5), (1.375, 1.5, 1.125),
           (3., 0., 0.), (0., 0., 0.), (3., 1., .75)]
PAIRS = [(x + dx, y, z) for (x, y, z), dx in zip(CENTRES, (.001, .002, 0., .005, -.006, .003))]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def diff(a, b):
    return tuple(x - y for x, y in zip(a, b))


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def nearest(query, vertices, mesh):
    # Exact rational Gram solve for an interior foot, then exact segment minima.
    # This is independent of the worker's normal and oriented half-space tests.
    p = tuple(map(F, query))
    v = [tuple(map(F, x)) for x in vertices]
    if not mesh:
        return math.sqrt(min(dot(diff(p, a), diff(p, a)) for a in v))
    a, b, c = v
    u, w, h = diff(b, a), diff(c, a), diff(p, a)
    uu, ww, uw, uh, wh = dot(u, u), dot(w, w), dot(u, w), dot(u, h), dot(w, h)
    det = uu*ww - uw*uw
    assert det > 0
    s, t = (uh*ww - wh*uw)/det, (wh*uu - uh*uw)/det
    if s >= 0 and t >= 0 and s + t <= 1:
        return math.sqrt(dot(h, h) - s*uh - t*wh)
    distances = []
    for l, r in ((a, b), (b, c), (c, a)):
        e, f = diff(r, l), diff(p, l)
        k = max(0, min(1, dot(e, f)/dot(e, e)))
        distances.append(dot(f, f) - 2*k*dot(e, f) + k*k*dot(e, e))
    return math.sqrt(min(distances))


def write_points(path, points, mesh, width, factor, origin):
    fmt, typ = ("<3d", "double") if width == 64 else ("<3f", "float")
    header = (f"ply\nformat binary_little_endian 1.0\nelement vertex {len(points)}\n"
              + "".join(f"property {typ} {axis}\n" for axis in "xyz"))
    if mesh:
        header += "element face 1\nproperty list uchar int vertex_indices\n"
    header += "end_header\n"
    with path.open("xb") as f:
        f.write(header.encode("ascii"))
        for row in points:
            f.write(struct.pack(fmt, *((x+t)*factor for x, t in zip(row, (origin, -origin, origin)))))
        if mesh:
            f.write(struct.pack("<B3i", 3, 0, 1, 2))
    # Read back the actual binary inputs. Keep file rounding separate from the
    # explicit double transform and from the measured distance residual.
    raw = path.read_bytes()[len(header):]
    n = len(points)*struct.calcsize(fmt)
    assert raw[n:] == (struct.pack("<B3i", 3, 0, 1, 2) if mesh else b"")
    stored = list(struct.iter_unpack(fmt, raw[:n]))
    exact = [tuple(F(x)/factor for x in row) for row in stored]
    transformed = [tuple(x*(1/factor) for x in row) for row in stored]
    return exact, transformed


def call(root, args, status=0):
    p = subprocess.run([sys.executable, "-B", *args], cwd=root, input=b"",
                       capture_output=True, timeout=30)
    assert p.returncode == status, (p.returncode, p.stdout[-300:], p.stderr[-300:])
    return json.loads(p.stdout)


def summary(ds, limit):
    xs = sorted(ds)
    pos = (len(xs)-1)*.95
    i = int(pos)
    return dict(rmse=math.sqrt(math.fsum(x*x for x in ds)/len(ds)),
                p95=xs[i] + (xs[i+1]-xs[i])*(pos-i), count=sum(d <= limit for d in ds))


def measure(folder, name, shape, origin, *, factor=1, width=64, limit=.002, bvh=False, flip=False):
    flat = shape == "parallel"
    mesh = shape != "c2c"
    if flat:
        left = [(-8., -8., 0.), (18., -8., 0.), (-8., 20., 0.)]
        right = [(0., 0., GAP), (6., 0., GAP), (1., 4., GAP)]
    else:
        left, right = (FACE, PROBES) if mesh else (CENTRES, PAIRS)
    total = 64 if flat else len(right)
    folder.mkdir()
    req = dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="survey", unit="m"),
               sampling=dict(count=total, seed=42), coverage_threshold=limit)
    role = "candidate" if flip else "reference"
    target = "reference" if flip else "candidate"
    unit = {1: "m", 100: "cm", 1000: "mm"}[factor]
    inputs = {}
    for key, points, faces in ((target, left, mesh), (role, right, flat)):
        path = folder / (key + ".ply")
        inputs[key] = write_points(path, points, faces, width, factor, origin)
        req[key] = dict(frame="survey", unit=unit, kind="mesh" if faces else "points",
                        path=path.name, sha256=sha(path), to_evaluation=dict(
                            input_frame="survey", output_frame="survey", t=[0, 0, 0], s=1/factor,
                            R=[[1, 0, 0], [0, 1, 0], [0, 0, 1]]))
    req["reference"]["provenance"] = dict(role="independent_reference", source="synthetic test geometry")
    config = folder/"config.json"
    config.write_text(json.dumps(req), encoding="utf8")
    snapshots = {p: sha(p) for p in folder.iterdir()}
    res = dict(name=name, origin=origin, unit=unit, width=width, meshSearch="bvh" if bvh else "default",
               fixedRole=role, n=total, threshold=limit, inputs={p.name: h for p, h in snapshots.items()})
    if flat:
        # All three coordinates on each constant axis and the gap are exact.
        assert all(z == origin + GAP for x, y, z in inputs[role][1])
        assert all(z == origin for x, y, z in inputs[target][1])
        expected = [GAP]*total
    else:
        stored, expected = [[nearest(q, inputs[target][i], mesh) for q in inputs[role][i]]
                            for i in (0, 1)]
        res.update(storedMetres=stored, transformedMetres=expected)
    res["analytic"] = summary(expected, limit)
    arrays = {}
    for label, root in (("before", BASE), ("after", ROOT)):
        out = folder / label
        args = [CLI, "--config", config, "--output-directory", out]
        if bvh:
            args += ["--mesh-search", "bvh"]
        receipt = call(root, args)
        assert receipt["success"] and receipt["summary"] == "measured"
        r = json.loads((out/"report.json").read_bytes())
        archive = out/"distances.npz"
        assert sha(archive) == r["artifacts"]["distances"]["sha256"]
        assert not r["alignment"]["automatic_registration"] and not r["physical_model_accuracy_certified"]
        assert all(r[k]["sha256"] == req[k]["sha256"] for k in (role, target))
        with np.load(archive, allow_pickle=False) as data:
            a = arrays[label] = dict(data)
        statistics = {}
        for kind in (role, target):
            d = [float(x) for x in a[kind+"_distances"]]
            tag = kind+"_to_"+("reference" if kind == "candidate" else "candidate")
            stats = r[tag]["statistics"]
            assert stats["sample_count"] == stats["finite_count"] == total == len(d)
            vals = summary(d, limit)
            p95 = next(q["value"] for q in stats["quantiles"] if q["probability"] == .95)
            assert math.isclose(stats["rmse"], vals["rmse"], rel_tol=2e-15)
            assert math.isclose(p95, vals["p95"], rel_tol=2e-15)
            statistics[tag] = dict(rmse=stats["rmse"], p95=p95,
                                   finite=stats["finite_count"], definition=r[tag]["definition"])
        c = r["completeness"]
        mask = a["reference_distances"] <= limit
        assert np.array_equal(mask, a["reference_covered"])
        assert c["reference_sample_count"] == total and c["covered_count"] == int(mask.sum())
        assert c["coverage_fraction"] == int(mask.sum())/total and c["missing_count"] == total-int(mask.sum())
        d = a[role+"_distances"].tolist()
        errors = [abs(x-y) for x, y in zip(d, expected)]
        res[label] = dict(archiveSha256=sha(archive), maxAbsError=max(errors),
                          reportedStatistics=statistics, queryWithinLimit=summary(d, limit)["count"],
                          reportedCovered=c["covered_count"],
                          coverageFraction=c["coverage_fraction"])
        if flat:
            samples = a["reference_points"]
            assert all(nearest([x, y, z], inputs[target][1], True) == abs(z-origin)
                       for x, y, z in samples.tolist())
            res[label]["offPlane"] = int((samples[:, 2] != origin + GAP).sum())
            if label == "after":
                assert d == expected and res[label]["offPlane"] == 0
                assert np.all(a["candidate_points"][:, 2] == origin)
        else:
            assert np.array_equal(a[role+"_points"], inputs[role][1])
            res[label]["distances"] = d
            assert max(errors) < 2e-14, (name, errors)
        if label == "after" or not flat:
            assert [x <= limit for x in d] == [x <= limit for x in expected], (name, d, expected)
    for key in (role, target):
        assert np.array_equal(arrays["before"][key+"_points"][:, :2], arrays["after"][key+"_points"][:, :2])
    if not flat:
        assert res["before"]["archiveSha256"] == res["after"]["archiveSha256"]
    assert all(sha(p) == h for p, h in snapshots.items())
    return res


def record_check(folder):
    # Bind two actual reports of the same input to their respective evaluator sources.
    records, args = {}, ["scripts/compare_geometry_reports.py", "--json"]
    for label, root in (("old", BASE), ("new", ROOT)):
        target = folder / (label + "-record")
        row = call(root, ["scripts/run_geometry_with_record.py", label, "--config", folder/"config.json",
                          "--output-directory", target])[label]
        report = target/"report.json"
        assert row["source_sha256"] == sha(root/ENGINE) and row["report_sha256"] == sha(report)
        records[label] = row
        args.extend(["--report", label, report])
    path = folder/"declarations.json"
    path.write_text(json.dumps(records), encoding="utf8")
    result = call(ROOT, args + ["--evaluator-records", path], status=4)
    assert result["status"] == "not_comparable" and result["evaluator_declarations"]["status"] == "different"
    return dict(exit=4, status=result["status"], declarations="different", environment=records["new"]["environment"])


def run(tmp):
    results = []
    def add(name, *args, **kwargs):
        results.append(measure(tmp/name, name, *args, **kwargs))

    for i, origin in enumerate(OFFSETS):
        add(f"flat{i}", "parallel", origin, limit=GAP)
        add(f"tilt{i}", "c2m", origin)
        add(f"reverse{i}", "c2m", origin, flip=True)
        add(f"points{i}", "c2c", origin)
    for name, lim in (("below", math.nextafter(GAP, 0.)), ("above", math.nextafter(GAP, math.inf))):
        add(name, "parallel", OFFSETS[1], limit=lim)
    add("indexed", "parallel", OFFSETS[1], bvh=True, limit=GAP)
    for unit, factor in (("cm", 100), ("mm", 1000)):
        add("flat_"+unit, "parallel", OFFSETS[1], limit=GAP, factor=factor)
        add("tilt_"+unit, "c2m", OFFSETS[1], factor=factor)
    add("tilt_float", "c2m", OFFSETS[1], width=32)
    add("points_float", "c2c", OFFSETS[1], width=32)
    assert any(r["before"]["reportedCovered"] != r["after"]["reportedCovered"] for r in results)
    return dict(beforeSource=sha(BASE/ENGINE), afterSource=sha(ROOT/ENGINE),
                unchangedWorker=sha(ROOT/CLI), records=record_check(tmp/"flat1"), cases=results)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O. Assertions are required.")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rc151", type=Path, help="Trusted RC151 checkout")
    BASE = parser.parse_args().rc151.resolve(strict=True)
    assert sha(BASE/ENGINE) == "ab43aaf435970242719c6f984d0bf6f169b6db105fe0bc8a033cbce841796af5"
    assert sha(ROOT/CLI) == sha(BASE/CLI)
    with tempfile.TemporaryDirectory(prefix="rc153-") as scratch:
        print(json.dumps(run(Path(scratch)), allow_nan=False, indent=2))
