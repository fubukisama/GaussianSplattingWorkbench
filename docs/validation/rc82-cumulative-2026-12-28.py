# SPDX-License-Identifier: MIT
"""Synthetic cumulative text import checks. See the companion report for build flags."""
import json
from pathlib import Path
import runpy
import sys
import tempfile

if not __debug__ or len(sys.argv) != 5:
    sys.exit("Use Python without -O: script.py RC79 RC82 REPEAT_RC79 REPEAT_RC82")
base, candidate, repeat_base, repeat_candidate = sys.argv[1:]
rc80 = Path(__file__).with_name("rc80-scan-import-performance-2026-12-28.py")
qa = runpy.run_path(str(rc80))
n = 32768


def mixed_columns(folder):
    """Keep the declared column positions when a row uses unexpected punctuation."""
    path = folder / "測点 明细.csv"
    prefix = ("# 注释\nX[cm],Y[cm],Z[cm],name\n" + "1,2,3,normal\n" * 22).encode()
    cases = {
        "quoted": b'1,2,3,"field;with,\t""quote"""',
        "wrong_separator": b"1;2;3;name",
        "mixed_coordinate": b"1,2;3,4,name",
        "late_unclosed": b'1,2,3,"field;with,comma',
        "extra_column": b"1,2,3,field,with-comma",
    }
    checked = {}
    for key, row in cases.items():
        path.write_bytes(prefix + row + b"\r\n")
        a, b = (qa["run"](exe, "auto", path)[0] for exe in (base, candidate))
        assert a == b and not b["cancelled"]
        if key == "quoted":
            assert b["stage"] and b["metadata"]["pointCount"] == 23
            checked[key] = b["ply"]
        else:
            assert not b["stage"] and "第 25 行" in b["error"]
            checked[key] = b["error"]
    return checked


def verify_bytes(folder, runs):
    for first, second in zip(runs["fresh"], runs["repeat"], strict=True):
        mode = first["mode"]
        path = folder / first["metadata"]["name"]
        qa["make"](path, mode, n)
        payloads = []

        def keep(record, payload):
            assert record["metadata"] == first["metadata"] == second["metadata"]
            assert record["ply"] == first["ply"] == second["ply"]
            payloads.append(payload)

        for exe in sys.argv[1:]:
            assert qa["run"](exe, mode, path, oracle=keep)[0]["stage"]
        assert len(payloads) == 4 and all(p == payloads[0] for p in payloads)
        yield {"mode": mode, "same_bytes": len(payloads[0]), "ply": first["ply"]}


with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    data = {"checks": qa["validate"](folder, base, candidate), "mixed_columns": mixed_columns(folder)}
    for label, a, b in (("fresh", base, candidate), ("repeat", repeat_base, repeat_candidate)):
        data[label] = qa["compare"](folder, a, b, sizes=(n,), pairs=6)
    data["bytes"] = list(verify_bytes(folder, data))
    print(json.dumps(data, ensure_ascii=False, indent=2))
