# SPDX-License-Identifier: MIT
"""Read-only PLY XYZ storage spacing. No survey, transform or camera accuracy estimate.
只读检查 PLY 源坐标的存储间距。测量精度、变换和相机精度仍未知。
PLY の元座標の格納間隔を読み取り専用で確認します。測定精度、変換、カメラ精度は不明です。
"""
import argparse
from decimal import Decimal, InvalidOperation
import json
import math
from pathlib import Path
import re
import sys

import numpy as np
from plyfile import PlyProperty

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native.backend.model_scale_version import MAXIMUM_HEADER_BYTES, _header

_MM = {"mm": 1, "cm": 10, "m": 1000}
_UNIT = re.compile(r"(?:coordinate[_ ]?unit|units?)(?:\s*[:=]\s*|\s+)(.*)", re.I)
_BLOCK_BYTES = 2 * 1024 * 1024


def _unit(declarations, supplied):
    # Only standalone metric declarations. Sidecars and project transforms
    # are outside the source-storage question and are never opened.
    units = set()
    for line in declarations:
        match = _UNIT.fullmatch(line.strip())
        if not match:
            continue
        value = match.group(1).lower()
        for short, prefix in (("mm", "milli"), ("cm", "centi"), ("m", "")):
            if value == short or re.fullmatch(prefix + r"met(?:re|er)s?", value):
                units.add(short)
                break
        else:
            return "unknown", "unsupported_declaration"
    if len(units) > 1 or (units and supplied and supplied not in units):
        return "unknown", "conflict"
    if units:
        return units.pop(), "header_and_argument" if supplied else "header"
    return (supplied, "argument") if supplied else ("unknown", "missing")


def _step(dtype, magnitude):
    """Binary ULP at max |sample|, including zero and subnormal bins."""
    if dtype.kind in "iu":
        return 1
    info = np.finfo(dtype)
    exponent = math.frexp(magnitude)[1] - 1 if magnitude else info.minexp
    return math.ldexp(1., max(exponent, info.minexp) - info.nmant)


def _ranges(stream, dtype, count, text):
    lo = dict.fromkeys("xyz", math.inf)
    hi = dict.fromkeys("xyz", -math.inf)
    if text:
        # Preserve what the file actually says, even for 'property float'.
        columns = {axis: dtype.names.index(axis) for axis in "xyz"}
        for _ in range(count):
            row = stream.readline().split()
            if len(row) != len(dtype.names):
                raise ValueError("expected_one_vertex_per_line")
            for axis, index in columns.items():
                value = Decimal(row[index].decode("ascii"))
                if not value.is_finite():
                    raise ValueError("nonfinite_coordinate")
                lo[axis] = min(lo[axis], value)
                hi[axis] = max(hi[axis], value)
    else:
        block = max(1, _BLOCK_BYTES // dtype.itemsize)
        while count:
            take = min(block, count)
            rows = np.fromfile(stream, dtype=dtype, count=take)
            if len(rows) != take:
                raise ValueError("incomplete_vertex_data")
            for axis in "xyz":
                low, high = rows[axis].min().item(), rows[axis].max().item()
                if not math.isfinite(low) or not math.isfinite(high):
                    raise ValueError("nonfinite_coordinate")
                lo[axis] = min(lo[axis], low)
                hi[axis] = max(hi[axis], high)
            count -= take
    return lo, hi


def inspect(path, unit=None, gap_mm=None):
    if unit is not None and unit not in _MM:
        raise ValueError("unsupported_unit")
    if gap_mm is not None and (not math.isfinite(gap_mm) or gap_mm <= 0):
        raise ValueError("expected_positive_finite_gap_mm")
    path = Path(path)
    if not path.is_file():
        raise ValueError("expected_ply_file")
    header, _ = _header(path)
    vertex = header["elements"][0]
    props = vertex["properties"]
    if vertex["name"] != "vertex" or any(p["kind"] != "scalar" for p in props):
        raise ValueError("expected_scalar_vertex_first")
    text = header["format"] == "ascii"
    endian = ">" if header["format"] == "binary_big_endian" else "<"
    dtype = np.dtype([(p["name"], PlyProperty(p["name"], p["type"]).dtype(endian)) for p in props])
    declarations = list(header["comments"])
    with path.open("rb") as stream:
        # The shared header inspector returns the layout without a byte offset.
        while True:
            line = stream.readline(MAXIMUM_HEADER_BYTES + 1)
            if not line or stream.tell() > MAXIMUM_HEADER_BYTES + 128:
                raise ValueError("incomplete_header")
            if line.strip() == b"end_header":
                break
            # The scale header retains only single-word obj_info units. A
            # multi-word unit must also prevent unsupported metric inference.
            parts = line.split(None, 1)
            if len(parts) == 2 and parts[0] == b"obj_info":
                declarations.append(parts[1].decode("ascii").strip())
        low, high = _ranges(stream, dtype, vertex["count"], text)
    metric, source = _unit(declarations, unit)
    axes = {}
    for axis in "xyz":
        field = dtype[axis]
        result = {"type": field.name, "range": [str(low[axis]), str(high[axis])],
                  "step": "unknown", "step_mm": "unknown"}
        if not text:
            result["step"] = _step(field, max(abs(low[axis]), abs(high[axis])))
            if metric in _MM:
                result["step_mm"] = result["step"] * _MM[metric]
        if gap_mm is not None:
            mm = result["step_mm"]
            result["step_ge_gap"] = "unknown" if mm == "unknown" else mm >= gap_mm
        axes[axis] = result
    return {"scope": "source_vertex_xyz_only", "format": header["format"], "vertices": vertex["count"],
            "unit": metric, "unit_source": source, "gap_mm": gap_mm, "axes": axes,
            "step_basis": "unknown" if text else "binary_spacing_at_max_abs",
            "sidecars": "not_read", "prior_quantization": "unknown", "world_transform": "unknown",
            "camera_precision": "unknown", "measurement_accuracy": "unknown"}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("ply", type=Path)
    parser.add_argument("--unit", choices=sorted(_MM), help="Known raw unit / 已知源单位 / 既知の元単位")
    parser.add_argument("--gap-mm", type=float, help="Compare spacing / 对照间隔 / 比較する間隔 (mm)")
    args = parser.parse_args(argv)
    try:
        report = inspect(args.ply, args.unit, args.gap_mm)
    except (OSError, ValueError, InvalidOperation, OverflowError) as error:
        print(json.dumps({"error": str(error)}), file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2, allow_nan=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
