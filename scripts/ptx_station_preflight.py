# SPDX-License-Identifier: MIT
"""Read just the first PTX station header or check every record under Cyclone ASCII rules.
默认只读首站头。完整核对按 Cyclone ASCII 规则检查全部记录，无法自动判别方言。
既定では PTX の先頭の観測点ヘッダーだけを読み取ります。全件確認では Cyclone ASCII の規則を使います。
"""
import argparse
import json
import math
from pathlib import Path
import re
import sys


# See native/src/PtxImport.cpp. These are profile limits, not survey accuracy.
MAX_CELLS = 2147483647
MAX_STATIONS = 4096
MAX_LINE = 4096
LIMIT = 1e9
TOLERANCE = 1e-5
REAL = re.compile(rb"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?")
INTEGER = re.compile(rb"[+-]?[0-9]+")
SEPARATOR = re.compile(rb"[ \t]+")
ZERO = (0., 0., 0.)


class Issue(Exception):
    def __init__(self, reason, **details):
        self.data = dict(reason=reason, **details)


def number(token):
    if not REAL.fullmatch(token):
        raise Issue("expected_finite_decimal")
    value = float(token)
    if not math.isfinite(value):
        raise Issue("number_out_of_range")
    if value == 0 and re.search(rb"[1-9]", token.lower().partition(b"e")[0]):
        # A nonzero coordinate must not underflow into a grid hole.
        raise Issue("number_underflow")
    return value


def integer(token):
    if not INTEGER.fullmatch(token):
        raise Issue("expected_integer")
    digits = token.lstrip(b"+-").lstrip(b"0") or b"0"
    if len(digits) > 10:
        raise Issue("integer_out_of_range")
    return -int(digits) if token.startswith(b"-") else int(digits)


def check_range(xyz, reason):
    if any(not math.isfinite(x) or abs(x) > LIMIT for x in xyz):
        raise Issue(reason)


def basis(rows, reason):
    for i, a in enumerate(rows):
        for j in range(i + 1):
            b = rows[j]
            dot = a[0]*b[0] + a[1]*b[1] + a[2]*b[2]
            if not math.isfinite(dot) or abs(dot - (1 if i == j else 0)) > TOLERANCE:
                raise Issue(reason)
    a, b, c = rows
    determinant = ((a[1]*b[2] - a[2]*b[1])*c[0] + (a[2]*b[0] - a[0]*b[2])*c[1]
                   + (a[0]*b[1] - a[1]*b[0])*c[2])
    if determinant <= 0:
        raise Issue(reason)


class Reader:
    def __init__(self, stream):
        self.stream = stream
        self.line = 0
        self.section = "columns"
        self.cell = None

    def fields(self, section, allowed, optional=False):
        self.section = section
        raw = self.stream.readline(MAX_LINE + 1)
        if optional and not raw:
            return None
        self.line += 1
        if not raw:
            raise Issue("unexpected_eof")
        if len(raw) > MAX_LINE:
            raise Issue("line_too_long")
        if raw.endswith(b"\n"):
            raw = raw[:-1]
            if raw.endswith(b"\r"):
                raw = raw[:-1]
        raw = raw.strip(b" \t")
        if not raw:
            raise Issue("empty_record")
        tokens = SEPARATOR.split(raw)
        if len(tokens) not in allowed:
            raise Issue("field_count", expected_fields=allowed, found_fields=len(tokens))
        return tokens

    def dimension(self, section, optional=False):
        values = self.fields(section, (1,), optional)
        if values is None:
            return None
        count = integer(values[0])
        if not 1 <= count <= MAX_CELLS:
            raise Issue("dimension_out_of_range")
        return count

    def vector(self, section, size=3):
        return tuple(number(x) for x in self.fields(section, (size,)))

    def header(self, station):
        self.cell = None
        columns = self.dimension("columns", optional=station > 1)
        if columns is None:
            return None
        if station > MAX_STATIONS:
            raise Issue("station_limit")
        first = self.line
        rows = self.dimension("rows")
        if columns * rows > MAX_CELLS:
            raise Issue("cell_limit")
        position = self.vector("scanner_position")
        check_range(position, "scanner_position_range")
        axes = [self.vector("scanner_axes") for _ in range(3)]
        basis(axes, "scanner_axes_not_right_handed_orthonormal")
        matrix = []
        for _ in range(3):
            row = self.vector("point_matrix", 4)
            if row[3] != 0:
                raise Issue("expected_zero_last_column")
            matrix.append(row)
        basis(matrix, "point_rotation_not_right_handed_orthonormal")
        last = self.vector("point_translation", 4)
        check_range(last[:3], "translation_range")
        if last[3] != 1:
            raise Issue("expected_final_one")
        return dict(station=station, header_line=first, columns=columns, rows=rows,
                    expected_cells=columns*rows, scanner_position=position, scanner_axes=axes,
                    point_matrix_rows=matrix + [last])

    def records(self, station):
        matrix = station["point_matrix_rows"]
        width = None
        holes = zero_intensity = colors = 0
        low = [math.inf]*3
        high = [-math.inf]*3
        first_valid = None
        for cell in range(station["expected_cells"]):
            self.cell = cell
            values = self.fields("record", (4, 7) if width is None else (width,))
            width = len(values)
            local = tuple(number(x) for x in values[:3])
            check_range(local, "local_coordinate_range")
            intensity = number(values[3])
            if not 0 <= intensity <= 1:
                raise Issue("intensity_out_of_range")
            rgb = tuple(integer(x) for x in values[4:])
            if any(c < 0 or c > 255 for c in rgb):
                raise Issue("color_out_of_range")
            # A missing cell still needs valid intensity and RGB tokens.
            if local == ZERO:
                holes += 1
                continue
            if first_valid is None:
                first_valid = cell
            # Row-vector convention, once. The scanner pose is separate metadata.
            point = tuple(local[0]*matrix[0][j] + local[1]*matrix[1][j] +
                          local[2]*matrix[2][j] + matrix[3][j] for j in range(3))
            check_range(point, "transformed_coordinate_range")
            for j, x in enumerate(point):
                low[j] = min(low[j], x)
                high[j] = max(high[j], x)
            zero_intensity += intensity == 0
            colors += any(rgb)
        if first_valid is None:
            raise Issue("station_has_no_points", missing_cells=holes)
        station.update(fields=width, valid_points=station["expected_cells"]-holes,
                       missing_cells=holes, first_valid_cell=first_valid,
                       zero_intensity_points=zero_intensity, valid_colors=colors if width == 7 else None,
                       bounds_after_point_matrix=[low, high])


def review(stream, full=False, confirm_cyclone_metres=False):
    """One bounded first header, or a single sequential pass. This does not stage an import."""
    report = dict(scope="full_stream" if full else "first_header_only", rules="cyclone_ascii",
                  unit="unknown", unit_source="unconfirmed", crs="unknown", dialect_detection="unknown",
                  text_precision="unknown", measurement_accuracy="unknown", importability="unknown")
    reader = Reader(stream)
    stations = []
    try:
        while True:
            current = reader.header(len(stations) + 1)
            if not full:
                return dict(report, status="header_checked", stations=[current],
                            station_count=None, records_checked=False)
            if current is None:
                break
            reader.records(current)
            stations.append(current)
    except Issue as error:
        issue = dict(error.data, line=reader.line, station=len(stations) + 1, section=reader.section)
        if reader.cell is not None:
            issue.update(cell=reader.cell, expected_cells=current["expected_cells"])
        return dict(report, status="issue", issue=issue, completed_stations=len(stations))
    if confirm_cyclone_metres:
        report.update(unit="m", unit_source="user_confirmed_cyclone_metres")
    return dict(report, status="stream_checked", stations=stations, station_count=len(stations),
                records_checked=True, physical_lines=reader.line,
                totals={k: sum(s[k] for s in stations) for k in ("expected_cells", "valid_points", "missing_cells")})


LANGUAGES = ("zh_CN", "en_US", "ja_JP")


def summary(result, language):
    index = LANGUAGES.index(language)

    def text(zh, en, ja):
        return (zh, en, ja)[index]

    if "issue" in result:
        item = result["issue"]
        if item["reason"] == "read_error":
            return text("无法读取输入文件。", "Cannot read the input file.", "入力ファイルを読み取れません。")
        where = text("第 {station} 站，第 {line} 行", "Station {station}, line {line}",
                     "第 {station} スキャン、{line} 行目").format(**item)
        if "cell" in item:
            where += text("，本记录序号 ", ", record ", "、レコード ") + f"{item['cell']+1}/{item['expected_cells']}"
        reason = item["reason"]
        if reason == "unexpected_eof":
            note = text("文件提前结束，请核对记录数和导出是否完整。", "Unexpected end of file. Check counts and export.",
                        "途中でファイルが終了しました。件数と出力を確認してください。")
        elif reason == "station_has_no_points":
            note = text("整站均为缺测格。", "All station cells are missing.", "全セルが欠測です。")
        elif item["section"] in ("scanner_axes", "point_matrix", "point_translation", "scanner_position"):
            note = text("请核对站位、右手正交轴和末行平移。", "Check the pose, right-handed axes and last-row translation.",
                        "位置、右手系の直交軸、最終行の平行移動を確認してください。")
        elif item["section"] == "record":
            note = text("请核对每站的列数、数值和变换后范围。", "Check field counts, values and transformed bounds.",
                        "各スキャンの列数、値、変換後の範囲を確認してください。")
        else:
            note = text("请核对列数、行数及站间分隔。", "Check columns, rows and station boundaries.",
                        "列数、行数、スキャンの区切りを確認してください。")
        return f"{where} · {reason}\n{note}"

    if result["records_checked"]:
        lines = [text("按 Cyclone 规则逐行核对完毕。", "Stream checked under Cyclone rules.",
                      "Cyclone の規則で全行を確認しました。")]
    else:
        lines = [text("仅核对首站头，未检查记录及后续站。", "First header only. Records and later stations unchecked.",
                      "先頭のヘッダーのみ確認。レコードと後続スキャンは未確認です。")]
    for station in result["stations"]:
        row = text("站 {station} · 列×行 {columns}×{rows} · 预计 {expected_cells} 格",
                   "Station {station} · columns×rows {columns}×{rows} · {expected_cells} cells expected",
                   "スキャン {station} · 列×行 {columns}×{rows} · 予定 {expected_cells} セル")
        if result["records_checked"]:
            row += text(" · 有效 {valid_points} · 缺测 {missing_cells}",
                        " · valid {valid_points} · missing {missing_cells}",
                        " · 有効 {valid_points} · 欠測 {missing_cells}")
        lines.append(row.format(**station))
    lines.append(text("用户确认单位为米。", "Metres confirmed by user.", "ユーザー確認済みの単位は m です。")
                 if result["unit"] == "m" else text("单位未确认。", "Unit unconfirmed.", "単位は未確認です。"))
    lines.append(text("坐标系和测量精度未知，未执行导入。", "CRS and survey accuracy unknown. No import performed.",
                      "座標参照系と測定精度は不明です。インポートは行いません。"))
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file", type=Path, help="ASCII PTX")
    parser.add_argument("--full", action="store_true",
                        help="Check every station and record / 检查全部站和记录 / 全観測点とレコードを確認")
    parser.add_argument("--confirm-cyclone-metres", action="store_true",
                        help="Only with --full and independent evidence / 仅限已确认 Cyclone 米制来源 / "
                             "Cyclone のメートル出力を確認済みの場合のみ")
    parser.add_argument("--summary", choices=LANGUAGES,
                        help="Read a short text report / 查看文本摘要 / テキスト概要を表示")
    args = parser.parse_args(argv)
    if args.confirm_cyclone_metres and not args.full:
        parser.error("--confirm-cyclone-metres requires --full / 需使用 --full / --full が必要です")
    try:
        if not args.file.is_file():
            raise OSError
        with args.file.open("rb", buffering=-1 if args.full else 0) as stream:
            result = review(stream, args.full, args.confirm_cyclone_metres)
    except OSError:
        result = dict(status="issue", issue={"reason": "read_error"})
    print(summary(result, args.summary) if args.summary else json.dumps(result, indent=2, allow_nan=False))
    return 2 if result["status"] == "issue" else 0


if __name__ == "__main__":
    # Redirected summaries, help and diagnostics are UTF-8. Leave terminals
    # and imported main() alone, as in compare_geometry_reports.py.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure") and not stream.isatty():
            stream.reconfigure(encoding="utf-8", errors=stream.errors)
    sys.exit(main())
