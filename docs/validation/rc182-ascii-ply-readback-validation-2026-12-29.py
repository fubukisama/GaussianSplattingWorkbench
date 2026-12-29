"""Run with RC177 filter probe, RC182 readback probe, then optional standalone check."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

assert __debug__ and len(sys.argv) in (3, 4)
filter_exe, probe = (Path(p).resolve(strict=True) for p in sys.argv[1:3])
check = Path(sys.argv[3]).resolve(strict=True) if len(sys.argv) == 4 else None
head = (b"ply\nformat ascii 1.0\nelement vertex 5\nproperty float x\n"
        b"property float y\nproperty float z\n")
plain = head + b"end_header\n"
lists = head + b"property list uchar ushort samples\nend_header\n"
rows = [b" \r\n\t\n1.25\t -1 0\r\n", b"2 0 0\n", b"3 0 0\n", b"\v\n\f\n 4 0 0\n", b" \t\n5 +0 -0.00"]
listed = [f"{i} 0 0 2 {i} {i+1}\n".encode() for i in range(5)]
cases = {"spaces_eof": (plain, rows), "opaque_scalar": (plain, rows[:-1]+[b"5 bad\n"]),
         "list": (lists, listed), "opaque_list": (lists, listed[:-1]+[b"4 0 0 2 4\n"]),
         "bad_full": (plain, rows[:-1]+[b"5 bad 0\n"])}
for order, fmt in (("<", b"binary_little_endian"), (">", b"binary_big_endian")):
    cases[fmt.decode()] = lists.replace(b"ascii", fmt), [
        struct.pack(order+"fffBHH", i, 0, 0, 2, i, i+1) for i in range(5)]


def invoke(args, wanted=0):
    run = subprocess.run(args, capture_output=True, timeout=10)
    assert run.returncode == wanted, (args, run)
    return json.loads(run.stdout)


def examine(path, data, label, count):
    native = invoke([probe, path])
    assert native["header"] and native["count"] == count, native
    result = {"sha256": hashlib.sha256(data).hexdigest(), "native": native}
    bad = label in ("opaque_scalar", "opaque_list", "bad_full")
    assert native["loaded"] == native["visited"] == (not bad)
    assert native["accepted"] == count - int(bad)
    assert native["importCheck"] == (label not in ("opaque_scalar", "opaque_list"))
    assert native["preview"] == (0 if bad else count)
    if bad:
        expect = "list property is truncated" if label == "opaque_list" else "invalid number"
        assert expect in native["loadError"] and native["loadError"] == native["visitorError"]
    if check:
        binary = label.startswith("binary")
        code = 3 if binary else 2 if bad else 0
        report = invoke([sys.executable, "-I", "-B", check, path], code)
        if binary:
            assert report == {"status": "not_checked", "reason": "ascii_only"}
        elif bad:
            is_list = label == "opaque_list"
            assert report == {"status": "plyfile_issue", "reason": "short_row" if is_list else "invalid_value",
                              "property": "samples" if is_list else "y", "vertex": count,
                              "line": len(data.rstrip(b"\n").split(b"\n"))}, report
        else:
            assert report == {"status": "plyfile_parsed", "vertices": count}
        result["diagnostic"] = dict(report, exit=code)
    assert path.read_bytes() == data
    return result


results = {}
with tempfile.TemporaryDirectory(prefix="rc182-") as tmp:
    for label, (h, body) in cases.items():
        root = Path(tmp)/label
        root.mkdir()
        src = root/"原本 test.ply"
        data = h+b"".join(body)
        src.write_bytes(data)
        results[label] = {"original": examine(src, data, label, 5)}
        for mode in ("filter", "export"):
            folder = root/mode
            folder.mkdir()
            outcome = invoke([filter_exe, mode, "dense", "5", src, folder, "new"])
            assert outcome["ok"] and outcome["kept"] == 4
            output = folder/"filtered.ply"
            expected = h.replace(b"vertex 5", b"vertex 4")+b"".join(body[:3]+body[4:])
            assert output.read_bytes() == expected and src.read_bytes() == data
            results[label][mode] = examine(output, expected, label, 4)
            assert list(folder.iterdir()) == [output] and src.read_bytes() == data
        assert results[label]["export"] == results[label]["filter"]
    if check:
        def extra(name, data, code, reason, **expected):
            path = Path(tmp)/(name+".ply")
            path.write_bytes(data)
            r = invoke([sys.executable, "-I", "-B", check, path], code)
            assert r.get("reason") == reason and all(r[k] == v for k, v in expected.items()), r
            assert path.read_bytes() == data
            results[name] = dict(r, exit=code)
        extra("empty_list", lists + b"1 2 3 0\r\n"*5, 0, None, vertices=5)
        extra("missing_row", plain + b"1 2 3\n"*4, 2, "missing_row", vertex=5, line=None)
        extra("extra", plain + b"1 2 3\n"*6, 3, "extra_nonblank_rows")
        extra("multi", head + b"element face 1\nend_header\n", 3, "single_vertex_element_only")
        extra("declared_limit", plain.replace(b"vertex 5", b"vertex 100001"), 3, "vertex_limit")
        extra("crlf", plain.replace(b"\n", b"\r\n")+b"\r\n1 0 0\r\n"*4+b"\t\r\n5 bad 0", 2,
              "invalid_value", vertex=5, line=17, property="y")
        extra("header", plain.replace(b"float x", b"other x"), 3, "header_or_format")
print(json.dumps(results, ensure_ascii=False, sort_keys=True))
