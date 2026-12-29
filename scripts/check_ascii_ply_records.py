# SPDX-License-Identifier: MIT
"""Locate a plyfile read error in one small, vertex-only ASCII PLY. No output file."""
import argparse
import io
import json
from pathlib import Path
import warnings


LIMIT = 8 * 1024 * 1024


def check(path, ply):
    def unknown(reason):
        return 3, dict(status="not_checked", reason=reason)

    if not path.is_file():
        return unknown("file_unavailable")
    with path.open("rb") as src:
        data = src.read(LIMIT + 1)
    if len(data) > LIMIT:
        return unknown("size_limit")

    # Bound allocation before handing the public reader any declared counts.
    # Keep the original physical line map, including the header and blank rows.
    stream = io.BytesIO()
    count = None
    props = lists = 0
    physical = []
    header = True
    for line, raw in enumerate(io.BytesIO(data), 1):
        if len(raw) > 65536:
            return unknown("line_limit")
        row = raw.rstrip(b"\n").removesuffix(b"\r")
        if not row.isascii() or b"\r" in row:
            return unknown("encoding_or_line_ending")
        if header:
            if line > 256:
                return unknown("header_limit")
            fields = row.split()
            if fields[:1] == [b"format"] and fields != [b"format", b"ascii", b"1.0"]:
                return unknown("ascii_only")
            if fields[:1] == [b"element"]:
                if (count is not None or len(fields) != 3 or fields[1] != b"vertex"
                        or not fields[2].isdigit() or len(fields[2]) > 6):
                    return unknown("single_vertex_element_only")
                count = int(fields[2])
                if not 1 <= count <= 100000:
                    return unknown("vertex_limit")
            if fields[:1] == [b"property"]:
                props += 1
                lists += fields[1:2] == [b"list"]
                if props > 64 or lists > 1:
                    return unknown("property_limit")
            header = fields != [b"end_header"]
        else:
            if not row.strip():
                continue
            if len(physical) == count:
                return unknown("extra_nonblank_rows")
            physical.append(line)
        stream.write(row + b"\n")
    if header or count is None or not props:
        return unknown("header")
    stream.seek(0)
    try:
        with warnings.catch_warnings():
            # NumPy loadtxt can warn for a valid list of length zero.
            warnings.filterwarnings("ignore", message="loadtxt: input contained no data", category=UserWarning)
            parsed = ply.PlyData.read(stream, mmap=False)
    except ply.PlyElementParseError as error:
        i = error.row
        if i is None or not 0 <= i < count:
            return unknown("unlocated_parse_error")
        reason = {"malformed input": "invalid_value", "early end-of-line": "short_row",
                  "early end-of-file": "missing_row", "expected end-of-line": "extra_values"}
        return 2, dict(status="plyfile_issue", reason=reason.get(error.message, "parse_error"),
                       vertex=i + 1, line=physical[i] if i < len(physical) else None,
                       property=error.prop.name if error.prop is not None else None)
    except ply.PlyParseError:
        return unknown("header_or_format")
    if not parsed.text or len(parsed.elements) != 1 or len(physical) != count:
        return unknown("layout")
    return 0, dict(status="plyfile_parsed", vertices=count)


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("ply", type=Path)
    path = args.parse_args().ply
    try:
        import plyfile
        code, result = check(path, plyfile)
    except ImportError:
        code, result = 3, dict(status="not_checked", reason="plyfile_unavailable")
    except (OSError, ValueError, TypeError, OverflowError, RuntimeError, IndexError, KeyError):
        code, result = 3, dict(status="not_checked", reason="read_or_format_error")
    print(json.dumps(result, sort_keys=True))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
