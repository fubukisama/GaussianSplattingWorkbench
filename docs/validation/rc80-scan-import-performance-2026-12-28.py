"""Paired, synthetic Linux QtCore text importer check. See adjacent report."""
import hashlib
import json
from pathlib import Path
import math
import struct
import subprocess
import sys
import tempfile

BASE = "699eff294146ea3c17283343ad5deabf8bcb3962"
HEADER = "X[mm],Y[mm],Z[mm],R,G,B,text_color_valid,intensity,intensity_valid"
SIZES = (8192, 32768, 98304)
PAIRS = 6


def profile_source(source):
    """Instrument only a copy of RC79. Never time the instrumented build for comparisons."""
    source = '#include <QElapsedTimer>\n#include <cstdio>\n' + source.read_text()
    for key, replacement in (
        ("const auto pass=[&]", "qint64 splitNs=0, parseNs=0, readNs=0;\n    const auto pass=[&]"),
        ("const QByteArray bytes=file.readLine(lineLimit+2);",
         "QElapsedTimer raw;raw.start();const QByteArray bytes=file.readLine(lineLimit+2);"
         "rawNs+=raw.nsecsElapsed();"),
        ("QString readLine(", "qint64 rawNs=0;QString readLine("),
        ("auto data=readLine(f,++line,hash);",
         "QElapsedTimer watch;watch.start();auto data=readLine(f,++line,hash);readNs+=watch.nsecsElapsed();"),
        ("QStringList fieldsList;", "watch.start();QStringList fieldsList;"),
        ("consume(parse(fieldsList,m,line));",
         "splitNs+=watch.nsecsElapsed();watch.start();const auto point=parse(fieldsList,m,line);"
         "parseNs+=watch.nsecsElapsed();consume(point);"),
        ("if(first!=second)", 'std::fprintf(stderr,"%lld %lld %lld %lld\\n",static_cast<long long>(rawNs),'
         'static_cast<long long>(readNs),static_cast<long long>(splitNs),'
         'static_cast<long long>(parseNs));if(first!=second)'),
    ):
        assert source.count(key) == 1
        source = source.replace(key, replacement)
    sys.stdout.write(source)


def make(path, mode, rows):
    with path.open("w", encoding="utf8", newline="") as f:
        if mode == "flags":
            f.write("\ufeff// 測点 测站\r\n" + HEADER + "\r\n")
        for i in range(rows):
            xyz = (f"650000.{i:09d}", f"-4500000.{i:08d}", f"+{i % 211}.25e-2")
            if mode == "auto":
                f.write(" ".join(xyz) + f" {i % 256} {(3*i) % 256} {(5*i) % 256}\n")
            else:
                ok = i % 7 != 1
                rgb = f"{i % 65536},{(5*i) % 65536},{(13*i) % 65536}" if ok else (
                    "65535,0,0" if i % 2 else ",NA,0")
                intensity = f"{i % 313},1" if i % 11 != 2 else ("-9999,0" if i % 2 else "NA,0")
                f.write(",".join(xyz) + f",{rgb},{int(ok)},{intensity}\r\n")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def run(exe, mode, path, stop=101, profile=False, oracle=None):
    original = sha(path.read_bytes())
    with tempfile.TemporaryDirectory(dir=path.parent) as td:
        child = subprocess.run([exe, mode, path, td, str(stop)], check=True, capture_output=True)
        record = json.loads(child.stdout)
        timing = record.pop("timing")
        if profile:
            raw, read, split, parse = (int(n) / 1e6 for n in child.stderr.split())
            timing.update(raw_ms=raw, read_ms=read, split_ms=split, parse_ms=parse)
        else:
            assert not child.stderr, child.stderr
        polls = bytes.fromhex(record["polls"])
        assert polls and polls[0] == 0 and list(polls) == sorted(polls)
        files = list(Path(td).iterdir())
        if record["stage"]:
            assert record["path"] and not record["cancelled"] and not record["error"]
            assert len(files) == 1 and polls[-1] == 100
            payload = (files[0] / "points.ply").read_bytes()
            record["ply"] = sha(payload)
            assert record["metadata"]["sourceSha256"] == original
            if oracle:
                oracle(record, payload)
        else:
            assert not files and not record["path"] and not record["metadata"]
        assert sha(path.read_bytes()) == original
        return record, timing


def baseline(folder, plain, instrumented):
    for mode in ("auto", "flags"):
        path = folder / ("points.xyz" if mode == "auto" else "points.csv")
        for rows in SIZES:
            make(path, mode, rows)
            expected, t = run(plain, mode, path)
            assert expected["metadata"]["pointCount"] == rows
            print(mode, rows, t)
        for _ in range(3):
            rec, t = run(instrumented, mode, path, profile=True)
            assert rec == expected
            print("profile", mode, t)


def compare(folder, before, after, sizes=SIZES, pairs=PAIRS):
    records = []
    for mode in ("auto", "flags"):
        path = folder / ("points.xyz" if mode == "auto" else "points.csv")
        for rows in sizes:
            make(path, mode, rows)
            expected = run(before, mode, path)[0]
            assert expected["metadata"]["pointCount"] == rows
            assert expected["standard"] == (mode == "auto")
            assert run(after, mode, path)[0] == expected
            samples = []
            for i in range(pairs):
                sample = {}
                order = [("old", before), ("new", after)]
                for name, exe in order[::1 if i % 2 == 0 else -1]:
                    got, timing = run(exe, mode, path)
                    assert got == expected
                    sample[name] = timing
                samples.append(sample)
            print(mode, rows, "wall_ms (old,new)", [
                (round(s["old"]["wall_ms"], 1), round(s["new"]["wall_ms"], 1)) for s in samples
            ], file=sys.stderr, flush=True)
            records.append(dict(mode=mode, rows=rows, input_bytes=path.stat().st_size,
                                metadata=expected["metadata"], ply=expected["ply"], qt=expected["qt"],
                                poll_count=len(expected["polls"]) // 2, samples=samples))
    return records


def validate(folder, before, after):
    """Compare success, diagnostics, clean cancellation and fresh retries."""
    checked = {"accepted": [], "rejected": {}, "cancel": [], "retry": []}
    path = folder / "合法 path.csv"
    line_limit = 256 * 1024
    prefix = b"X,Y,Z\n" + b"0,0,0\n" * 22
    for eol, label in ((b"", "eof"), (b"\n", "lf"), (b"\r\n", "crlf")):
        for lead, origin in ((b"", "preview"), (prefix, "late")):
            for extra in (0, 1):
                row = b"1,2,3" + b" " * (line_limit - 5 - len(eol) + extra) + eol
                path.write_bytes(lead + row + (b"4,5,6" if eol else b""))
                old = run(before, "auto", path)[0]
                new = run(after, "auto", path)[0]
                assert old == new
                name = origin + "_" + label
                if extra:
                    n = 24 if lead else 1
                    assert f"第 {n} 行" in new["error"] and "256 KiB" in new["error"] and not new["stage"]
                    checked["rejected"][name + "_over"] = n
                else:
                    assert new["stage"] and new["metadata"]["pointCount"] == (22 if lead else 0) + 1 + bool(eol)
                    checked["accepted"].append(name + "_exact")
    for name, data in {
        "bom_quotes": '\ufeff// 点群\nX[cm];Y[cm];Z[cm];name\n-.5;0;1;"a;""b"\n'.encode(),
        "empty_tab": b"X\tY\tZ\tI\r\n1\t2\t3\t\r\n3\t4\t5\t0",
        "spaces": "X[m] Y[m] Z[m]\n+1.25\u3000-3.5  6e-2\n".encode(),
        "long_comment": b"#" + b"z" * (line_limit - 2) + b"\n1,2,3\n4,5,6",
    }.items():
        path.write_bytes(data)
        old = run(before, "auto", path)[0]
        new = run(after, "auto", path)[0]
        assert old == new and new["stage"]
        checked["accepted"].append(name)
    # The last mapped axis is exactly at the column ceiling. Never read a
    # retained view for a missing last cell or silently ignore extra columns.
    wide = b"Y,Z," + b"id," * 253 + b"X\n"
    row = b"2,3," + b"," * 253 + b"1"
    for suffix, label in ((row, "full"), (row[:-2], "short"), (row + b",", "extra")):
        path.write_bytes(wide + (row + b"\n") * 22 + suffix)
        old = run(before, "auto", path)[0]
        new = run(after, "auto", path)[0]
        assert old == new and new["width"] == 256
        if label == "full":
            assert new["stage"] and new["metadata"]["columnsZeroBased"][:3] == [255, 0, 1]
            checked["accepted"].append("column_256")
        else:
            assert not new["stage"] and "第 24 行" in new["error"]
            checked["rejected"]["column_256_" + label] = 24

    # Equal binary payloads across delimiters and the quoted-cell fallback.
    common_ply = None
    for sep, label in ((",", "comma"), (";", "semicolon"), ("\t", "tab"), (" ", "space")):
        header = HEADER.replace(",", sep)
        rows = [header]
        for i in range(96):
            values = ["+650000.000000001", "-0", ".125e+1", "0", "65535", "2",
                      str(i % 2), ("N/a", "-2.5E-2", "nUll", "0")[i % 4], str(i % 2)]
            if i % 3 == 1:
                values = [f'"{cell}"' for cell in values]
            elif i % 3 == 2:
                values = [f"　{cell}\u00a0" for cell in values]
            rows.append(sep.join(values))
        path.write_bytes("\r\n".join(rows).encode())
        old = run(before, "flags", path)[0]
        new = run(after, "flags", path)[0]
        assert old == new and new["stage"] and new["metadata"]["delimiter"] == label
        if common_ply is None:
            common_ply = new["ply"]
        assert new["ply"] == common_ply
        checked["accepted"].append(label + "_mixed")
    make(path, "flags", 30)
    head = path.read_bytes() + "// 备注\r\n\n".encode()
    for name, row in {
        "short": b"1,2,3", "unclosed": b'1,2,3,0,0,0,1,0,"1',
        "nonfinite": b"1,2,inf,0,0,0,1,0,1", "blank_x": b",2,3,0,0,0,1,0,1",
        "rgb": b"1,2,3,65536,0,0,0,0,1", "color_mask": b"1,2,3,0,0,0,2,0,1",
        "intensity_mask": b"1,2,3,0,0,0,1,0,01", "missing": b"1,2,3,0,0,0,1,NA,1",
        "nul": b"1,2,3,0,0,0,1,0,1\x00", "utf8": b"1,2,3,0,0,0,1,0,1\xc3",
    }.items():
        path.write_bytes(head + row + b"\r\n")
        old = run(before, "flags", path)[0]
        new = run(after, "flags", path)[0]
        assert old == new and not new["stage"] and "第 35 行" in new["error"]
        checked["rejected"][name] = 35

    for mode in ("auto", "flags"):
        path = folder / ("retry.xyz" if mode == "auto" else "retry.csv")
        rows = SIZES[1]
        make(path, mode, rows)
        expected = run(before, mode, path)[0]
        assert expected["metadata"]["pointCount"] == rows
        for pc in (0, 25, 50, 80, 100):
            a, old = run(before, mode, path, pc)
            b, new = run(after, mode, path, pc)
            assert a == b and b["cancelled"] and not b["stage"] and not b["error"]
            assert bytes.fromhex(b["polls"])[-1] == pc
            checked["cancel"].append(dict(mode=mode, pc=pc, old=old, new=new))
        assert run(after, mode, path, oracle=lambda rec, ply: verify_rows(rec, ply, mode, rows))[0] == expected
        checked["retry"].append(dict(mode=mode, checked_rows=rows, ply=expected["ply"]))
    return checked


def verify_rows(record, ply, mode, rows):
    """Independent binary checks on the retry, beyond byte parity with RC79."""
    header, data = ply.split(b"end_header\n", 1)
    meta = record["metadata"]
    flags = mode == "flags"
    assert (b"comment unit mm\n" in header) == flags
    assert flags or b"comment unit" not in header
    fmt = struct.Struct("<3d3B3dBdBB" if flags else "<3d3B3dB")
    assert meta["pointCount"] == rows and len(data) == rows * fmt.size
    assert meta["columnsZeroBased"] == [0, 1, 2, 3, 4, 5, 7 if flags else -1]
    assert meta["rgbMaximum"] == (65535 if flags else 255)
    if flags:
        assert meta["colorValidityColumnZeroBased"] == 6 and meta["intensityValidityColumnZeroBased"] == 8
        assert meta["intensityRange"] == [0, 312] and meta["headerLine"] == 2
    counts = [0, 0]
    for i, values in enumerate(fmt.iter_unpack(data)):
        assert values[:3] == (650000 + i / 1e9, -4500000 - i / 1e8, float(f"{i % 211}.25e-2"))
        display, raw, valid = values[3:6], values[6:9], values[9]
        counts[0] += valid
        if not flags:
            assert valid == 1 and display == raw == (i % 256, 3 * i % 256, 5 * i % 256)
            continue
        assert valid == (i % 7 != 1)
        if valid:
            assert raw == (i % 65536, 5 * i % 65536, 13 * i % 65536)
            assert display == tuple(int(v / 65535 * 255 + 0.5) for v in raw)
        else:
            assert display == (160, 160, 160)
            if i % 2:
                assert raw == (65535, 0, 0)
            else:
                assert math.isnan(raw[0]) and math.isnan(raw[1]) and raw[2] == 0
        intensity, valid_i, code = values[10:]
        counts[1] += valid_i
        assert valid_i == (i % 11 != 2)
        if valid_i:
            assert intensity == i % 313 and code == 1 + int(intensity / 312 * 254 + 0.5)
        else:
            assert code == 0 and (intensity == -9999 if i % 2 else math.isnan(intensity))
    assert counts == [meta["validColorCount"], meta["validIntensityCount"]]


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Enable validation assertions")
    if sys.argv[1] == "instrument":
        profile_source(Path(sys.argv[2]))
    elif sys.argv[1] == "baseline":
        with tempfile.TemporaryDirectory() as d:
            baseline(Path(d), *sys.argv[2:])
    elif sys.argv[1] == "compare":
        with tempfile.TemporaryDirectory() as d:
            print(json.dumps(compare(Path(d), *sys.argv[2:])))
    elif sys.argv[1] == "validate":
        with tempfile.TemporaryDirectory() as d:
            print(json.dumps(validate(Path(d), *sys.argv[2:])))
    elif sys.argv[1] == "warm":
        with tempfile.TemporaryDirectory() as d:
            print(json.dumps(compare(Path(d), *sys.argv[2:], sizes=SIZES[-1:])))
    else:
        raise SystemExit("Choose instrument, baseline, compare, validate or warm")
