# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Check independent geometry reports without re-evaluation or ranking.
只读核对独立几何报告，不复算、不排名。独立した幾何評価の要約のみ照合し、再計算や順位付けは行いません。
0 comparable summaries / 记录条件一致 / 記録条件が一致, 2 input error / 输入错误 / 入力エラー,
3 unknown / 未知 / 不明, 4 not comparable / 条件不符 / 条件不一致.
"""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import re
import sys

# Adapted from the RC26 comparison preflight (fdc8deed). No evaluator imports.
SCHEMA = "gsw.geometry_evaluation_request/1"
_UNITS = {"m": 1., "cm": .01, "mm": .001}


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


def _vector(v, size=3):
    return (isinstance(v, list) and len(v) == size and
            all(type(x) in (int, float) and math.isfinite(x) for x in v))


def _check_transform(record, frame, actual, field):
    """Check the declarations in the v1 summary only. Never move coordinates."""
    unit, source_frame = record["unit"], record["frame"]
    metres = record.get("meters_per_unit")
    if metres is None:
        metres = _UNITS[unit]
    _require(isinstance(unit, str) and unit.strip() and unit != "unknown" and _number(metres) > 0
             and math.isclose(metres, _UNITS.get(unit, metres), rel_tol=1e-12), field)
    ratio = metres / _UNITS[frame["unit"]]
    t = record["to_evaluation"]
    _require(isinstance(source_frame, str) and source_frame.strip() and t["input_frame"] == source_frame
             and t["output_frame"] == frame["id"] and t.get("applied", False) is False
             and set(t) <= {"s", "R", "t", "input_frame", "output_frame", "applied", "provenance"}
             and _number(t["s"]) > 0 and _vector(t["t"]), field)
    rotation = t["R"]
    _require(isinstance(rotation, list) and len(rotation) == 3 and all(map(_vector, rotation)), field)
    for i in range(3):
        for j in range(3):
            dot = sum(r[i] * r[j] for r in rotation)
            _require(abs(dot - int(i == j)) <= 1e-10, field)
    (a, b, c), (d, e, f), (g, h, i) = rotation
    det = a * (e*i - f*h) - b * (d*i - f*g) + c * (d*h - e*g)
    _require(abs(det - 1) <= 1e-10 and _signature(actual["declared"]) == _signature(t)
             and actual["applied_once"] is True and _number(actual["declared_unit_conversion"]) == ratio > 0
             and _number(actual["scale_relative_to_unit_conversion"]) == t["s"] / ratio > 0
             and actual["authority"] == "explicit_user_recorded_known_transform_not_automatically_fitted", field)


def _check_roi(bounds, frame):
    if bounds is not None:
        low, high = bounds["min"], bounds["max"]
        _require(set(bounds) == {"frame", "unit", "min", "max"} and bounds["frame"] == frame["id"]
                 and bounds["unit"] == frame["unit"] and _vector(low) and _vector(high)
                 and low != high and all(a <= b for a, b in zip(low, high)), "roi")


def _check_sampling(role, query, count, seed, grid, actual):
    # Validate each role independently. Two equally incomplete records must not pass.
    if role == "reference":
        seed ^= 0x6A09E667
    if query["kind"] == "points":
        all_rows = query["vertices"] <= count
        expected = dict(method="all_point_rows" if all_rows else "point_rows_without_replacement",
                        seed_used=None if all_rows else seed,
                        weighting="equal_per_selected_row_including_duplicate_coordinates")
    elif query["kind"] == "mesh":
        expected = dict(method="triangle_area_weighted_uniform_barycentric", seed_used=seed)
    elif grid and role == "reference":
        expected = dict(method="analytic_patch_cell_centres", seed_used=None)
    else:
        expected = dict(method="uniform_analytic_patch", seed_used=seed)
    _require(_signature(actual) == _signature(expected), "sampling_by_role_" + role)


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
        u, v = record["axis_u"], record["axis_v"]
        _require(_vector(record["origin"]) and _vector(u) and _vector(v)
                 and abs(math.hypot(*u) - 1) <= 1e-10 and abs(math.hypot(*v) - 1) <= 1e-10
                 and abs(sum(a * b for a, b in zip(u, v))) <= 1e-10 and
                 all(_vector(r, 2) and r[0] < r[1] for r in (record["range_u"], record["range_v"])), role)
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
             and isinstance(source["unit"], str), role + "_frame")
    _check_transform(record, report["evaluation_frame"], source["transform"], role + "_transform")
    identity["scale"] = source["transform"]["declared"]["s"]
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
    _check_roi(roi["bounds"], frame)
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
             and sampling["numpy_version"].strip(), "sampling")
    _require(set(sampling["by_role"]) == {"candidate", "reference"}, "sampling_by_role")
    if grid is not None:
        _require(reference["kind"] == "bounded_analytic_plane" and isinstance(grid, list) and len(grid) == 2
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
        _check_sampling(role, query, count, seed, grid, sampling["by_role"][role])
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
        metrics[name] = dict(rmse=_number(stats["rmse"]), finite=finite, missing=absent, samples=total,
                             outside_roi=outside)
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


def _evaluator_records(filename, rows):
    """Compare user declarations only. Never infer a build from the schema or this checkout."""
    path = Path(filename)
    _require(path.is_file(), "evaluator_records_file_required")
    with path.open("rb") as stream:
        raw = stream.read(65536 + 1)
    _require(len(raw) <= 65536, "evaluator_records_too_large")
    records = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=_object)
    json.dumps(records, allow_nan=False)
    _require(isinstance(records, dict) and records.keys() <= {r["label"] for r in rows}, "invalid_evaluator_labels")
    fields = set()
    declarations = []
    for row in rows:
        record = records.get(row["label"])
        if record is None:
            row["evaluator_issue"] = "missing_declaration"
            continue
        _require(isinstance(record, dict) and record.keys() <=
                 {"report_sha256", "version", "source_sha256", "environment"}, "invalid_evaluator_record")
        bound = record.get("report_sha256")
        if bound is None or _digest(bound) != row["report_sha256"]:
            row["evaluator_issue"] = "missing_report_sha256" if bound is None else "report_sha256_mismatch"
            continue
        declared = {}
        for key in ("version", "source_sha256", "environment"):
            if key not in record:
                continue
            fields.add(key)
            value = record[key]
            if value is None:
                continue
            _require(isinstance(value, str) and len(value) <= 256 and value.isprintable(), "invalid_evaluator_field")
            if value.strip().casefold() in {"", "?", "-", "unknown", "n/a", "未知", "不明"}:
                continue
            declared[key] = _digest(value) if key == "source_sha256" else value
        if "conditions" in row:
            row["conditions"]["evaluator_declaration"] = declared
        declarations.append((row, declared))
    for row, declared in declarations:
        if declared.keys() != fields or not fields.intersection({"version", "source_sha256"}):
            row["evaluator_issue"] = "incomplete_declaration"
    status = "unknown"
    if not any("evaluator_issue" in row for row in rows):
        status = "same" if all(d == declarations[0][1] for _, d in declarations) else "different"
    return dict(status=status, verified=False, fields=sorted(fields), records_sha256=hashlib.sha256(raw).hexdigest())


def compare(reports, *, evaluator_records=None):
    """Suppress all scores if any summary is incomplete or protocols differ."""
    rows, measurements = [], []
    _require(2 <= len(reports) <= 64, "expected_2_to_64_reports")
    for label, filename in reports:
        _require(label.strip() and label.isprintable() and not any(r["label"] == label for r in rows), "unique_label_required")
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
    if evaluator_records is not None:
        result["evaluator_declarations"] = _evaluator_records(evaluator_records, rows)
        if result["evaluator_declarations"]["status"] == "unknown":
            return result
    if len(measurements) == len(rows):
        first = rows[0]["conditions"]
        mismatches = [key for key in first if any(row["conditions"][key] != first[key] for row in rows[1:])]
        if mismatches:
            result.update(status="not_comparable", mismatches=mismatches)
            for row in rows:
                row["differs_from_first"] = [k for k in mismatches if row["conditions"][k] != first[k]]
        else:
            result.update(status="comparable", conditions=first)
            for row, values in zip(rows, measurements):
                del row["conditions"]
                row["measurements"] = values
    return result

# Column order matches the supplied labels. Raw values and machine identifiers are never translated.
_TEXT = {
    "zh_CN": ("记录条件一致", "记录不完整或无有效测量，无法直接比较", "条件不同，无法直接比较",
              "只核对摘要，不验证外部参考独立性、逐点配对或实际精度。覆盖率不代表面积。",
              "报告 | 候选框架/单位 × s | 候选→参考 RMSE 有限/总数 缺测 | 参考→候选 RMSE 有限/总数 缺测 | 覆盖/参考总数 有限超阈",
              "评价框架", "阈值", "请求数", "种子"),
    "en_US": ("Recorded conditions match", "Incomplete or unmeasured. Cannot compare", "Conditions differ. Cannot compare",
              "Summaries only. Independence, query pairing and physical accuracy are unverified. Coverage is not area.",
              "Report | Candidate frame/unit × s | Candidate→reference RMSE finite/total missing | Reference→candidate RMSE finite/total missing | Covered/reference total finite above threshold",
              "Evaluation frame", "Threshold", "Requested", "Seed"),
    "ja_JP": ("記録条件が一致", "記録不足または未測定のため直接比較できません", "条件が異なるため直接比較できません",
              "要約のみ照合。参照の独立性、点の対応、実精度は未検証です。被覆率は面積を表しません。",
              "レポート | 候補座標系/単位 × s | 候補→参照 RMSE 有限/総数 欠測 | 参照→候補 RMSE 有限/総数 欠測 | 被覆/参照総数 有限の閾値超過",
              "評価座標系", "閾値", "要求数", "シード"),
}


_EVALUATOR_TEXT = {
    "zh_CN": ("评价器声明{}，实际版本未核实。", "一致", "不同", "未知"),
    "en_US": ("Evaluator declarations {}. Actual build unverified.", "match", "differ", "unknown"),
    "ja_JP": ("評価プログラムの申告内容は{}。実際の版は未確認です。", "一致", "不一致", "不明"),
}


def _table(result, language):
    t = _TEXT[language]
    status = result["status"]
    lines = [t[{"comparable": 0, "unknown": 1, "not_comparable": 2}[status]], t[3]]
    if "evaluator_declarations" in result:
        e = _EVALUATOR_TEXT[language]
        info = result["evaluator_declarations"]
        index = {"same": 1, "different": 2, "unknown": 3}[info["status"]]
        lines.append(e[0].format(e[index]) + " | " + (", ".join(info["fields"]) or "-"))
    if status != "comparable":
        for row in result["reports"]:
            reason = row.get("unknown") or ", ".join(row.get("differs_from_first", []))
            if "evaluator_issue" in row:
                reason = ", ".join(filter(None, (reason, row["evaluator_issue"])))
            lines.append(f"{row['label']} | {row['reported_status']} | {reason or '-'}")
        return "\n".join(lines)
    c = result["conditions"]
    frame, plan = c["evaluation_frame"], c["sampling"]
    lines.extend([f"{t[5]} {frame['id']} ({frame['unit']}) | {t[6]} ≤ {c['threshold']} {frame['unit']} | "
                  f"{t[7]} {plan['requested_count']} | {t[8]} {plan['seed']}", t[4]])

    def direction(d):
        return f"{d['rmse']} {d['finite']}/{d['samples']} {d['missing']}"

    for row in result["reports"]:
        m, src = row["measurements"], row["candidate"]
        coverage = m["completeness"]
        lines.append(f"{row['label']} | {src['frame']}/{src['unit']} × {src['scale']} | "
                     f"{direction(m['candidate_to_reference'])} | {direction(m['reference_to_candidate'])} | "
                     f"{coverage['covered']}/{coverage['denominator']} {coverage['finite_above_threshold']}")
    return "\n".join(lines)


_DIRECTION_FIELDS = ("rmse", "samples", "finite", "missing", "outside_roi")
_CSV_GROUPS = (
    ("candidate_to_reference", "candidate_to_reference", _DIRECTION_FIELDS),
    ("reference_to_candidate", "reference_to_candidate", _DIRECTION_FIELDS),
    ("coverage", "completeness", ("covered", "denominator", "fraction", "finite_above_threshold", "missing")),
)


def _write_csv(result):
    """Project the validated comparison only. A refused group has no data rows."""
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["label_text", "report_sha256", "distances_sha256", "unit", "threshold", "seed",
                     "reference_kind", "reference_sha256", "reference_definition_sha256", "reference_manifest_sha256",
                     "candidate_method", "candidate_seed_used", "reference_method", "reference_seed_used",
                     "evaluator_declaration_status"] +
                    [f"{prefix}_{field}" for prefix, _, fields in _CSV_GROUPS for field in fields])
    if result["status"] != "comparable":
        print(result["status"], file=sys.stderr)
        return
    c = result["conditions"]
    reference, plan = c["reference"], c["sampling"]
    roles = plan["by_role"]
    for row in result["reports"]:
        # Only the explicitly supplied label is free text. Always start its cell with a literal word.
        writer.writerow(["Label " + row["label"], row["report_sha256"], row["distances_sha256"],
                         c["evaluation_frame"]["unit"], c["threshold"], plan["seed"],
                         reference["kind"], reference.get("sha256"), reference.get("definition_sha256"),
                         reference.get("manifest_sha256"), roles["candidate"]["method"], roles["candidate"]["seed_used"],
                         roles["reference"]["method"], roles["reference"]["seed_used"],
                         result.get("evaluator_declarations", {}).get("status")] +
                        [row["measurements"][group][field] for _, group, fields in _CSV_GROUPS for field in fields])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--report", nargs=2, action="append", required=True, metavar=("LABEL", "JSON"),
                        help="Repeat for each report / 每份报告各写一次 / 各レポートに指定")
    parser.add_argument("--language", choices=_TEXT, default="zh_CN",
                        help="Table language / 表格语言 / 表の言語")
    output = parser.add_mutually_exclusive_group()
    output.add_argument("--json", action="store_true",
                        help="Details on stdout / 标准输出详细 JSON / 詳細を標準出力に表示")
    output.add_argument("--csv", action="store_true",
                        help="CSV on stdout for comparable rows only / 仅输出可比较行的 CSV / 比較可能な行のみ CSV 出力")
    parser.add_argument("--evaluator-records", metavar="FILE",
                        help="Compare unverified evaluator declarations by label and report SHA-256 / "
                             "按标签和报告 SHA-256 对照未核实的评价器声明 / "
                             "ラベルとレポートの SHA-256 で未検証の評価プログラム申告を照合")
    args = parser.parse_args(argv)
    try:
        result = compare(args.report, evaluator_records=args.evaluator_records)
        if args.csv:
            _write_csv(result)
        else:
            print(json.dumps(result, indent=2, allow_nan=False) if args.json else _table(result, args.language))
        return {"comparable": 0, "unknown": 3, "not_comparable": 4}[result["status"]]
    except (ValueError, OSError, RecursionError) as error:
        print("Comparison failed / 对照失败 / 照合失敗", error, file=sys.stderr)
        return 2


if __name__ == "__main__":
    # Piped CLI output is read as UTF-8. Leave terminals and imported main() alone.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure") and not stream.isatty():
            stream.reconfigure(encoding="utf-8", errors=stream.errors)
    sys.exit(main())
