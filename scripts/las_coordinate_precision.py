# SPDX-License-Identifier: MIT
"""Read LAS/LAZ header grid spacing only. No point decoding or survey accuracy claim.
只读 LAS/LAZ 文件头的存储网格，不解码点记录，不判断测量精度。
LAS/LAZ ヘッダーの格納間隔だけを読み取ります。点の復号や測定精度の評価は行いません。
"""
import argparse
from decimal import Decimal, InvalidOperation
import json
import math
from pathlib import Path
import re
import struct
import sys


UNKNOWN = "unknown"
MM = {"m": 1000, "cm": 10, "mm": 1}
LENGTH = {Decimal("1"): "m", Decimal(".01"): "cm", Decimal(".001"): "mm"}
NAMES = {"m": ("m", "meter", "metre"), "cm": ("cm", "centimeter", "centimetre"),
         "mm": ("mm", "millimeter", "millimetre")}
SIZES = {0: 20, 1: 28, 2: 26, 3: 34, 6: 30, 7: 36, 8: 38}
MISSING = (UNKNOWN, "missing")


def require(condition, code):
    if not condition:
        raise ValueError(code)


def wkt_tree(data):
    # Small bracketed WKT subset. Only inspect direct children of a recognized CRS.
    # An ellipsoid, conversion parameter or quoted name can contain unrelated units.
    text = data.rstrip(b"\0").decode("utf-8").strip()
    require("\0" not in text, "unsupported_wkt")
    pattern = re.compile(r'\s*("(?:[^"]|"")*"|[A-Za-z_][A-Za-z_0-9]*|[-+0-9.eE]+|[\[\],])')
    tokens = []
    pos = 0
    while pos < len(text):
        match = pattern.match(text, pos)
        require(match and len(tokens) < 4096, "unsupported_wkt")
        tokens.append(match[1])
        pos = match.end()

    def item(i, depth):
        require(depth < 24 and i < len(tokens) and tokens[i] not in "[],", "unsupported_wkt")
        label = tokens[i]
        i += 1
        if i == len(tokens) or tokens[i] != "[":
            return label, i
        parts = []
        while True:
            value, i = item(i + 1, depth + 1)
            parts.append(value)
            require(i < len(tokens) and tokens[i] in (",", "]"), "unsupported_wkt")
            if tokens[i] == "]":
                return (label.upper(), parts), i + 1

    result, end = item(0, 0)
    require(end == len(tokens) and isinstance(result, tuple), "unsupported_wkt")
    return result


def children(node, *labels):
    return [child for child in node[1] if isinstance(child, tuple) and
            (not labels or child[0] in labels)]


def wkt_unit(node, vertical):
    axes = children(node, "AXIS")
    if axes:
        directions = [axis[1][1].upper() for axis in axes]
        if vertical:
            require(directions in (["UP"], ["DOWN"]), "unsupported_axes")
        else:
            require(len(directions) == 2 and
                    sum(d in ("EAST", "WEST") for d in directions) == 1 and
                    sum(d in ("NORTH", "SOUTH") for d in directions) == 1, "unsupported_axes")
        require(not any(children(a, "UNIT", "LENGTHUNIT", "ANGLEUNIT") for a in axes), "per_axis_units")
    elif node[0] in ("PROJCRS", "ENGCRS", "VERTCRS"):
        return UNKNOWN, "unspecified_axes"
    units = children(node, "UNIT", "LENGTHUNIT", "ANGLEUNIT")
    if len(units) != 1 or units[0][0] == "ANGLEUNIT":
        return UNKNOWN, "missing_or_conflicting_units"
    name, factor, *extra = units[0][1]
    unit = LENGTH.get(Decimal(factor))
    if extra:
        # Do not silently discard an additional, potentially inconsistent unit identifier.
        supported = [('"EPSG"', '9001'), ('"EPSG"', '"9001"')]
        if not (len(extra) == 1 and unit == "m" and extra[0][0] in ("AUTHORITY", "ID")
                and tuple(extra[0][1]) in supported):
            return UNKNOWN, "unsupported_unit_identifier"
    if unit is None or name.casefold() not in {f'"{s}"' for s in NAMES[unit]}:
        return UNKNOWN, "unsupported_or_conflicting_unit"
    return unit, "wkt_vertical" if vertical else "wkt_horizontal"


def wkt_units(data):
    root = wkt_tree(data)
    horizontal = root
    vertical = None
    if root[0] in ("COMPD_CS", "COMPOUNDCRS"):
        components = [node for node in children(root) if node[0] not in ("AUTHORITY", "ID", "USAGE", "REMARK")]
        require(len(components) == 2 and components[1][0] in ("VERT_CS", "VERTCRS"), "unsupported_compound")
        horizontal, vertical = components
    require(horizontal[0] in ("LOCAL_CS", "PROJCS", "PROJCRS", "ENGCRS"), "unsupported_crs")
    return wkt_unit(horizontal, False), wkt_unit(vertical, True) if vertical else MISSING


def geokey_units(data):
    # 9001 is an explicit *unit* value. Never look up a projected/geographic CRS code.
    version, revision, minor, count = struct.unpack_from("<4H", data)
    require((version, revision) == (1, 1) and minor in (0, 1) and
            len(data) == 8 + 8 * count, "unsupported_geokeys")
    keys = {}
    for key, location, length, value in struct.iter_unpack("<4H", data[8:]):
        require(key not in keys, "duplicate_geokey")
        keys[key] = value if (location, length) == (0, 1) else None
    require(keys.get(1024) == 1, "unknown_or_angular_crs")

    def explicit(key):
        if key == 3076 and 3077 in keys:
            return UNKNOWN, "custom_or_conflicting_unit"
        if key not in keys:
            return MISSING
        return ("m", f"geokey_{key}") if keys[key] == 9001 else (UNKNOWN, "unsupported_unit")

    return explicit(3076), explicit(4099)


def units(records, wkt_flag, skipped):
    if skipped or len(records) > 1:
        return ((UNKNOWN, "unreviewed_or_conflicting_metadata"),) * 2
    if not records:
        return MISSING, MISSING
    kind, data = records[0]
    try:
        if kind == 2112 and wkt_flag:
            return wkt_units(data)
        if kind == 34735 and not wkt_flag:
            return geokey_units(data)
    except (ValueError, AttributeError, TypeError, IndexError, InvalidOperation, struct.error):
        pass
    return ((UNKNOWN, "unsupported_or_conflicting_metadata"),) * 2


def read_header(stream, gap_mm=None):
    if gap_mm is not None:
        require(math.isfinite(gap_mm) and gap_mm > 0, "expected_positive_finite_gap_mm")
    length = stream.seek(0, 2)
    stream.seek(0)

    def take(n):
        data = stream.read(n)
        require(len(data) == n, "truncated_header")
        return data

    header = take(227)
    require(header[:4] == b"LASF", "invalid_signature")
    major, minor = header[24:26]
    require(major == 1 and minor in (2, 3, 4), "unsupported_version")
    minimum = {2: 227, 3: 235, 4: 375}[minor]
    header_size, start, count, raw, stride, legacy = struct.unpack_from("<HIIBHI", header, 94)
    require(minimum <= header_size <= start <= length, "invalid_header_extent")
    header += take(minimum - 227)
    fmt = raw & 63
    compressed = bool(raw & 128)
    require(not raw & 64 and fmt in SIZES and stride == SIZES[fmt] and
            (minor == 4 or fmt < 6), "unsupported_point_layout")
    require(count <= 256, "too_many_vlrs")
    evlr = 0
    after = 0
    points = legacy
    if minor == 4:
        after, evlr, extended = struct.unpack_from("<QIQ", header, 235)
        require((evlr == 0 and after == 0) or (evlr > 0 and start <= after and after + 60 * evlr <= length),
                "invalid_evlr_extent")
        require((not legacy or not extended or legacy == extended) and (fmt < 6 or not legacy),
                "inconsistent_declared_count")
        points = extended or legacy
    require(points > 0, "empty_declared_count")
    scales = struct.unpack_from("<3d", header, 131)
    offsets = struct.unpack_from("<3d", header, 155)
    bounds = struct.unpack_from("<6d", header, 179)  # max precedes min for each axis
    require(all(math.isfinite(s) and s > 0 for s in scales), "invalid_scale")
    require(all(map(math.isfinite, offsets)), "invalid_offset")
    require(all(map(math.isfinite, bounds)) and all(
        low <= high for high, low in zip(bounds[::2], bounds[1::2])), "invalid_declared_range")

    # Read only VLR headers and at most one small CRS value. No seeks into EVLRs or points.
    stream.seek(header_size)
    skipped = bool(evlr)
    records = []
    compression_records = 0
    for _ in range(count):
        require(stream.tell() + 54 <= start, "truncated_vlr_header")
        vlr = take(54)
        owner = vlr[2:18].split(b"\0", 1)[0].strip()
        key, size = struct.unpack_from("<HH", vlr, 18)
        end = stream.tell() + size
        require(end <= start, "truncated_vlr")
        if owner == b"laszip encoded" and key == 22204:
            compression_records += 1
            require(size >= 34, "short_laszip_vlr")
        elif owner == b"LASF_Projection" and key in (2112, 34735):
            if records or size > 32768:
                skipped = True
            else:
                records.append((key, take(size)))
        elif not ((owner == b"LASF_Projection" and key in (34736, 34737)) or
                  (owner == b"LASF_Spec" and key == 0)):
            skipped = True
        stream.seek(end)
    require(compression_records == int(compressed), "inconsistent_compression_markers")
    wkt = bool(header[6] & 16)
    skipped |= (minor < 4 and wkt) or (fmt >= 6 and not wkt)
    xy, z = units(records, wkt, skipped)
    axes = {}
    for i, axis in enumerate("xyz"):
        unit, source = z if axis == "z" else xy
        step = scales[i]
        mm = step * MM[unit] if unit in MM else UNKNOWN
        if mm != UNKNOWN and not math.isfinite(mm):
            mm = UNKNOWN
        high, low = bounds[2 * i:2 * i + 2]
        values = dict(type="int32", scale=step, offset=offsets[i], declared_range=[low, high],
                      step=step, unit=unit, unit_source=source, step_mm=mm)
        if gap_mm is not None:
            values["step_ge_gap"] = UNKNOWN if mm == UNKNOWN else mm >= gap_mm
        axes[axis] = values
    available = (after or length) - start
    extent = "absent" if not available else "unverified"
    if available and not compressed and available < points * stride:
        extent = "short_for_declared_count"
    return dict(scope="header_only", format="LAZ" if compressed else "LAS", version=f"1.{minor}",
                point_format=fmt, declared_points=points, axes=axes, step_basis="integer_grid_scale",
                gap_mm=gap_mm, point_data="not_read", bounds_verified=False, evlrs_present=bool(evlr),
                payload_extent=extent, payload_verification=UNKNOWN, crs_resolution=UNKNOWN, measurement_accuracy=UNKNOWN)


def inspect(path, gap_mm=None):
    path = Path(path)
    require(path.is_file(), "expected_las_file")
    with path.open("rb", buffering=0) as stream:
        return read_header(stream, gap_mm)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file", type=Path, help="LAS / LAZ")
    parser.add_argument("--gap-mm", type=float, help="Compare spacing / 对照间隔 / 比較する間隔 (mm)")
    args = parser.parse_args(argv)
    try:
        report = inspect(args.file, args.gap_mm)
    except (OSError, ValueError) as exc:
        code = "read_error" if isinstance(exc, OSError) else str(exc)
        print(json.dumps({"error": code}), file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2, allow_nan=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
