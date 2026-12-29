"""Closed-ROI support audit. Generates tiny PLY inputs in a new temporary directory only."""
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
WORKER = "native/worker/geometry_evaluation.py"
GUARD = "scripts/compare_geometry_reports.py"
ENGINE = "native/backend/geometry_evaluation.py"
COUNT, SEED, LIMIT = 32, 17, 3/16
BOX = ([0, 0, -1], [1, 1, 2])
SLIVER = ([.99, 0, -.125], [1, .5, .125])
EMPTY = ([4, 4, 4], [5, 5, 5])
A = [(.25,.25,0), (.5,1,0), (.75,.75,0), (-1/128,.25,0), (129/128,.25,0)]
B = [(0,.25,0), (1,.25,0), (127/128,.25,0), (.25,.25,0), (.25,.0625,0), (.5,129/128,0)]
FACE = [(-.5,-.5,-.5), (2,-.5,2), (-.5,1.5,-.5)]
Q = [(1,0,1.25), (0,.25,-.25), (127/128,0,1.25), (.5,.25,.5), (1,1,1), (129/128,0,1.25)]
# Mesh sampling ordinals in the closed box, before inspecting any worker output.
ORDINALS = {
    "candidate": [11,13,14,18,20,21,22,27],
    "reference": [1,7,9,13,14,15,16,18,20,21,22,23,24,26,31],
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def invoke(script, *args, code=0):
    p = subprocess.run([sys.executable, "-B", script, *args], cwd=ROOT, input=b"",
                       capture_output=True, timeout=30)
    assert p.returncode == code, (script, p.returncode, p.stdout[-250:], p.stderr[-250:])
    return json.loads(p.stdout)


def fixture(root, name, points, rotate):
    file = root/(name+".ply")
    header = (f"ply\nformat ascii 1.0\nelement vertex {len(points)}\n"
              "property double x\nproperty double y\nproperty double z\n")
    if points is FACE:
        header += "element face 1\nproperty list uchar int vertex_indices\n"
    # Inverse of the recorded sensor-to-site transforms. Dyadic controls with
    # exact image under the declared double-precision unit conversions.
    if rotate:
        unit, scale, rotation, t = "mm", .001, [[0,-1,0],[1,0,0],[0,0,1]], [2,-3,.5]
        raw = [((y+3)*1000,(2-x)*1000,(z-.5)*1000) for x,y,z in points]
    else:
        unit, scale, rotation, t = "cm", .01, [[1,0,0],[0,1,0],[0,0,1]], [-1,2,-.25]
        raw = [((x+1)*100,(y-2)*100,(z+.25)*100) for x,y,z in points]
    with file.open("x", encoding="ascii") as stream:
        stream.write(header + "end_header\n")
        for row in raw:
            stream.write(" ".join(map(str,row))+"\n")
        if points is FACE:
            stream.write("3 0 1 2\n")
    frame = "rotated" if rotate else "translated"
    return dict(path=file.name, sha256=sha(file), frame=frame, unit=unit,
                kind="mesh" if points is FACE else "points",
                to_evaluation=dict(s=scale, R=rotation, t=t, input_frame=frame, output_frame="site"))


def inside(p, box):
    return all(lo <= x <= hi for x,lo,hi in zip(p,*box))


def queries(points, role, box):
    if points is FACE:
        assert box == BOX
        # One face has probability 1. Consume the documented MT19937 draws
        # independently, using the closed-form x=z parameterization of FACE.
        seed = SEED if role == "candidate" else SEED ^ 0x6A09E667
        draws = np.random.RandomState(seed).random_sample(3*COUNT)
        points = []
        for i in range(COUNT):
            u, v = math.sqrt(draws[COUNT+i]), float(draws[2*COUNT+i])
            x = -.5 + 2.5*u*(1-v)
            points.append((x, -.5+2*u*v, x))
    kept = [i for i,p in enumerate(points) if inside(p, box)]
    return kept, [points[i] for i in kept], len(points)-len(kept)


def distances(queries, target):
    if target is FACE:
        # Projection onto x=z lies inside the finite triangle for Q[0:4].
        # Q[4] lies on the infinite plane, beyond edge 2x+5y+2z=5.5.
        assert queries == Q[:5]
        return [.25/math.sqrt(2), .25/math.sqrt(2), (1.25-127/128)/math.sqrt(2), 0., 3.5/math.sqrt(33)]
    return [min(math.dist(p, q) for q in target) for p in queries]


def measure(folder, descriptors, name, left, right, box, planned, indexed=False, error=None):
    req = dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="site", unit="m"),
               candidate=dict(descriptors[id(left)]), reference=dict(descriptors[id(right)]),
               sampling=dict(count=COUNT, seed=SEED), coverage_threshold=LIMIT,
               roi=dict(frame="site", unit="m", min=box[0], max=box[1]))
    req["reference"]["provenance"] = dict(role="independent_reference", source="analytic fixture")
    if error == "geometry_input_hash_mismatch":
        req["reference"]["sha256"] = "0"*64
    config, result = folder/(name+".json"), folder/name
    config.write_text(json.dumps(req), encoding="utf8")
    files = {p: sha(p) for p in (config, *folder.glob("*.ply"))}
    listing = set(folder.iterdir())
    args = ["--config", config, "--output-directory", result]
    if indexed:
        args.extend(["--mesh-search", "bvh"])
    receipt = invoke(WORKER, *args, code=2 if error else 0)
    assert all(sha(p) == digest for p, digest in files.items())
    if error:
        assert not receipt["success"] and receipt["code"] == error and listing == set(folder.iterdir())
        return dict(exit=2, reason=error, published=False)
    assert set(folder.iterdir()) == listing | {result}
    data = json.loads((result/"report.json").read_bytes())
    assert data["request"] == req and receipt["success"] and receipt["summary"] == data["status"] == planned[3]
    assert data["roi"]["count_semantics"] == "requested_count_before_ROI_finite_samples_after_ROI"
    assert data["roi"]["definition"] == "query_samples_in_closed_aabb_targets_not_clipped"
    assert data["roi"]["bounds"] == req["roi"] and data["alignment"]["automatic_registration"] is False
    assert data["sampling"]["seed"] == SEED and data["sampling"]["requested_count"] == COUNT
    archive = result/"distances.npz"
    assert data["artifacts"]["distances"]["sha256"] == sha(archive)
    with np.load(archive, allow_pickle=False) as saved:
        arrays = dict(saved)
    row = dict(exit=0, status=data["status"], npz=sha(archive), config=sha(config))
    for role, query, target, n in (("candidate",left,right,planned[0]), ("reference",right,left,planned[1])):
        assert data[role]["sha256"] == req[role]["sha256"]
        assert data[role]["transform"]["declared"] == req[role]["to_evaluation"]
        assert data[role]["transform"]["applied_once"] is True
        ids, expected, outside = queries(query, role, box)
        if query is FACE:
            assert ids == ORDINALS[role]
        actual = arrays[role+"_points"]
        assert actual.shape == (n,3) and len(expected) == n
        np.testing.assert_allclose(actual, np.asarray(expected).reshape(n,3), rtol=0., atol=2e-15 if query is FACE else 0.)
        assert data["sampling"][role+"_outside_roi"] == outside
        d = distances(expected, target)
        measured = arrays[role+"_distances"]
        np.testing.assert_allclose(measured, d, atol=2e-15, rtol=0.)
        direction = data[role+"_to_"+("reference" if role == "candidate" else "candidate")]
        method = direction["definition"]
        if not n:
            assert method == "no_query_samples"
        elif target is FACE:
            assert method == "point_to_triangle_surface_unsigned_float64" + ("_bvh_v1" if indexed else "")
        else:
            assert method in ("nearest_point_euclidean_scipy","nearest_point_euclidean_numpy")
        stats = direction["statistics"]
        assert stats["finite_count"] == stats["sample_count"] == n and stats["missing_or_nonfinite_count"] == 0
        p95 = next(q["value"] for q in stats["quantiles"] if q["probability"] == .95)
        if n:
            rmse = math.sqrt(math.fsum(x*x for x in d)/n)
            pos = (n-1)*.95
            a, b = sorted(d)[int(pos)], sorted(d)[math.ceil(pos)]
            assert abs(stats["rmse"]-rmse) <= 2e-15 and abs(p95-(a+(b-a)*(pos-int(pos)))) <= 2e-15
        else:
            assert stats["rmse"] is None and p95 is None
        row[role] = dict(queryOrdinals=ids, outside=outside, method=method, expected=d,
                         distances=measured.tolist(), rmse=stats["rmse"], p95=p95)
        if role == "reference":
            mask = [x <= LIMIT for x in d]
            assert arrays["reference_covered"].tolist() == mask
            c = data["completeness"]
            assert c["reference_sample_count"] == n and c["threshold"] == LIMIT and c["unit"] == "m"
            assert c["covered_count"] == sum(mask) == planned[2] and c["missing_count"] == n-sum(mask)
            assert c["coverage_fraction"] == (sum(mask)/n if n else None)
            row.update(referenceCovered=mask, numerator=sum(mask), denominator=n, fraction=c["coverage_fraction"])
    return row


def run(root):
    sources = {id(v): fixture(root,k,v,rotate) for k,v,rotate in
               (("A",A,True), ("B",B,False), ("triangle",FACE,True), ("probes",Q,False))}
    rows = {}
    def case(name, left, right, plan, box=BOX, **kwargs):
        rows[name] = measure(root, sources, name, left, right, box, plan, **kwargs)

    case("A_B", A, B, (3,5,5,"measured"))
    case("B_A", B, A, (5,3,2,"measured"))
    for name, left, right, plan in (("face_Q",FACE,Q,(8,5,4,"measured")),
                                    ("Q_face",Q,FACE,(5,15,1,"measured"))):
        case(name, left, right, plan)
        case(name+"_bvh", left, right, plan, indexed=True)
        assert rows[name]["npz"] == rows[name+"_bvh"]["npz"]
    case("only_B", A, B, (0,2,2,"no_reconstruction_samples_in_roi"), SLIVER)
    case("only_B_swapped", B, A, (2,0,0,"no_reference_samples_in_roi"), SLIVER)
    case("neither", A, B, (0,0,0,"no_reference_samples_in_roi"), EMPTY)
    for name in ("only_B","only_B_swapped","neither"):
        answer = invoke(GUARD, "--report","control",root/"A_B/report.json",
                        "--report","empty",root/name/"report.json","--json",code=3)
        assert answer["status"] == "unknown" and all("measurements" not in r for r in answer["reports"])
        control, empty = answer["reports"]
        assert "unknown" not in control and control["reported_status"] == "measured"
        assert empty["reported_status"] == rows[name]["status"] and empty["unknown"] == "not_measured"
        rows[name].update(comparisonExit=3, comparisonReason=empty["unknown"])
    case("point_box", A, B, None, ([1,0,0],[1,0,0]), error="geometry_degenerate_roi")
    case("inverted_box", A, B, None, ([1,0,0],[0,1,1]), error="geometry_degenerate_roi")
    case("wrong_pin", A, B, None, error="geometry_input_hash_mismatch")
    return dict(worker=sha(ROOT/WORKER), evaluator=sha(ROOT/ENGINE), comparator=sha(ROOT/GUARD),
                inputDescriptors=list(sources.values()), requestedPerSide=COUNT, seed=SEED, thresholdM=LIMIT,
                roi=BOX, narrowRoi=SLIVER, emptyRoi=EMPTY, cases=rows)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable checks")
    with tempfile.TemporaryDirectory(prefix="rc157-") as folder:
        print(json.dumps(run(Path(folder).resolve()), indent=2, allow_nan=False))
