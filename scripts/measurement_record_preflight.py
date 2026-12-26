"""核对定尺度报告和尺度观测表，不修改文件，也不判断模型精度。
Compare a scale solution with its observations CSV offline. Files stay unchanged.
スケール設定レポートと観測表を読み取り専用で照合します。実測精度は評価しません。
"""

import argparse
import csv
from decimal import Decimal, InvalidOperation
import hashlib
import io
import json
import math
from pathlib import Path
import re
import unicodedata


CODES = {"match": 0, "mismatch": 1, "unknown": 2, "invalid": 3}
SCHEMA = "gsw.scale_observations/1"
IDENTITY = ("input_data_identity", "request_sha256", "solution_sha256", "report_sha256")
CONTEXT = ("source_kind", "layer_id", "source_name", "input_unit",
           "input_scale_status", "input_meters_per_unit")
UNITS = {"m": 1., "cm": .01, "mm": .001}
NO_PAIR = "scale_only_requires_two_heldout_control_points"
MIB = 1024 * 1024


class Finding(Exception):
    def __init__(self, status, field, row=None):
        self.result = {"pair_status": status, "field": field}
        if row is not None:
            self.result["row_number"] = row


def require(condition, field, status="invalid", row=None):
    if not condition:
        raise Finding(status, field, row)


def unique(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), "duplicate_json_key")
    return result


def finite(token):
    number = float(token)
    require(math.isfinite(number) and (number != 0 or Decimal(token) == 0), "number")
    return number


def parse(text):
    return json.loads(text, object_pairs_hook=unique, parse_constant=finite, parse_float=finite)


def digest(value):
    # Same canonical form as native/backend/scale_constraints.py. Keep 1.0 distinct from 1.
    data = json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=False, allow_nan=False)
    return hashlib.sha256(data.encode()).hexdigest()


def numeric(value, field, positive=False):
    require(type(value) in (int, float) and math.isfinite(value) and
            (not positive or value > 0), field)
    return value


def check_report(report):
    require(report["schema"] == "gsw.scale_solution/1", "report_schema", "unknown")
    require(report["solver"] == "gsw.weighted_scale_constraints" and
            type(report["solver_version"]) is int and report["solver_version"] == 1,
            "solver_version", "unknown")
    raw, canonical = report["request"], report["canonical_request"]
    for request in (raw, canonical):
        require(request["schema"] == "gsw.scale_constraints/1", "request_schema", "unknown")
        require(request["input_frame"] == "source" and request["mode"] in ("scale_only", "sim3"),
                "request_frame_or_mode", "unknown")
    for key in ("input_data_identity", "request_sha256", "canonical_request_sha256", "solution_sha256"):
        require(report[key], key, "unknown")
        require(re.fullmatch("[0-9a-f]{64}", report[key]), key)
    for key in ("request", "canonical_request", "solution"):
        value = report[key] if key != "solution" else {
            k: v for k, v in report.items() if k != "solution_sha256"}
        require(digest(value) == report[key + "_sha256"], key + "_sha256", "mismatch")
    require(raw["input_data_identity"] == canonical["input_data_identity"] == report["input_data_identity"],
            "input_data_identity", "mismatch")
    require(raw["mode"] == canonical["mode"], "mode", "mismatch")
    require(report["scope"] == "scale_and_reference_constraint_agreement" and
            report["model_geometry_accuracy"] == "not_measured", "scope", "unknown")
    transform = report["source_to_metric"]
    require(type(transform["version"]) is int and transform["version"] == 1 and
            transform["input_frame"] == "source" and transform["output_frame"] == "metric",
            "transform", "unknown")
    numeric(transform["s"], "solution_meters_per_source_unit", positive=True)
    require(report["fit"]["accepted"] is True, "fit")
    checks = report["independent_checks"]
    require(checks["status"] in ("pass", "fail", "unverified", "not_provided"), "checks")
    results = {}
    for role, group in (("fit", report["fit"]), ("check", checks)):
        for item in group["per_constraint"]:
            key = item["id"]
            require(isinstance(key, str) and key.strip() and key not in results
                    and item["role"] == role, "result_id")
            results[key] = item
    require(report["fit"]["per_constraint"], "fit_rows")
    verdicts = [item["status"] for item in checks["per_constraint"]]
    require(all(v in ("fail", "unverified", "pass") for v in verdicts), "row_status")
    overall = next((v for v in ("fail", "unverified", "pass") if v in verdicts), "not_provided")
    require(overall == checks["status"], "independent_checks_status", "mismatch")
    require(0 < len(raw["constraints"]) == len(canonical["constraints"]) == len(results), "constraint_count")
    return results


def matches(text, expected):
    # Qt serializes object values as compact JSON, numbers as round-trip decimals.
    if expected is None:
        return text == ""
    if isinstance(expected, str):
        first = unicodedata.normalize("NFKC", expected).strip()
        if expected.startswith(("'", "\t", "\r", "\n")) or first.startswith(("=", "+", "-", "@")):
            expected = "'" + expected
        return text == expected
    if isinstance(expected, bool):
        return text == ("true" if expected else "false")
    if isinstance(expected, (list, dict)):
        # Embedded JSON can lose the decimal point on integral doubles. Never equate true with 1.
        actual = json.loads(text, object_pairs_hook=unique, parse_float=Decimal, parse_constant=finite)
        return same_json(actual, expected)
    if not re.fullmatch(r"-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?(?:[eE][+-]?[0-9]+)?", text):
        return False
    return Decimal(text) == Decimal(str(expected))


def same_json(left, right):
    if isinstance(right, dict):
        return isinstance(left, dict) and left.keys() == right.keys() and all(
            same_json(left[k], v) for k, v in right.items())
    if isinstance(right, list):
        return isinstance(left, list) and len(left) == len(right) and all(
            same_json(a, b) for a, b in zip(left, right))
    if type(right) in (int, float):
        return type(left) in (int, Decimal) and left == Decimal(str(right))
    return type(left) is type(right) and left == right


def project(report, index, results):
    """Project original rows in order, joining fit/check results by ID, never by position."""
    request = report["request"]
    raw = request["constraints"][index]
    normalized = report["canonical_request"]["constraints"][index]
    result = results.pop(raw["id"], None)
    require(result is not None and all(raw[k] == normalized[k] == result[k]
                                       for k in ("id", "kind", "role")), "constraint_id")
    kind = raw["kind"]
    require(kind in ("distance", "baseline", "control"), "kind", "unknown")
    require(raw["reference_unit"] in UNITS and raw["reference_unit"] == normalized["reference_unit"],
            "reference_unit")
    control, baseline = kind == "control", kind == "baseline"
    origin = raw.get("provenance", {})
    status = "fit_accepted" if raw["role"] == "fit" else result["status"]
    require(status in ("fit_accepted", "pass", "fail", "unverified"), "row_status")
    semantics = result.get("residual_semantics",
                           "point_vector_norm" if control else "absolute_distance_difference")
    for key in ("reference_id", "id"):
        require(isinstance(raw[key], str) and raw[key].strip(), key)
    if "independent_of_fit" in raw:
        require(type(raw["independent_of_fit"]) is bool, "independent_of_fit")
    if "reference_sigma" in raw:
        numeric(raw["reference_sigma"], "reference_sigma", True)
        numeric(normalized["reference_sigma_m"], "reference_sigma_m", True)
    else:
        require(normalized["reference_sigma_m"] is None, "reference_sigma_m", "mismatch")
    if result["residual_m"] is None:
        require(control and request["mode"] == "scale_only" and status == "unverified"
                and semantics == NO_PAIR, "residual_m")
    else:
        require(numeric(result["residual_m"], "residual_m") >= 0 and semantics != NO_PAIR, "residual_m")
    expected = dict(
        input_frame="source", mode=request["mode"], solution_meters_per_source_unit=report["source_to_metric"]["s"],
        constraint_id=raw["id"], kind=kind, role=raw["role"], reference_id=raw["reference_id"],
        measurement_id=origin.get("measurement_id"), reference_source=origin.get("source"),
        uncertainty_notes=origin.get("uncertainty_notes"), view_a=raw["view_a"] if baseline else None,
        view_b=raw["view_b"] if baseline else None, reference_unit=raw["reference_unit"],
        reference_distance=None if control else numeric(raw["reference_distance"], "reference_distance", True),
        reference_sigma=raw.get("reference_sigma"), reference_sigma_m=normalized["reference_sigma_m"],
        weight=numeric(normalized["weight"], "weight", True), independent_of_fit=raw.get("independent_of_fit"),
        residual_semantics=semantics, row_status=status, independent_checks_status=report["independent_checks"]["status"],
        model_geometry_accuracy=report["model_geometry_accuracy"], scope=report["scope"], row_json=raw)
    for field in ("tolerance_m", "numerical_allowance_m", "predicted_distance_m", "signed_residual_m", "residual_m"):
        expected[field] = None if control and field in ("predicted_distance_m", "signed_residual_m") else result[field]
        if expected[field] is not None:
            numeric(expected[field], field)
    for field, prefix, used in (("source_a", "source_a", not control), ("source_b", "source_b", not control),
                                ("source_xyz", "source", control), ("reference_xyz", "reference", control)):
        vector = raw.get(field) if used else None
        if used and (not baseline or field in raw):
            require(isinstance(vector, list) and len(vector) == 3, field)
            for value in vector:
                numeric(value, field)
        for axis, value in zip("xyz", vector if vector is not None else (None, None, None)):
            expected[prefix + "_" + axis] = value
    return expected


def input_scale(row):
    # The six context columns only exist in the CSV. Never recover a missing ratio from s.
    unit, status, ratio = (row[k] for k in CONTEXT[-3:])
    require(row["source_kind"] in ("model", "dataset") and unit and status, "csv_context", "unknown")
    if unit == "unknown":
        require(not ratio and status != "ply_header_declared", "input_meters_per_unit")
        return unit, None
    require(ratio, "input_meters_per_unit", "unknown")
    value = numeric(parse(ratio), "input_meters_per_unit", True)
    require(status != "arbitrary", "input_scale_status")
    if status == "ply_header_declared":
        require(unit in UNITS and value == UNITS[unit], "input_meters_per_unit")
    return (unit if unit in (*UNITS, "source_units") else "other"), value


def read_limited(path, limit):
    with path.open("rb") as stream:
        data = stream.read(limit * MIB + 1)
    require(len(data) <= limit * MIB, "size_limit", "unknown")
    return data


def compare(report_path, csv_path):
    blob = read_limited(report_path, 16)
    report = parse(blob.decode("utf-8-sig"))
    results = check_report(report)
    identity = dict(report_sha256=hashlib.sha256(blob).hexdigest(),
                    **{key: report[key] for key in IDENTITY[:-1]})
    data = read_limited(csv_path, 64).decode("utf-8-sig")
    table = csv.reader(io.StringIO(data, newline=""), strict=True)
    header = next(table, [])
    require(header and "schema" in header, "csv_schema", "unknown")
    require(len(set(header)) == len(header), "duplicate_header")
    count = len(results)
    unavailable = 0
    for index in range(count):
        number = index + 1
        cells = next(table, None)
        require(cells is not None, "row_count", "unknown" if not index else "mismatch", number)
        require(len(header) == len(cells), "column_count", "invalid", number)
        row = dict(zip(header, cells))
        require(row["schema"] == SCHEMA, "csv_schema", "unknown", number)
        expected = project(report, index, results)
        if not index:
            columns = {"schema", "row_number", *IDENTITY, *CONTEXT, *expected}
            missing = columns - row.keys()
            if missing:
                raise Finding("unknown", min(missing))
            require(columns == row.keys(), "csv_columns", "unknown")
            first = row
            unit, ratio = input_scale(first)
        for key, value in identity.items():
            require(row[key], key, "unknown", number)
            require(row[key] == value, key, "mismatch", number)
        require(row["row_number"] == str(number), "row_number", "mismatch", number)
        for field in CONTEXT:
            require(first[field] == row[field], field, "mismatch", number)
        require(row["row_json"], "row_json", "unknown", number)
        for field, value in expected.items():
            require(matches(row[field], value), field, "mismatch", number)
        unavailable += expected["residual_m"] is None
    require(next(table, None) is None, "row_count", "mismatch", count + 1)
    statuses = ("ply_header_declared", "source_declared", "unknown", "arbitrary",
                "constraint_derived", "independently_checked")
    status = first["input_scale_status"]
    return dict(pair_status="match", report_sha256=identity["report_sha256"], rows=count,
                report_schema=report["schema"], csv_schema=SCHEMA, solver_version=report["solver_version"],
                csv_input_unit=unit, csv_input_meters_per_unit=ratio,
                csv_input_scale_status=status if status in statuses else "other", source_context_verification="unknown",
                solution_meters_per_source_unit=report["source_to_metric"]["s"],
                unavailable_residuals=unavailable, independent_checks_status=report["independent_checks"]["status"],
                model_geometry_accuracy="not_measured")


def review(report_path, csv_path):
    previous = csv.field_size_limit(64 * MIB)
    try:
        return compare(report_path, csv_path)
    except Finding as error:
        return error.result
    except KeyError as error:
        return {"pair_status": "unknown", "field": str(error.args[0])}
    except FileNotFoundError:
        return {"pair_status": "unknown", "field": "missing_file"}
    except (OSError, ValueError, TypeError, AttributeError, OverflowError, RecursionError,
            InvalidOperation, csv.Error):
        return {"pair_status": "invalid", "field": "format_or_value"}
    finally:
        csv.field_size_limit(previous)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("report", type=Path, help="定尺度报告 / Scale report / スケール設定レポート (JSON)")
    parser.add_argument("observations", type=Path, help="尺度观测表 / Scale observations / スケール観測表 (CSV)")
    args = parser.parse_args()
    result = review(args.report, args.observations)
    print(json.dumps(result, sort_keys=True, allow_nan=False))
    return CODES[result["pair_status"]]


if __name__ == "__main__":
    raise SystemExit(main())
