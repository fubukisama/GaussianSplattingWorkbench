# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Check independent geometry reports without re-evaluation or ranking.
只读核对独立几何报告，不复算、不排名。独立した幾何評価の要約のみ照合し、再計算や順位付けは行いません。
0 comparable / 同条件 / 比較可, 2 input or output error / 输入输出错误 / 入出力エラー,
3 unknown / 未知 / 不明, 4 not comparable / 条件不符 / 条件不一致.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native.backend.geometry_evaluation import SCHEMA, _roi, _transform


_DEFINITIONS = {
    "points": {"nearest_point_euclidean_scipy", "nearest_point_euclidean_numpy"},
    "mesh": {"point_to_triangle_surface_unsigned_float64", "point_to_triangle_surface_unsigned_float64_bvh_v1"},
    "bounded_analytic_plane": {"point_to_bounded_analytic_plane"},
}


def _require(condition, field):
    if not condition:
        raise ValueError(field)


def _digest(value):
    _require(isinstance(value, str) and re.fullmatch("[a-f0-9]{64}", value), "invalid_sha256")
    return value


def _signature(value):
    raw = json.dumps(value, sort_keys=True, allow_nan=False, separators=(",", ":"))
    return hashlib.sha256(raw.encode("ascii")).hexdigest()


def _count(value):
    _require(type(value) is int and value >= 0, "invalid_count")
    return value


def _number(value):
    _require(type(value) in (int, float) and math.isfinite(value) and value >= 0, "invalid_distance")
    return value


def _source(report, role):
    """Bind the v1 descriptor to the summary without following saved paths."""
    source, record = report[role], report["request"][role]
    kind = source["kind"]
    provenance = source["provenance"]
    _require(kind in _DEFINITIONS and isinstance(provenance, dict) and provenance == record.get("provenance", {}), role)
    if role == "reference":
        _require(provenance["role"] == "independent_reference" and isinstance(provenance["source"], str)
                 and provenance["source"].strip(), "reference_provenance")
    identity = dict(kind=kind, frame=source["frame"], unit=source["unit"], provenance_sha256=_signature(provenance))
    if kind == "bounded_analytic_plane":
        _require(record["kind"] == "plane_patch" and source["definition"] == record
                 and {"origin", "axis_u", "axis_v", "range_u", "range_v"} <= record.keys()
                 and not {"path", "manifest_path"}.intersection(record), role)
        identity["definition_sha256"] = _signature(record)
    else:
        digest = _digest(source["sha256"])
        vertices, faces = _count(source["vertices"]), _count(source["triangles"])
        _require(vertices > 0 and (faces > 0) == (kind == "mesh"), role)
        identity.update(sha256=digest, vertices=vertices, triangles=faces)
        if "manifest_path" in record:
            product = source["geometry_manifest"]
            geometry = product["geometry"]
            _require("path" not in record and kind == "points" and geometry["kind"] == "depth_point_cloud"
                     and geometry["surface_semantics"] == "appearance_proxy_not_material_boundary"
                     and geometry["sha256"] == digest and _count(geometry["point_count"]) == vertices,
                     "geometry_manifest")
            identity["manifest_sha256"] = _digest(product["sha256"])
            frame = geometry.get("frame_id") or geometry.get("frame")
            for name, value in (("frame", frame), ("unit", geometry["unit"]),
                                ("meters_per_unit", geometry.get("meters_per_unit"))):
                _require(record.get(name, value) == value, name)
                record = dict(record, **{name: value})
        else:
            _require("path" in record and "geometry_manifest" not in source
                     and record.get("kind") in (None, kind) and record.get("sha256", digest) == digest, role)
    _require(record["frame"] == source["frame"] and record["unit"] == source["unit"]
             and source["transform"]["applied_once"] is True
             and source["transform"] == _transform(record, report["evaluation_frame"])[3], role + "_transform")
    identity["transform_sha256"] = _signature(source["transform"])
    return identity


def _check(report, row):
    _require(report["schema"] == "gsw.geometry_evaluation/1" and report["request"]["schema"] == SCHEMA, "schema")
    request, frame = report["request"], report["evaluation_frame"]
    if isinstance(report["status"], str):
        row["reported_status"] = report["status"]
    _require(report["status"] == "measured", "not_measured")
    _require(set(frame) == {"id", "unit"} and frame == request["evaluation_frame"]
             and isinstance(frame["id"], str) and frame["id"].strip()
             and frame["unit"] in ("m", "cm", "mm"), "evaluation_frame")
    _require(report["alignment"]["main"] == "explicit_recorded_known_transforms"
             and report["alignment"]["automatic_registration"] is False, "alignment")
    independence = report["reference_independence"]
    _require(independence["basis"] == "user_declared_provenance" and independence["same_file_or_alias_refused"] is True
             and independence["external_provenance_independently_audited"] is False, "reference_independence")
    row["candidate"] = _source(report, "candidate")
    reference = _source(report, "reference")
    row["distances_sha256"] = _digest(report["artifacts"]["distances"]["sha256"])
    roi = report["roi"]
    _require(set(roi) == {"bounds", "definition", "count_semantics"} and roi["bounds"] == request.get("roi")
             and roi["definition"] == "query_samples_in_closed_aabb_targets_not_clipped"
             and roi["count_semantics"] == "requested_count_before_ROI_finite_samples_after_ROI", "roi")
    _roi(roi["bounds"], frame)
    sampling, plan = report["sampling"], request["sampling"]
    _require(set(plan) <= {"count", "seed", "reference_grid_shape"}, "sampling_options")
    count, seed = _count(sampling["requested_count"]), _count(sampling["seed"])
    grid = sampling["reference_grid_shape"]
    _require(count == _count(plan["count"]) and 0 < count <= 1_000_000 and seed == _count(plan["seed"])
             and seed < 2**32 and grid == plan.get("reference_grid_shape")
             and sampling["generator"] == "numpy.RandomState.MT19937"
             and sampling["mesh_sampling"] == "triangle_area_weighted_uniform_barycentric"
             and sampling["point_sampling"] == "all_points_or_seeded_without_replacement"
             and sampling["filters"] == "none" and isinstance(sampling["numpy_version"], str)
             and sampling["numpy_version"], "sampling")
    if grid is not None:
        _require(reference["kind"] == "bounded_analytic_plane" and len(grid) == 2
                 and _count(grid[0]) * _count(grid[1]) == count, "grid")
    _require(sampling["reference_grid_definition"] == ("analytic_patch_cell_centres" if grid else None), "grid")
    coverage = report["completeness"]
    threshold = _number(coverage["threshold"])
    _require(threshold == _number(request["coverage_threshold"]) > 0 and coverage["unit"] == frame["unit"], "threshold")
    contract = dict(reference=reference, evaluation_frame=frame, roi=roi, threshold=threshold,
                    sampling={k: v for k, v in sampling.items() if k != "candidate_outside_roi"})
    metrics = {}
    sources = {"candidate": row["candidate"], "reference": reference}
    for role, opposite in (("candidate", "reference"), ("reference", "candidate")):
        query, target = sources[role], sources[opposite]
        name = role + "_to_" + opposite
        direction = report[name]
        stats = direction["statistics"]
        _require(direction["definition"] in _DEFINITIONS[target["kind"]] and
                 stats["aggregation"] == "finite_distances_only_missing_count_and_completeness_reported_separately",
                 name + "_definition")
        total, finite = _count(stats["sample_count"]), _count(stats["finite_count"])
        absent = _count(stats["missing_or_nonfinite_count"])
        before_roi = min(count, query["vertices"]) if query["kind"] == "points" else count
        outside = _count(sampling[role + "_outside_roi"])
        _require(total + outside == before_roi and (roi["bounds"] is not None or outside == 0)
                 and finite > 0 and finite + absent == total, name + "_counts")
        contract[name] = direction["definition"]
        metrics[name] = dict(rmse=_number(stats["rmse"]), finite=finite, missing=absent, samples=total)
    reverse = metrics["reference_to_candidate"]
    denominator = _count(coverage["reference_sample_count"])
    covered = _count(coverage["covered_count"])
    _require(denominator == reverse["samples"] and covered <= reverse["finite"]
             and _count(coverage["missing_count"]) == denominator - covered
             and _number(coverage["coverage_fraction"]) == covered / denominator, "coverage_counts")
    contract["reference_sample_count"] = denominator
    metrics["completeness"] = dict(covered=covered, denominator=denominator, fraction=covered / denominator,
                                   finite_above_threshold=reverse["finite"] - covered, missing=reverse["missing"])
    row["conditions"] = contract
    return metrics


def _object(items):
    data = dict(items)
    _require(len(data) == len(items), "duplicate_json_key")
    return data


def compare(reports):
    """Suppress all scores if any summary is incomplete or protocols differ."""
    rows, measurements = [], []
    _require(2 <= len(reports) <= 64, "expected_2_to_64_reports")
    for label, filename in reports:
        _require(label.strip() and not any(r["label"] == label for r in rows), "unique_label_required")
        path = Path(filename)
        _require(path.is_file(), "report_file_required")
        with path.open("rb") as stream:
            raw = stream.read(16 * 1024 * 1024 + 1)
        _require(len(raw) <= 16 * 1024 * 1024, "report_too_large")
        report = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=_object)
        json.dumps(report, allow_nan=False)
        row = dict(label=label, report_sha256=hashlib.sha256(raw).hexdigest(), reported_status="unknown")
        rows.append(row)
        try:
            measurements.append(_check(report, row))
        except KeyError as error:
            row["unknown"] = "missing_" + str(error.args[0])
        except ValueError as error:
            row["unknown"] = str(error)
        except (AttributeError, IndexError, TypeError, OverflowError):
            row["unknown"] = "invalid_record"
    result = dict(schema="gsw.geometry_comparison/1", status="unknown", reports=rows,
                  paired_queries_verified=False, source_files_verified=False,
                  reference_independence_verified=False, scope="reported_main_summaries_only")
    if len(measurements) == len(rows):
        first = rows[0]["conditions"]
        mismatches = [key for key in first if any(row["conditions"][key] != first[key] for row in rows[1:])]
        if mismatches:
            result.update(status="not_comparable", mismatches=mismatches)
        else:
            result.update(status="comparable", conditions=first)
            for row, values in zip(rows, measurements):
                del row["conditions"]
                row["measurements"] = values
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", nargs=2, action="append", required=True, metavar=("LABEL", "JSON"),
                        help="Repeat for each report / 每份报告各写一次 / 各レポートに指定")
    parser.add_argument("--output", type=Path, required=True, help="New JSON / 新 JSON 文件 / 新規 JSON")
    args = parser.parse_args(argv)
    try:
        result = compare(args.report)
        data = json.dumps(result, indent=2, allow_nan=False) + "\n"
        with args.output.open("x", encoding="utf-8", newline="\n") as stream:
            stream.write(data)
        return {"comparable": 0, "unknown": 3, "not_comparable": 4}[result["status"]]
    except (ValueError, OSError, RecursionError) as error:
        print("Comparison failed / 对照失败 / 照合失敗:", error, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
