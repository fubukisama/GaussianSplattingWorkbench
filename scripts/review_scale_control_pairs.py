"""Read-only review of one scale-only check request, never a version admission."""
import argparse
import itertools
import json
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native.backend import camera_dataset, scale_constraints as solver
from native.worker.scale_constraints import estimate_scale_constraints


def selected_request(record):
    schema = record["schema"]
    if schema == solver.REQUEST_SCHEMA:
        return record, None
    if schema == camera_dataset.SCHEMA:
        derivation = record["scale"]["derivation"]
        request, saved = derivation["request"], derivation["solution"]
        if (derivation["schema"] != "gsw.scale_derivation/1"
                or derivation["input_manifest"]["data_identity"] != request["input_data_identity"]):
            raise ValueError("inconsistent_derivation")
    elif schema == solver.SOLUTION_SCHEMA:
        request, saved = record["request"], record
    else:
        raise ValueError("unsupported_record")
    # Check the explicitly selected evidence. Never follow archived paths or
    # substitute a derived version for the original locked camera input.
    if (saved["schema"] != solver.SOLUTION_SCHEMA
            or saved["input_data_identity"] != request["input_data_identity"]
            or saved["request_sha256"] != solver.request_sha256(request)
            or saved["request_sha256"] != solver.request_sha256(saved["request"])
            or saved["solution_sha256"] != solver.solution_sha256(saved)):
        raise ValueError("inconsistent_record")
    return request, saved


def scan(request):
    canonical = solver.canonical_request(request)
    if canonical["mode"] != "scale_only":
        raise ValueError("unsupported_mode")
    controls = [(i, row["id"]) for i, row in enumerate(canonical["constraints"], 1)
                if row["role"] == "check" and row["kind"] == "control"]
    count = len(controls) * (len(controls) - 1) // 2
    if not count or count > solver.MAX_DERIVED_PAIRS:
        raise ValueError("insufficient_or_excessive_pairs")
    # Reproduce the legacy *label* only. The solver uses the actual pairs.
    first, repeated = {}, {}
    for (i, a), (j, b) in itertools.combinations(controls, 2):
        label = "pair:" + a + ":" + b
        if label in first:
            repeated.setdefault(label, [first[label]]).append([i, j])
        else:
            first[label] = [i, j]
    return [{"label": name, "constraint_rows": rows} for name, rows in repeated.items()]


def review(path, dataset):
    result = {"scope": "one_request_only", "model_geometry_accuracy": "not_measured",
              "label_scan": "unavailable", "recheck": "unavailable"}
    try:
        request, saved = selected_request(camera_dataset._read_json(path))
        collisions = scan(request)
        result.update(request_sha256=solver.request_sha256(request), collisions=collisions,
                      label_scan="collision_review_required" if collisions else "no_collision_in_request")
        if saved is not None:
            result["recorded_status_unverified"] = saved["independent_checks"]["status"]
        if dataset is None:
            return 2, dict(result, reason="original_dataset_required")
        fresh = estimate_scale_constraints(dataset.absolute(), request, request["input_data_identity"])
        checks = fresh["independent_checks"]
        result.update(recheck=checks["status"], fresh_solution_sha256=fresh["solution_sha256"],
                      failed_checks=[{k: row[k] for k in ("id", "residual_m", "tolerance_m")}
                                     for row in checks["per_constraint"] if row["status"] == "fail"])
        if saved is not None:
            result["same_solution_digest"] = fresh["solution_sha256"] == saved["solution_sha256"]
        if checks["status"] not in ("pass", "fail"):
            return 2, result
        if collisions or checks["status"] == "fail" or not result.get("same_solution_digest", True):
            return 1, result
        return 0, result
    except (OSError, ValueError, KeyError, TypeError, OverflowError, RecursionError) as error:
        return 2, dict(result, recheck="unavailable", reason=getattr(error, "code", "incomplete_or_unsupported_input"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True, help="request, solution or one camera_dataset.json")
    parser.add_argument("--dataset", type=Path, help="original locked camera dataset for strict recheck")
    args = parser.parse_args()
    code, record = review(args.input, args.dataset)
    print(json.dumps(record, allow_nan=False, sort_keys=True))
    sys.exit(code)
