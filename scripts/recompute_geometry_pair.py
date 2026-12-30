# SPDX-License-Identifier: MIT
"""Recompute two pinned PLY reports together / 双份 PLY 复算 / PLY 2 件の再計算."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts import compare_geometry_reports as guard
from scripts import run_geometry_with_record as record


class Incomplete(Exception):
    pass


def require(condition, reason):
    if not condition:
        raise Incomplete(reason)


def read_report(path):
    require(path.is_file(), "report_missing")
    with path.open("rb") as stream:
        raw = stream.read(16 * 1024 * 1024 + 1)
    require(len(raw) <= 16 * 1024 * 1024, "report_too_large")
    obj = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=guard._object)
    json.dumps(obj, allow_nan=False)
    return obj, hashlib.sha256(raw).hexdigest()


def protocol(report, row):
    # Validate each full measured summary with the existing guard. Capture
    # its contract BEFORE attaching the possibly different old declarations.
    metrics = guard._check(report, row)
    request = report["request"]
    require(set(request) <= {"schema", "evaluation_frame", "candidate", "reference", "sampling",
                             "coverage_threshold", "roi", "metadata", "quantiles", "dimensions",
                             "diagnostic_registration"}
            and request.get("diagnostic_registration") is None and "diagnostic_registration" not in report
            and request.get("dimensions", []) == report["dimensions"] == [], "main_distances_only")
    for role in ("candidate", "reference"):
        descriptor = request[role]
        require(report[role]["kind"] in ("mesh", "points") and "path" in descriptor
                and set(descriptor) <= {"frame", "unit", "meters_per_unit", "to_evaluation",
                                        "provenance", "path", "sha256", "kind"}, "direct_ply_only")
    levels = request.get("quantiles", [0., .5, .9, .95, .99, 1.])
    require(isinstance(levels, list) and levels and all(guard._number(q) <= 1 for q in levels)
            and len(set(levels)) == len(levels), "quantiles")
    # This narrow workflow also requires the same candidate frame, transform,
    # quantiles and denominators. Candidate geometry and provenance may differ.
    conditions = dict(row["conditions"])
    conditions["candidate_frame_and_transform"] = {k: row["candidate"][k] for k in
                                                   ("kind", "frame", "unit", "transform_sha256")}
    conditions["quantiles"] = levels
    for name in ("candidate_to_reference", "reference_to_candidate"):
        require([q["probability"] for q in report[name]["statistics"]["quantiles"]] == levels, "quantiles")
        conditions[name + "_counts"] = {k: metrics[name][k] for k in ("samples", "finite", "missing", "outside_roi")}
    return conditions


def save(path, obj):
    with path.open("x", encoding="utf-8") as stream:
        json.dump(obj, stream, ensure_ascii=False, sort_keys=True, indent=2, allow_nan=False)


def recompute(args, status, cancelled=None):
    target = Path(args.output_directory).absolute()
    require(not target.exists() and not target.is_symlink() and target.parent.is_dir(), "new_directory_required")
    require(len(args.side) == 2 and args.side[0][0] != args.side[1][0], "two_distinct_labels_required")
    source = record.SOURCE.read_bytes()
    require(hashlib.sha256(source).hexdigest() == args.source_sha256, "current_source_mismatch")
    from native.worker import geometry_evaluation as worker
    from native.backend import geometry_evaluation as engine
    from native.backend.atomic_file import atomic_sibling_directory
    if cancelled is None:
        cancelled = worker._InputCancellation()

    def check_source():
        require(record._source_digest(source, worker.evaluate_geometry) == args.source_sha256,
                "current_source_changed")

    def verify(path, expected, reason):
        require(path.is_file() and engine._sha(path, cancelled) == expected, reason)

    check_source()
    engine._poll(cancelled)
    rows, plans, inputs, contracts = [], [], [], []
    reference = Path(args.reference).absolute()
    for number, (label, old, candidate) in enumerate(args.side, 1):
        require(label.strip() and label.isprintable() and len(label) <= 128, "invalid_label")
        old, candidate = Path(old).absolute(), Path(candidate).absolute()
        report, digest = read_report(old)
        row = dict(label=label, report_sha256=digest)
        contracts.append(protocol(report, row))
        selections = dict(candidate=candidate, reference=reference)
        # The worker overwrites both recorded paths. Manifests, nested path
        # lookups and commands from previous reports are never used here.
        request, identities, search = worker._replay_request(report, selections)
        for role, path in selections.items():
            require(path.is_file() and path.resolve().suffix.lower() == ".ply", role + "_ply_required")
            prefix = f"candidate_{number}" if role == "candidate" else "reference"
            inputs.append((path, identities[role][0], prefix + "_hash_mismatch"))
        require(not os.path.samefile(candidate, reference), "reference_is_candidate")
        inputs.append((old, digest, "old_report_changed"))
        rows.append(row)
        plans.append((request, identities, search))
    declarations = Path(args.evaluator_records).absolute()
    history = guard._evaluator_records(declarations, rows)
    require(history["records_sha256"] == args.records_sha256, "old_records_hash_mismatch")
    require(history["status"] in ("same", "different")
            and {"source_sha256", "environment"} <= set(history["fields"]), "incomplete_old_declarations")
    inputs.append((declarations, args.records_sha256, "old_records_changed"))
    status["priorDeclarations"] = history["status"]
    for field in contracts[0]:
        require(contracts[0][field] == contracts[1][field], "protocol_mismatch_" + field)
    require(contracts[0]["sampling"]["numpy_version"] == engine.np.__version__, "sampling_runtime_changed")
    # Match the official point-search choice before starting either run.
    import plyfile  # The record helper checks the loaded module and its version.
    directions = ("candidate_to_reference", "reference_to_candidate")
    if any(contracts[0][key] in guard._DEFINITIONS["points"] for key in directions):
        try:
            from scipy.spatial import cKDTree
        except ImportError:
            cKDTree = None
        definition = "nearest_point_euclidean_scipy" if cKDTree is not None else "nearest_point_euclidean_numpy"
        for key in directions:
            if contracts[0][key] in guard._DEFINITIONS["points"]:
                require(contracts[0][key] == definition, "point_search_changed")
    require(record._environment(), "current_environment_unknown")
    for check in dict.fromkeys(inputs):
        verify(*check)
    engine._poll(cancelled)
    with atomic_sibling_directory(target) as stage:
        reports, fresh, files, trail = [], {}, [], []
        for index, ((request, identities, search), row) in enumerate(zip(plans, rows), 1):
            status["stage"] = "run_" + str(index)
            engine._poll(cancelled)
            check_source()
            label, out = row["label"], stage / str(index)
            result = worker.evaluate_geometry(request, out, cancelled=cancelled,
                                              mesh_search=search, replay_identities=identities)
            require(result["success"] and result["summary"] == "measured", "remeasurement_incomplete")
            dest = out / "report.json"
            new, sha = read_report(dest)
            current = {}
            require(protocol(new, current) == contracts[index-1] and current["candidate"] == row["candidate"],
                    "remeasurement_contract_changed")
            check_source()
            environment = record._environment()
            require(environment, "current_environment_unknown")
            fresh[label] = dict(report_sha256=sha, source_sha256=args.source_sha256, environment=environment)
            reports.append((label, dest))
            files.extend([(dest, sha, "new_report_changed"),
                          (out / "distances.npz", current["distances_sha256"], "new_distances_changed")])
            trail.append(dict(label=label, directory=str(index), old_report_sha256=row["report_sha256"],
                              old_source_sha256=row["conditions"]["evaluator_declaration"]["source_sha256"],
                              new_report_sha256=sha))
        status["stage"] = "comparison"
        for check in dict.fromkeys(inputs + files):
            verify(*check)
        check_source()
        records = stage / "records.json"
        save(records, fresh)
        comparison = guard.compare(reports, evaluator_records=records)
        require(comparison["status"] == "comparable" and comparison["evaluator_declarations"]["status"] == "same",
                "comparison_refused")
        save(stage / "comparison.json", comparison)
        save(stage / "receipt.json", dict(old_records_sha256=args.records_sha256,
             old_declarations=history["status"], current_source_sha256=args.source_sha256,
             current_records_sha256=comparison["evaluator_declarations"]["records_sha256"],
             sides=trail, external_provenance_verified=False))
        status["stage"] = "publish"
        engine._poll(cancelled)
        # Reserve the exact name exclusively. A late collision, even with an
        # empty directory, must not be replaced by POSIX rename.
        target.mkdir()
        reservation = target.stat()
        try:
            stage.rename(target / "pair")
        finally:
            if stage.exists() and os.path.samestat(reservation, target.lstat()):
                target.rmdir()
    status.update(status="comparable", complete=True, stage="published")


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    p.add_argument("--side", action="append", nargs=3, metavar=("LABEL", "REPORT", "CANDIDATE_PLY"), required=True)
    p.add_argument("--reference", metavar="REFERENCE_PLY", required=True)
    p.add_argument("--evaluator-records", required=True)
    p.add_argument("--records-sha256", required=True)
    p.add_argument("--source-sha256", required=True)
    p.add_argument("--output-directory", required=True)
    args = p.parse_args(argv)
    state = dict(status="incomplete", complete=False, stage="preflight")
    try:
        recompute(args, state)
    except KeyboardInterrupt:
        state["reason"] = "geometry_evaluation_cancelled"
    except FileExistsError:
        state["reason"] = "new_directory_required"
    except Incomplete as error:
        state["reason"] = str(error)
    except Exception as error:
        # Never include exception text, paths, or unverified report contents.
        code = getattr(error, "code", "")
        state["reason"] = (code if isinstance(code, str) and code.startswith("geometry_") else
                           "dependency_missing" if isinstance(error, ImportError) else
                           "input_or_output_unavailable" if isinstance(error, OSError) else "invalid_or_incomplete_record")
    print(json.dumps(state, ensure_ascii=True), flush=True)
    if state.get("reason") == "geometry_evaluation_cancelled":
        return 130
    return 0 if state["complete"] else 2


if __name__ == "__main__":
    sys.exit(main())
