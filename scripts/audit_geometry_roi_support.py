# SPDX-License-Identifier: MIT
"""Audit C2C support across a closed ROI / 复核闭合区域内外的最近点 / 閉領域内外の最近点を照合"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import sys

if __name__ == "__main__":
    sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from scripts import compare_geometry_reports as guard
from scripts import run_geometry_with_record as record
from scripts.recompute_geometry_pair import Incomplete, read_report, require

ROLES = ("candidate", "reference")
CLASSES = ("inside_only", "outside_only", "tied_or_ambiguous", "unknown")
MIB = 1024 * 1024
MAX_POINTS = 250_000
MAX_QUERIES = 65_536
MAX_FACES = 4096
MAX_MESH_PAIRS = 16_384
MAX_BOX_PAIRS = 524_288


def same(actual, expected, reason):
    # JSON numbers, booleans and nulls must keep their recorded types.
    require(guard._signature(actual) == guard._signature(expected), reason)


def check_ply(path, role, expected, engine, cancelled, *, triangles=False):
    """Bound plyfile allocations. Only the separate mesh audit accepts face lists."""
    require(path.is_file() and path.resolve().suffix.lower() == ".ply", role + "_ply_required")
    require(path.stat().st_size <= 16*MIB, "ply_too_large")
    require(engine._sha(path, cancelled) == expected, role + "_hash_mismatch")
    with path.open("rb") as stream:
        header = stream.read(16384)
        end = header.find(b"\nend_header")
        require(end >= 0 and header[end:].startswith((b"\nend_header\n", b"\nend_header\r\n")),
                "unsupported_ply_header")
        lines = header[:end].replace(b"\r\n", b"\n").split(b"\n")
        require(lines[0] == b"ply" and all(b"\r" not in line for line in lines), "unsupported_ply_header")
        fields, count = 0, None
        face_element = face_list = False
        for line in lines[1:]:
            parts = line.split()
            if triangles and parts[:2] == [b"element", b"face"]:
                require(count is not None and not face_element and len(parts) == 3 and parts[2].isdigit()
                        and len(parts[2]) <= 9 and 0 < int(parts[2]) <= MAX_FACES, "mesh_face_limit")
                face_element = True
            elif face_element and parts[:1] == [b"property"]:
                require(not face_list and len(parts) == 5 and parts[1] == b"list"
                        and parts[2] in (b"uchar", b"uint8") and parts[3] in (b"int", b"int32", b"uint", b"uint32")
                        and parts[4] in (b"vertex_indices", b"vertex_index"), "unsupported_face_layout")
                face_list = True
            elif parts[:1] == [b"element"]:
                require(count is None and len(parts) == 3 and parts[1] == b"vertex"
                        and parts[2].isdigit() and len(parts[2]) <= 9, "scalar_vertex_only")
                count = int(parts[2])
            elif parts[:1] == [b"property"]:
                require(len(parts) == 3 and parts[1] != b"list", "scalar_vertex_only")
                fields += 1
            else:
                require(parts and parts[0] in (b"format", b"comment", b"obj_info"), "unsupported_ply_header")
        require(face_list == triangles, "unsupported_face_layout")
        require(count is not None and count <= MAX_POINTS and 3 <= fields <= 32, "ply_layout_limit")
        if any(line.split()[:2] == [b"format", b"ascii"] for line in lines):
            stream.seek(0)
            for i, line in enumerate(stream):
                if i % 4096 == 0:
                    engine._poll(cancelled)
                require(len(line) <= 4096, "ply_line_limit")


def classify(engine, query, target, archived, box, threshold, cancelled):
    """Distances on the two disjoint target sets. Never choose a single nearest index."""
    np = engine.np
    mask = engine._in_roi(target, box)

    def nearest(selection):
        engine._poll(cancelled)
        points = target[selection]
        if not len(points):
            return np.full(len(query), np.inf)
        return engine._distances(query, dict(kind="points", points=points), cancelled)[0]

    inside, outside = nearest(mask), nearest(~mask)
    require(np.array_equal(np.minimum(inside, outside), archived), "support_minimum_mismatch")
    # Same float64 XYZ, three squared differences, sum and square root.
    # Allow a conservative rounding band and a floor for subnormal squares.
    good = np.isfinite(archived)
    labels = np.full(len(query), 3, dtype=np.uint8)
    labels[good & (inside < outside)] = 0
    labels[good & (outside < inside)] = 1
    both = np.isfinite(inside) & np.isfinite(outside)
    x, y = inside[both], outside[both]
    info = np.finfo(np.float64)
    close = np.abs(x-y) <= 64*info.eps*np.maximum(x, y) + np.sqrt(info.tiny)
    labels[np.flatnonzero(both)[close]] = 2
    hits = good & (archived <= threshold)

    def counts(selected):
        return dict(zip(CLASSES, np.bincount(selected, minlength=len(CLASSES)).tolist()))

    return dict(query_count=len(query), support=counts(labels), within_threshold=counts(labels[hits]),
                by_archive_row=[CLASSES[i] for i in labels])


def audit(args):
    return _replay(args)


def _replay(args, mesh_classifier=None, *, certified=False):
    """Both entry points must reproduce the entire original archive before any classification."""
    mesh_mode = mesh_classifier is not None
    source = record.SOURCE.read_bytes()
    from native.worker import geometry_evaluation as worker
    from native.backend import geometry_evaluation as engine
    np = engine.np
    cancelled = worker._InputCancellation()
    engine._poll(cancelled)
    require(args.report.is_file() and args.report.stat().st_size <= 2*MIB, "report_missing_or_too_large")
    report, digest = read_report(args.report)
    require(args.label.strip() and args.label.isprintable() and len(args.label) <= 128, "invalid_label")
    require(args.evaluator_records.is_file(), "evaluator_record_missing")
    row = dict(label=args.label, report_sha256=digest, conditions={})
    binding = guard._evaluator_records(args.evaluator_records, [row])
    require(binding["records_sha256"] == args.records_sha256, "record_hash_mismatch")
    require(binding["status"] == "same" and set(binding["fields"]) == {"source_sha256", "environment"},
            "report_or_declaration_mismatch")
    declaration = row["conditions"]["evaluator_declaration"]

    def check_source():
        require(record._source_digest(source, worker.evaluate_geometry) == declaration["source_sha256"],
                "evaluator_source_mismatch")

    check_source()
    roles = dict(candidate=args.candidate.absolute(), reference=args.reference.absolute())
    original = report["request"]
    require(set(original) <= {"schema", "evaluation_frame", "candidate", "reference", "sampling",
                              "coverage_threshold", "roi", "quantiles", "dimensions", "metadata",
                              "diagnostic_registration"} and original.get("diagnostic_registration") is None
            and "diagnostic_registration" not in report and original.get("dimensions", []) == report["dimensions"] == [],
            "main_distances_only")
    kinds = {role: report[role]["kind"] for role in ROLES}
    if mesh_mode:
        require("mesh" in kinds.values(), "mesh_target_required")
    for role in ROLES:
        d = original[role]
        require(isinstance(d.get("path"), str) and d["path"] and "manifest_path" not in d
                and d.get("kind", kinds[role]) == kinds[role]
                and (kinds[role] == "points" or (mesh_mode and kinds[role] == "mesh")),
                "direct_mesh_or_points_only" if mesh_mode else "direct_c2c_ply_only")
    request, identities, search = worker._replay_request(report, roles)
    evaluation = request["evaluation_frame"]
    require(set(evaluation) == {"id", "unit"} and isinstance(evaluation["id"], str) and evaluation["id"]
            and evaluation["unit"] in engine._UNITS, "known_evaluation_frame_required")
    same(report["evaluation_frame"], evaluation, "frame_mismatch")
    same(report["alignment"], dict(main="explicit_recorded_known_transforms", automatic_registration=False),
         "alignment_mismatch")
    provenance = request["reference"]["provenance"]
    require(provenance["role"] == "independent_reference" and isinstance(provenance["source"], str)
            and provenance["source"], "reference_declaration_required")
    box = engine._roi(request.get("roi"), evaluation)
    require(box is not None, "closed_roi_required")
    same(report["roi"], dict(bounds=request["roi"], definition="query_samples_in_closed_aabb_targets_not_clipped",
         count_semantics="requested_count_before_ROI_finite_samples_after_ROI"), "roi_mismatch")
    threshold = engine._number(request["coverage_threshold"], "threshold", positive=True)
    sampling = request["sampling"]
    n, seed = sampling["count"], sampling["seed"]
    require(set(sampling) == {"count", "seed"} and type(n) is int and 1 <= n <= 1_000_000
            and type(seed) is int and 0 <= seed < 2**32, "point_sampling_required")
    levels = request.get("quantiles", [0., .5, .9, .95, .99, 1.])
    require(isinstance(levels, list) and 1 <= len(levels) <= 256, "quantile_limit")
    levels = [engine._number(q, "quantile") for q in levels]
    require(len(set(levels)) == len(levels) and all(0 <= q <= 1 for q in levels), "invalid_quantiles")
    distance_sha = guard._digest(report["artifacts"]["distances"]["sha256"])
    require(args.distances.is_file() and args.distances.stat().st_size <= 6*MIB, "archive_missing_or_too_large")
    with args.distances.open("rb") as stream:
        raw = stream.read(6*MIB+1)
    require(len(raw) <= 6*MIB and hashlib.sha256(raw).hexdigest() == distance_sha, "archive_hash_mismatch")
    for role, path in roles.items():
        check_ply(path, role, identities[role][0], engine, cancelled, triangles=kinds[role] == "mesh")
    require(not os.path.samefile(*roles.values()), "reference_is_candidate")

    geometry, queries, distances = {}, {}, {}
    replay = dict(requested_count=n, seed=seed, by_role={}, numpy_version=np.__version__,
                  generator="numpy.RandomState.MT19937", mesh_sampling=engine._MESH_SAMPLING,
                  reference_grid_shape=None, reference_grid_definition=None, filters="none",
                  point_sampling="all_points_or_seeded_without_replacement")
    for role, path in roles.items():
        g = engine._load(request[role], evaluation, path.parent, cancelled, mesh_search=search,
                         expected=identities[role])
        sample_size = n if g["kind"] == "mesh" else min(n, len(g["points"]))
        require(g["kind"] == kinds[role] and sample_size <= MAX_QUERIES, "query_limit")
        geometry[role] = g
        # Paths may move. Every other source field, including the applied
        # transform, must match what the evaluator reconstructs today.
        same(dict(report[role], path=g["source"]["path"]), g["source"], role + "_identity_mismatch")
        role_seed = seed if role == "candidate" else seed ^ 0x6A09E667
        points, replay["by_role"][role] = engine._sample(g, n, role_seed)
        queries[role] = points[engine._in_roi(points, box)]
        replay[role+"_outside_roi"] = len(points) - len(queries[role])
    same(report["sampling"], replay, "sampling_mismatch")
    require(len(geometry["reference"]["points"]), "empty_reference")
    a, b = queries["candidate"], queries["reference"]
    status = ("no_reconstruction" if not len(geometry["candidate"]["points"]) else
              "no_reference_samples_in_roi" if not len(b) else
              "no_reconstruction_samples_in_roi" if not len(a) else "measured")
    require(report["status"] == status, "status_mismatch")
    directions = (ROLES, ROLES[::-1])
    if mesh_mode:
        pairs = sum(len(queries[r]) * len(geometry[t]["faces"]) for r, t in directions)
        if certified:
            require(pairs <= MAX_BOX_PAIRS, "mesh_box_pair_limit")
        else:
            require(pairs <= MAX_MESH_PAIRS, "mesh_pair_limit")
    for role, target in directions:
        d, method = engine._distances(queries[role], geometry[target], cancelled, mesh_search=search)
        distances[role] = d
        same(report[role+"_to_"+target], dict(definition=method, statistics=engine._statistics(d, levels)),
             "distance_summary_mismatch")
    require(record._environment() == declaration["environment"], "evaluator_environment_mismatch")
    covered = np.isfinite(distances["reference"]) & (distances["reference"] <= threshold)
    same(report["completeness"], dict(threshold=threshold, unit=evaluation["unit"], reference_sample_count=len(b),
         covered_count=int(covered.sum()), missing_count=int((~covered).sum()),
         coverage_fraction=float(covered.mean()) if len(b) else None,
         point_cloud_limitation="nearest_point_coverage_is_sampling_density_dependent_not_continuous_surface_certification"),
         "coverage_mismatch")

    # Reproduce the five official arrays in order. No archive parsing,
    # decompression, pickle, temporary output or embedded path resolution.
    rebuilt = io.BytesIO()
    np.savez(rebuilt, candidate_points=a, reference_points=b, candidate_distances=distances["candidate"],
             reference_distances=distances["reference"], reference_covered=covered)
    require(rebuilt.getvalue() == raw, "archive_replay_mismatch")
    engine._poll(cancelled)
    result = {}
    for role, target in directions:
        key = role+"_to_"+target
        if mesh_mode:
            result[key] = mesh_classifier(engine, queries[role], geometry[target], distances[role],
                                          box, threshold, cancelled)
        else:
            result[key] = classify(engine, queries[role], geometry[target]["points"], distances[role],
                                   box, threshold, cancelled)
    for path, pin in [(args.evaluator_records, args.records_sha256), (args.report, digest),
                      (args.distances, distance_sha), *[(roles[r], identities[r][0]) for r in ROLES]]:
        require(engine._sha(path, cancelled) == pin, "input_changed")
    check_source()
    engine._poll(cancelled)
    return dict(status="audited", report_status=status, records_sha256=args.records_sha256,
                report_sha256=digest, source_sha256=declaration["source_sha256"], distances_sha256=distance_sha,
                input_sha256={r: identities[r][0] for r in ROLES}, archive_bytes_match=True,
                threshold=threshold, unit=evaluation["unit"],
                target_scope="full_finite_triangles" if mesh_mode else "full_point_cloud",
                external_provenance_verified=False, directions=result)


def main():
    return _cli(audit, __doc__)


def _cli(auditor, description, *, mesh=False):
    parser = argparse.ArgumentParser(description=description, allow_abbrev=False)
    for name in ("evaluator-records", "report", "distances", "candidate", "reference"):
        parser.add_argument("--"+name, type=Path, required=True)
    parser.add_argument("--records-sha256", required=True)
    parser.add_argument("--label", required=True)
    if mesh:
        parser.add_argument("--certify-boxes", action="store_true",
                            help="Exact box pruning / 严格包围盒排除 / 厳密な境界箱による除外 "
                                 "(524288 pairs, 16384 projections)")
    args = parser.parse_args()
    try:
        result = auditor(args)
    except KeyboardInterrupt:
        reason = "geometry_evaluation_cancelled"
    except Incomplete as error:
        reason = str(error)
    except Exception as error:
        reason = getattr(error, "code", None) or (
            "dependency_missing" if isinstance(error, ImportError) else
            "file_unavailable" if isinstance(error, OSError) else "invalid_or_incomplete_evidence")
    else:
        print(json.dumps(result, allow_nan=False))
        return 0
    print(json.dumps(dict(status="unknown", reason=reason)))
    return 130 if reason == "geometry_evaluation_cancelled" else 2


if __name__ == "__main__":
    sys.exit(main())
