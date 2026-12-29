# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Read one Workbench v1 coordinate report. Never open its source or change the scene."""
import argparse
from fractions import Fraction
import json
import math
from pathlib import Path
import struct
import sys


FORMULA = "local = (global + displayShift) * displayScale"
UNITS = {"unknown": ("u", None), "metres": ("m", 1.), "centimetres": ("cm", .01),
         "millimetres": ("mm", .001)}
LIMIT = 1024 * 1024
NOTE = {
    "en": "Estimated float32 spacing per axis in source units (u = unlabeled). If a separation is near or below this step, check the original records. No accuracy, point loss, GPU or picking estimate.",
    "zh-CN": "按源单位估算各轴显示缓冲的 float32 间距，u 表示无单位标签。若点间距接近或小于此值，请核对原始记录。不能据此判断测量精度、丢点数、GPU 或拾取精度。",
    "ja": "元の単位で各軸の表示用 float32 の間隔を推定します。u は単位名なし。点の間隔が推定値と同程度か小さい場合は元の記録で確認してください。測量精度、欠落点数、GPU や選択の精度は判定できません。",
}
REFUSED = {
    "en": "No estimate. Check the original v1 coordinate JSON, bounds and unit declarations.",
    "zh-CN": "未估算。请核对原始 v1 坐标报告 JSON、范围和单位声明。",
    "ja": "推定できません。元の v1 座標レポート JSON、範囲、単位の宣言を確認してください。",
}


class Invalid(ValueError):
    pass


def require(condition, code):
    if not condition:
        raise Invalid(code)


def unique(pairs):
    obj = dict(pairs)
    require(len(obj) == len(pairs), "duplicate_key")
    return obj


def finite(value):
    require(type(value) in (float, int) and math.isfinite(value), "invalid_number")
    return float(value)


def vector(values):
    require(isinstance(values, list) and len(values) == 3, "invalid_vector")
    return tuple(map(finite, values))


def source_unit(report, c):
    require("unitConflict" not in report and c.get("validationError") == "", "metadata_warning")
    unit, declared, status = c.get("unit"), c.get("unitDeclared"), c.get("scaleStatus")
    require(isinstance(unit, str) and unit in UNITS and type(declared) is bool, "unknown_unit_rule")
    require(status in ("", "arbitrary", "source_declared", "constraint_derived",
                       "independently_checked"), "unknown_scale_rule")
    label, expected = UNITS[unit]
    if "metersPerCoordinate" in c:
        ratio = finite(c["metersPerCoordinate"])
        require(declared and ratio > 0 and status != "arbitrary", "invalid_unit_ratio")
        if expected is not None:
            require(abs(ratio - expected) <= 1e-12 * max(1., ratio), "conflicting_unit_ratio")
    else:
        require(declared == (expected is not None) and
                (status == "" or (status == "arbitrary" and not declared)), "inconsistent_unit")
    # No inference from CRS, original camera units, filenames or scene reference.
    return label


def axis_step(lo, hi, shift, scale):
    require(lo <= hi, "reversed_bounds")
    # Same binary64 operations as SceneCoordinateInfo::localFromGlobal.
    # The largest magnitude is at an endpoint. Round it *before* finding the
    # outward binary32 gap, including ties at a power of two and subnormals.
    magnitude = max(abs((x + shift) * scale) for x in (lo, hi))
    require(math.isfinite(magnitude), "local_overflow")
    try:
        bits, = struct.unpack(">I", struct.pack(">f", magnitude))
    except OverflowError:
        raise Invalid("local_overflow") from None
    require(bits <= 0x7f7fffff, "local_overflow")
    # Above the largest finite float there is no finite successor. The top
    # binade's spacing equals the inward gap there. Exponent 0 uses 2^-149.
    local_step = math.ldexp(1., max(1, bits >> 23) - 150)
    exact = Fraction(local_step) / Fraction(scale)
    step = float(exact)
    require(0 < step < math.inf, "unrepresentable_step")
    # Never round a non-dyadic division down when returning the estimate.
    if step < exact:
        step = math.nextafter(step, math.inf)
    require(math.isfinite(step), "unrepresentable_step")
    return step


def estimate(report):
    require(isinstance(report, dict) and type(report.get("schemaVersion")) is int
            and report["schemaVersion"] == 1 and report.get("displayTransformFormula") == FORMULA,
            "unsupported_report")
    c = report.get("coordinates")
    require(isinstance(c, dict) and c.get("valid") is True, "invalid_coordinates")
    label = source_unit(report, c)
    scale = finite(c.get("displayScale"))
    require(scale > 0, "invalid_display_scale")
    low, high, shift = (vector(c.get(k)) for k in ("globalMinimum", "globalMaximum", "displayShift"))
    steps = {axis: axis_step(a, b, move, scale)
             for axis, a, b, move in zip("xyz", low, high, shift)}
    return dict(status="estimate", source_unit=label, float32_spacing_source_units=steps,
                constant_axes=[k for k, a, b in zip("xyz", low, high) if a == b], message=NOTE)


def read_report(path):
    require(path.is_file(), "report_unavailable")
    with path.open("rb") as stream:
        data = stream.read(LIMIT + 1)
    require(len(data) <= LIMIT, "report_too_large")
    return json.loads(data.decode("utf-8-sig"), object_pairs_hook=unique,
                      parse_float=lambda s: finite(float(s)), parse_constant=finite)


def main():
    parser = argparse.ArgumentParser(description="Display spacing / 显示间距 / 表示間隔")
    parser.add_argument("report", type=Path, help="Coordinate report / 坐标报告 / 座標レポート (JSON v1)")
    args = parser.parse_args()
    try:
        payload = estimate(read_report(args.report))
        code = 0
    except (OSError, ValueError, OverflowError, RecursionError) as exc:
        reason = str(exc) if isinstance(exc, Invalid) else "invalid_or_unreadable_report"
        payload, code = dict(status="rejected", reason=reason, message=REFUSED), 2
    output = dict(schema="gsw.display_spacing/1", **payload)
    sys.stdout.buffer.write((json.dumps(output, ensure_ascii=False, allow_nan=False, indent=2) + "\n").encode())
    return code


if __name__ == "__main__":
    raise SystemExit(main())
