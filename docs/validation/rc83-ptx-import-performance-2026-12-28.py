"""Linux CPU only. Generates three synthetic Cyclone ASCII stations per input."""
import base64
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

COLS = 256
ROWS = (16, 64, 128)
POSE = ["0 -1 0", "1 0 0", "0 0 1"]
ROT = [
    ["1 0 0", "0 1 0", "0 0 1"],
    ["0 1 0", "-1 0 0", "0 0 1"],
    ["1 0 0", "0 0 1", "0 -1 0"],
]
TRANS = ["0 0 0", "2 -1 -3", "650000.125 -4500000.25 9.5"]


def station(k, cols, rows):
    return [str(cols), str(rows), f"{k+10} 20 -30", *POSE,
            *(s + " 0" for s in ROT[k]), TRANS[k] + " 1"]


def cell(k, i):
    if i % 17 == 1:
        return "0 0 0 1" + (" 1 2 3" if k else "")
    position = "1 2 3" if i == 0 else f"+{i % 513}.{i:09d}\t-{i % 163}.125  {i % 197}.25e-3"
    value = ".125" if k == 2 else ("0", ".25", "1", ".75", ".5")[i % 5]
    color = "0 0 0" if k == 2 or i % 9 == 0 else f"0 {(i % 255) + 1} {i % 256}"
    return position + " " + value + (" " + color if k else "")


def make(path, rows):
    with path.open("wb") as f:
        for k in range(3):
            eol = b"\n" if k != 1 else b"\r\n"
            for line in station(k, COLS, rows):
                f.write(line.encode() + eol)
            for i in range(COLS * rows):
                f.write(cell(k, i).encode())
                if k != 2 or i + 1 < COLS * rows:
                    f.write(eol)


def sha(blob):
    return hashlib.sha256(blob).hexdigest()


def run(exe, path, runs=1, stop=101, profile=False, keep=None):
    before = sha(path.read_bytes())
    with tempfile.TemporaryDirectory(dir=path.parent) as work:
        p = subprocess.run([exe, path, work, str(stop), str(runs)], capture_output=True, check=True)
        record = json.loads(p.stdout)
        timing = record.pop("timing")
        if profile:
            timing["sample_totals_ns"] = [json.loads(line) for line in p.stderr.splitlines()]
            assert len(timing["sample_totals_ns"]) == 2
        else:
            assert not p.stderr, p.stderr
        ticks = bytes.fromhex(record["progress"])
        assert ticks[0] == 0 and list(ticks) == sorted(ticks) and ticks[-1] <= 100
        folders = list(Path(work).iterdir())
        if record["staged"]:
            assert ticks[-1] == 100 and not record["error"] and not record["cancelled"]
            assert len(folders) == 1 and len(list(folders[0].iterdir())) == len(record["layers"]) > 0
            records = []
            for j, meta in enumerate(record["layers"], 1):
                raw = (folders[0] / f"station-{j}.ply").read_bytes()
                header, body = raw.split(b"end_header\n", 1)
                encoded = header.split(b"comment gsw_ptx_source ")[1].split(b"\n")[0]
                origin = json.loads(base64.b64decode(encoded, validate=True))
                assert origin == meta["ptxSource"] and origin["index"] == j
                assert origin["sourceSha256"] == before == meta["sourceSha256"]
                assert origin["sourceKey"] == sha(str(path.resolve()).encode())
                assert origin["sourceUnit"] == "m" and b"\ncomment unit m\n" in header
                if keep is not None:
                    keep.append(raw)
                records.append(dict(whole_ply=sha(raw), body=sha(body), bytes=len(raw)))
            record["digests"] = records
        else:
            assert not record["layers"] and not folders
        assert sha(path.read_bytes()) == before
        return record, timing


def instrument(source):
    """Timing copy of RC82 only. Every sixteenth cell, including holes."""
    code = Path(source).read_text(encoding="utf8")
    code = '#include <QElapsedTimer>\n#include <cstdio>\n' + code
    for old, new in (
        ("QFile &file;", """QFile &file;
  QElapsedTimer watch;
  qint64 samples=0, readNs=0, hashNs=0, parseNs=0, emitNs=0;
  bool sampling=false;"""),
        ("const qint64 n=file.readLine", "if(sampling)watch.start();const qint64 n=file.readLine"),
        ("hash.addData(QByteArrayView", "if(sampling){readNs+=watch.nsecsElapsed();watch.start();}hash.addData(QByteArrayView"),
        ("cursor=bytes.data();", "if(sampling){hashNs+=watch.nsecsElapsed();watch.start();}cursor=bytes.data();"),
        ("next();\n    const Vec local", "sampling=(cell%16==0);samples+=sampling;next();\n    const Vec local"),
        ("if (local==Vec{}) return;", "if(local==Vec{}){if(sampling)parseNs+=watch.nsecsElapsed();sampling=false;return;}"),
        ("consume(p,local,quint32(cell));", """if(sampling){parseNs+=watch.nsecsElapsed();watch.start();}
    consume(p,local,quint32(cell));
    if(sampling)emitNs+=watch.nsecsElapsed();sampling=false;"""),
        ("if (pass) tick(100);", r'''std::fprintf(stderr,"[%lld,%lld,%lld,%lld,%lld]\n",
          (long long)reader.samples,(long long)reader.readNs,(long long)reader.hashNs,
          (long long)reader.parseNs,(long long)reader.emitNs);
      if (pass) tick(100);'''),
    ):
        assert code.count(old) == 1, old
        code = code.replace(old, new)
    sys.stdout.write(code)


def baseline(path, old, profiled):
    observations = []
    for rows in ROWS:
        make(path, rows)
        expected, first = run(old, path)
        again, repeated = run(old, path, 2)
        assert expected == again and len(expected["layers"]) == 3
        observations.append(dict(cells=COLS * rows * 3, fresh=first, repeat=repeated))
    profiles = []
    for _ in range(3):
        got, timed = run(profiled, path, profile=True)
        assert got == expected
        profiles.append(timed)
    return dict(observations=observations, profiles=profiles)



def verify(record, outputs, rows):
    """Decode every field against the source convention, without using the C++ serializer."""
    assert len(outputs) == len(record["layers"]) == 3
    result = []
    for k, (ply, meta) in enumerate(zip(outputs, record["layers"])):
        header, body = ply.split(b"end_header\n", 1)
        desc = meta["ptxSource"]
        assert desc["scannerPosition"] == [k+10, 20, -30]
        assert desc["scannerAxes"] == [list(map(int, a.split())) for a in POSE]
        assert desc["pointMatrixRows"] == [
            *(list(map(int, a.split())) + [0] for a in ROT[k]), list(map(float, TRANS[k].split())) + [1]]
        assert (desc["columns"], desc["rows"], desc["sourceCellCount"]) == (COLS, rows, rows * COLS)
        assert desc["fields"] == (7 if k else 4) and desc["cellOrder"] == "file"
        fmt = struct.Struct("<3d3B3dBdBB3dI" if k else "<3ddBB3dI")
        seen = colors = zeros = holes = 0
        for i in range(rows * COLS):
            values = cell(k, i).split()
            x, y, z, intensity = map(float, values[:4])
            if (x, y, z) == (0, 0, 0):
                holes += 1
                continue
            point = fmt.unpack_from(body, seen * fmt.size)
            world = [(x, y, z), (2-y, x-1, z-3), (650000.125+x, -4500000.25-z, 9.5+y)][k]
            assert point[:3] == world and point[-4:] == (x, y, z, i)
            if k:
                rgb = tuple(map(int, values[4:]))
                assert point[6:9] == rgb and point[9] == int(any(rgb))
                assert point[3:6] == (rgb if any(rgb) else (160, 160, 160))
                colors += int(any(rgb))
            code = 128 if k == 2 else 1 + int(254 * intensity + .5)
            assert point[-7:-4] == (intensity, 1, code)
            seen += 1
            zeros += intensity == 0
        assert seen * fmt.size == len(body)
        assert meta["pointCount"] == meta["validIntensityCount"] == desc["sourcePointCount"] == seen
        assert meta["intensityRange"] == ([.125, .125] if k == 2 else [0, 1])
        assert colors == meta["validColorCount"] and meta["hasRgb"] == bool(colors)
        assert holes == desc["missingCells"] and f"element vertex {seen}\n".encode() in header
        result.append(dict(points=seen, holes=holes, zero_intensity=zeros, colors=colors, stride=fmt.size))
    return result


def controls(path, old, new):
    # One full output chunk with an empty tail, and one record on either side.
    for delta in (-1, 0, 1):
        with path.open("wb") as f:
            for k, stride in enumerate((62, 90)):
                n = (512 * 1024 + stride - 1) // stride + delta
                f.write(("\n".join(station(k, n, 1)) + "\n").encode())
                f.write((b"1 2 3 0 0 1 255\n" if k else b"1 2 3 0\n") * n)
        a, b = [], []
        ref = run(old, path, keep=a)[0]
        assert run(new, path, keep=b)[0] == ref and a == b and len(a) == 2
        for ply, stride in zip(b, (62, 90)):
            body = ply.split(b"end_header\n", 1)[1]
            n = (512 * 1024 + stride - 1) // stride + delta
            assert len(body) == stride * n
            assert all(struct.unpack_from("<I", body, (i+1)*stride-4)[0] == i for i in range(n))

    prefix = ("\n".join(station(0, 1, 1) + ["1 2 3 0"] + station(1, 2, 1)
                        + ["1 2 3 .125 0 1 255"]) + "\n").encode()
    row = b"2 3 4 0 0 1 255"
    bad = [b"", b"nan 2 3 0 0 1 2", b"1 2 3 0", b"1 2 3 0 0 1 256",
           b"0 0 0 1.1 0 1 2", b"1e10 2 3 0 0 0 0"]
    endings = (b"\n", b"\r\n", b"")
    errors = []
    for suffix in bad + [row.ljust(4097-len(e)) + e for e in endings]:
        path.write_bytes(prefix + suffix)
        ref = run(old, path)[0]
        assert run(new, path)[0] == ref
        assert "23" in ref["error"] and not ref["cancelled"] and not ref["staged"]
        errors.append(ref["error"])
    for ending in endings:
        path.write_bytes(prefix + row.ljust(4096-len(ending)) + ending)
        ref = run(old, path)[0]
        assert run(new, path)[0] == ref and ref["staged"] and len(ref["layers"]) == 2

    make(path, ROWS[-1])
    expected = run(old, path)[0]
    cancels = []
    for stop in (0, 22, 50, 75, 98, 100):
        ref, before = run(old, path, stop=stop)
        rec, after = run(new, path, stop=stop)
        assert ref == rec and rec["cancelled"] and not rec["staged"] and not rec["error"]
        ticks = bytes.fromhex(rec["progress"])
        assert ticks[-1] >= stop and all(t < stop for t in ticks[:-1])
        assert run(new, path)[0] == expected and expected["staged"]
        cancels.append(dict(stop=stop, actual=ticks[-1], old=before, new=after, retry=True))
    return dict(chunk_boundaries=6, line23_errors=errors, full_length_ok=3, cancels=cancels)


def compare(path, old, new):
    results = []
    for rows in ROWS:
        make(path, rows)
        original = []
        expected, _ = run(old, path, keep=original)
        counts = verify(expected, original, rows)
        for runs in (1, 2):
            for exe in (old, new):
                outputs = []
                rec, _ = run(exe, path, runs, keep=outputs)
                assert rec == expected and outputs == original
            samples = []
            devices = [("old", old), ("new", new)]
            for i in range(10):
                pair = {}
                for label, exe in (reversed(devices) if i % 2 else devices):
                    rec, pair[label] = run(exe, path, runs)
                    assert rec == expected
                samples.append(pair)
            results.append(dict(mode="repeat" if runs == 2 else "fresh", rows=rows, cells=3*COLS*rows,
                                qt=expected["qt"], input_bytes=path.stat().st_size,
                                source_sha256=sha(path.read_bytes()), digests=expected["digests"],
                                poll_count=len(bytes.fromhex(expected["progress"])),
                                stations=counts, samples=samples))
    return results


def commit_probe(source):
    """Additional timing on throwaway copies only. One line per successful import."""
    code = Path(source).read_text(encoding="utf8")
    code = '#include <QElapsedTimer>\n#include <cstdio>\n' + code
    for old, new in (
        ("QList<Scan> scans;", "qint64 commitNs=0;QList<Scan> scans;"),
        ("if (!out.commit()) writeError();", """QElapsedTimer committing;
          committing.start();
          if (!out.commit()) writeError();
          commitNs+=committing.nsecsElapsed();"""),
        ("result.layers=std::move(layers);",
         r'std::fprintf(stderr,"%lld\n",(long long)commitNs);result.layers=std::move(layers);'),
    ):
        assert code.count(old) == 1, old
        code = code.replace(old, new)
    sys.stdout.write(code)


def commits(path, old, new):
    make(path, ROWS[0])
    expected = None
    observations = []
    for i in range(20):
        pair = {}
        binaries = [("old", old), ("new", new)]
        for label, exe in (reversed(binaries) if i % 2 else binaries):
            rec, t = run(exe, path, runs=2, profile=True)
            if expected is None:
                expected = rec
            assert rec == expected and len(rec["layers"]) == 3
            _, ns = t.pop("sample_totals_ns")
            assert 0 < ns <= t["write_pass_ms"] * 1e6
            t["commit_ms"] = ns / 1e6
            t["outside_commit_ms"] = t["wall_ms"] - t["commit_ms"]
            pair[label] = t
        observations.append(pair)
    return observations


if __name__ == "__main__":
    if not __debug__:
        sys.exit("Enable assertions")
    if sys.argv[1] == "instrument":
        instrument(sys.argv[2])
    elif sys.argv[1] == "commit_probe":
        commit_probe(sys.argv[2])
    elif sys.argv[1] == "baseline":
        with tempfile.TemporaryDirectory() as td:
            print(json.dumps(baseline(Path(td) / "測站 data.ptx", *sys.argv[2:]), indent=2))
    elif sys.argv[1] in ("controls", "compare", "commits"):
        check = {"controls": controls, "compare": compare, "commits": commits}[sys.argv[1]]
        with tempfile.TemporaryDirectory() as td:
            print(json.dumps(check(Path(td) / "測站 data.ptx", *sys.argv[2:]), separators=(",", ":")))
    else:
        sys.exit("Expected instrument, baseline, controls, compare, commit_probe or commits")
