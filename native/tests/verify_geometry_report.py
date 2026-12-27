"""Recheck a finite facade and compare two unmodified worker entry points.

Usage: python -B verify_geometry_report.py /path/to/RC19 /path/to/candidate
Runs only small synthetic fixtures. Prints path-free results and never writes into a checkout.
"""
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def facade(path, units):
    corners, faces = [], []
    for start, end, height in ((0, 1, 0), (3, 4, 0), (1, 3, 2)):
        i = len(corners)
        corners += [(x * units, y * units, units / 8) for x, y in
                    ((start, height), (end, height), (end, 3), (start, 3))]
        faces += [(3, i, i + 1, i + 2), (3, i, i + 2, i + 3)]
    path.write_text("ply\nformat ascii 1.0\nelement vertex 12\nproperty double x\nproperty double y\n"
                    "property double z\nelement face 6\nproperty list uchar int vertex_indices\nend_header\n"
                    + "".join(" ".join(f"{v:g}" for v in row) + "\n" for row in corners + faces),
                    encoding="ascii")


def transform(frame, scale):
    return {"s": scale, "R": [[1, 0, 0], [0, 1, 0], [0, 0, 1]], "t": [0, 0, 0],
            "input_frame": frame, "output_frame": "survey"}


def evaluate(root, checkout, name, unit="mm", seed=4294967295, threshold=0.125, bvh=False, roi=None):
    ply = root / (unit + ".ply")
    req = {"schema": "gsw.geometry_evaluation_request/1", "evaluation_frame": {"id": "survey", "unit": "m"},
           "candidate": {"path": ply.name, "sha256": sha(ply), "frame": "a", "unit": unit,
                        "to_evaluation": transform("a", 0.001 if unit == "mm" else 1)},
           "reference": {"kind": "plane_patch", "origin": [0, 0, 0], "axis_u": [1, 0, 0], "axis_v": [0, 1, 0],
                        "range_u": [0, 4], "range_v": [0, 3], "frame": "b", "unit": "m",
                        "to_evaluation": transform("b", 1),
                        "provenance": {"role": "independent_reference", "source": "complete analytic facade"}},
           "sampling": {"count": 12, "seed": seed, "reference_grid_shape": [4, 3]}, "coverage_threshold": threshold}
    if roi is not None:
        req["roi"] = {"min": [roi[0], 0, 0], "max": [roi[1], 3, .125], "frame": "survey", "unit": "m"}
    if name in {"relocated", "repeat", "bvh"}:
        cfg = root / "opening.json"  # Reuse the existing request byte for byte.
    else:
        cfg = root / f"{name}.json"
        cfg.write_text(json.dumps(req), encoding="utf-8")
    before = sha(cfg)
    folder = root / name
    worker = checkout / "native/worker/geometry_evaluation.py"
    cmd = [sys.executable, "-B", str(worker), "--config", str(cfg), "--output-directory", str(folder)]
    if bvh:
        cmd += ["--mesh-search", "bvh"]
    run = subprocess.run(cmd, input=b"", capture_output=True, timeout=30)
    assert run.returncode == 0, (name, run.stdout, run.stderr)
    receipt = json.loads(run.stdout)
    report = json.loads((folder / "report.json").read_text(encoding="utf-8"))
    assert receipt["success"] and report["request"] == req and sha(cfg) == before
    assert report["reference_independence"]["basis"] == "user_declared_provenance"
    assert report["candidate"]["sha256"] == sha(ply) == req["candidate"]["sha256"]
    assert report["candidate"]["path"] == str(ply.resolve())
    assert report["reference"]["kind"] == "bounded_analytic_plane"
    assert report["sampling"]["seed"] == seed and not report["physical_model_accuracy_certified"]
    artifact = report["artifacts"]["distances"]
    assert artifact["path"] == "distances.npz" and sha(folder / artifact["path"]) == artifact["sha256"]
    with np.load(folder / "distances.npz", allow_pickle=False) as data:
        a, b = data["candidate_points"], data["reference_points"]
        da, db = data["candidate_distances"], data["reference_distances"]
        full = np.array([[x + .5, y + .5, 0.] for y in range(3) for x in range(4)])
        if roi is not None:
            full = full[(full[:, 0] >= roi[0]) & (full[:, 0] <= roi[1])]
        np.testing.assert_array_equal(b, full)
        # Every reference centre in the opening is 0.5 m from the nearest edge in XY.
        gap = (b[:, 0] > 1) & (b[:, 0] < 3) & (b[:, 1] < 2)
        correct = np.sqrt(.125**2 + .25 * gap.astype(float))
        np.testing.assert_allclose(da, .125, atol=1e-14, rtol=0)
        np.testing.assert_allclose(db, correct, atol=1e-14, rtol=0)
        np.testing.assert_array_equal(data["reference_covered"], correct <= threshold)
        assert report["sampling"]["candidate_outside_roi"] == 12 - len(a)
        assert report["sampling"]["reference_outside_roi"] == 12 - len(b)
        for direction, distances in [("candidate_to_reference", da), ("reference_to_candidate", db)]:
            stats = report[direction]["statistics"]
            assert stats["finite_count"] == stats["sample_count"] == len(distances)
            assert stats["missing_or_nonfinite_count"] == 0
            if len(distances):
                assert math.isclose(stats["rmse"], math.sqrt(float((distances**2).mean())), abs_tol=1e-14)
            else:
                assert stats["rmse"] is None
        assert report["status"] == ("measured" if len(b) else "no_reference_samples_in_roi")
        totals = report["completeness"]
        assert totals["covered_count"] == int(np.count_nonzero(correct <= threshold))
        assert totals["missing_count"] == len(b) - totals["covered_count"]
        reverse = report["reference_to_candidate"]["statistics"]
        result = {"name": name, "status": report["status"], "threshold_m": threshold, "seed": seed,
                  "input_unit": unit, "candidate_queries": len(a), "reference_queries": len(b),
                  "covered": totals["covered_count"],
                  "missing_distances": reverse["missing_or_nonfinite_count"],
                  "above_threshold": reverse["finite_count"] - totals["covered_count"],
                  "candidate_rmse_m": report["candidate_to_reference"]["statistics"]["rmse"],
                  "reference_rmse_m": report["reference_to_candidate"]["statistics"]["rmse"],
                  "npz_sha256": artifact["sha256"], "input_sha256": sha(ply)}
    # The exported absolute input path is historical. All other report fields can be compared.
    report["candidate"].pop("path")
    return result, report


def checks(checkout):
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp) / "test"
        root.mkdir()
        facade(root / "m.ply", 1)
        facade(root / "mm.ply", 1000)
        cases = {"opening": {}, "metres": {"unit": "m"}, "repeat": {}, "bvh": {"bvh": True},
                 "seed": {"seed": 0}, "below": {"threshold": math.nextafter(.125, 0.)},
                 "roi": {"roi": (1.5, 2.5)}, "outside": {"roi": (5, 6)}}
        rows = {name: evaluate(root, checkout, name, **options) for name, options in cases.items()}
        original = root / "opening/report.json"
        old = sha(original)
        root = root.rename(root.parent / "移动后")
        report = json.loads((root / "opening/report.json").read_bytes())
        assert not original.exists() and sha(root / "opening/report.json") == old
        assert not Path(report["candidate"]["path"]).exists()
        assert sha(root / report["request"]["candidate"]["path"]) == report["candidate"]["sha256"]
        assert sha(root / "opening/distances.npz") == report["artifacts"]["distances"]["sha256"]
        rows["relocated"] = evaluate(root, checkout, "relocated")
        archive = {name: row["npz_sha256"] for name, (row, _) in rows.items()}
        for case in ("metres", "repeat", "bvh", "relocated"):
            assert archive[case] == archive["opening"]
        assert archive["seed"] != archive["opening"]
        assert rows["seed"][0]["covered"] == rows["opening"][0]["covered"] == 8
        with np.load(root / "seed/distances.npz", allow_pickle=False) as changed, np.load(
                root / "opening/distances.npz", allow_pickle=False) as initial:
            assert not np.array_equal(changed["candidate_points"], initial["candidate_points"])
            np.testing.assert_array_equal(changed["reference_points"], initial["reference_points"])
        assert rows["below"][0]["covered"] == 0 and rows["roi"][0]["covered"] == 2
        assert rows["opening"][1] == rows["repeat"][1] == rows["relocated"][1]
        return rows


def comparison_fields(rows):
    """Check the optional mesh/grid description separately from all original v1 fields."""
    presence = {"by_role" in report["sampling"] for _, report in rows.values()}
    assert len(presence) == 1, "inconsistent sampling.by_role across one worker's reports"
    if not presence.pop():
        return rows, False

    original = {}
    for name, (summary, report) in rows.items():
        sampling = report["sampling"].copy()
        roles = sampling.pop("by_role")
        expected = {
            "candidate": {"method": "triangle_area_weighted_uniform_barycentric", "seed_used": summary["seed"]},
            "reference": {"method": "analytic_patch_cell_centres", "seed_used": None},
        }
        # JSON distinguishes false from the valid seed 0.
        assert json.dumps(roles, sort_keys=True) == json.dumps(expected, sort_keys=True), name
        original[name] = summary, dict(report, sampling=sampling)
    return original, True


def compare_reports(baseline, candidate):
    before, before_roles = comparison_fields(baseline)
    after, after_roles = comparison_fields(candidate)
    assert before == after
    return {"agreement_after_removing_original_candidate_path": baseline == candidate,
            "agreement_on_original_fields": True,
            "sampling_by_role_verified": {"baseline": before_roles, "candidate": after_roles},
            "worker_calls": len(candidate) * 2, "cases": [row for row, _ in candidate.values()]}


if __name__ == "__main__":
    if len(sys.argv) != 3 or not __debug__:
        raise SystemExit("Usage: python -B verify_geometry_report.py RC19_DIR CANDIDATE_DIR (no -O)")
    baseline, candidate = [checks(Path(arg).resolve()) for arg in sys.argv[1:]]
    print(json.dumps(compare_reports(baseline, candidate), indent=2))
