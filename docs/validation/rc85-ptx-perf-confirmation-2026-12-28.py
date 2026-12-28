"""RC85. Native readCyclone on synthetic inputs only. Run with Python 3.12."""
import base64
import hashlib
from statistics import median
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

COLS = 256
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


CASES = {
    "small": ([(0, 16), (1, 16), (2, 16)], 16),
    "previous": ([(0, 128), (1, 128), (2, 128)], 8),
    "large1": ([(1, 1024)], 8),
    "large2": ([(1, 2048)], 8),
    "middle": ([(0, 256)], 8),
    "mixed": ([(0, 128), (1, 1152), (2, 32)], 8),
}


def make(path, spec):
    with path.open("wb") as f:
        for k, rows in spec:
            eol = b"\n" if k != 1 else b"\r\n"
            for line in station(k, COLS, rows):
                f.write(line.encode() + eol)
            for i in range(COLS * rows):
                f.write(cell(k, i).encode())
                if k != 2 or i + 1 < COLS * rows:
                    f.write(eol)


def sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def check_same(a, b):
    with a.open("rb") as f, b.open("rb") as g:
        while True:
            chunk = f.read(262144)
            assert chunk == g.read(262144)
            if not chunk:
                return


def run(exe, path, count, runs=1, stop=101, save=None, match=None):
    before = sha(path)
    with tempfile.TemporaryDirectory(dir=path.parent) as workspace:
        cmd = [exe, path, workspace, str(stop), str(runs), str(count)]
        call = subprocess.run(cmd, check=True, capture_output=True)
        assert not call.stderr, call.stderr
        record = json.loads(call.stdout)
        timing = record.pop("timing")
        ticks = bytes.fromhex(record["progress"])
        assert ticks[0] == 0 and list(ticks) == sorted(ticks) and ticks[-1] <= 100
        folders = list(Path(workspace).iterdir())
        if record["staged"]:
            assert ticks[-1] == 100 and not record["error"] and not record["cancelled"]
            assert len(folders) == 1 and len(list(folders[0].iterdir())) == len(record["layers"]) == count
            digests = []
            for j, meta in enumerate(record["layers"], 1):
                out = folders[0] / f"station-{j}.ply"
                with out.open("rb") as f:
                    header = []
                    while True:
                        line = f.readline()
                        assert line and len(header) < 100
                        if line == b"end_header\n":
                            break
                        header.append(line)
                    assert b"comment unit m\n" in header
                    encoded = [a.split()[2] for a in header if a.startswith(b"comment gsw_ptx_source ")]
                    assert len(encoded) == 1
                    origin = json.loads(base64.b64decode(encoded[0], validate=True))
                    body = hashlib.file_digest(f, "sha256").hexdigest()
                assert origin == meta["ptxSource"] and origin["index"] == j
                assert origin["sourceSha256"] == before == meta["sourceSha256"]
                assert origin["sourceKey"] == hashlib.sha256(str(path.resolve()).encode()).hexdigest()
                assert origin["sourceUnit"] == "m"
                digests.append(dict(whole_ply=sha(out), body=body, bytes=out.stat().st_size))
                if match:
                    check_same(match / out.name, out)
                if save:
                    assert not (save / out.name).exists()
                    out.rename(save / out.name)
            record["digests"] = digests
        else:
            assert not record["layers"] and not folders
        assert sha(path) == before
        return record, timing



def verify(record, folder, spec):
    """Decode every field against the source convention, without using the C++ serializer."""
    assert len(spec) == len(record["layers"])
    result = []
    for j, ((k, rows), meta) in enumerate(zip(spec, record["layers"]), 1):
        with (folder / f"station-{j}.ply").open("rb") as f:
            header = b""
            while True:
                line = f.readline()
                assert line
                if line == b"end_header\n":
                    break
                header += line
            body = f.read()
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
    prefix = ("\n".join(station(0, 1, 1) + ["1 2 3 0"] + station(1, 2, 1)
                        + ["1 2 3 .125 0 1 255"]) + "\n").encode()
    row = b"2 3 4 0 0 1 255"
    bad = [b"", b"nan 2 3 0 0 1 2", b"1 2 3 0", b"1 2 3 0 0 1 256",
           b"0 0 0 1.1 0 1 2", b"1e10 2 3 0 0 0 0"]
    endings = (b"\n", b"\r\n", b"")
    errors = []
    for suffix in bad + [row.ljust(4097-len(e)) + e for e in endings]:
        path.write_bytes(prefix + suffix)
        ref = run(old, path, 2)[0]
        assert run(new, path, 2)[0] == ref
        assert "23" in ref["error"] and not ref["cancelled"] and not ref["staged"]
        errors.append(ref["error"])
    for ending in endings:
        path.write_bytes(prefix + row.ljust(4096-len(ending)) + ending)
        ref = run(old, path, 2)[0]
        assert run(new, path, 2)[0] == ref and ref["staged"] and len(ref["layers"]) == 2

    make(path, CASES["previous"][0])
    expected = run(old, path, 3)[0]
    cancels = []
    for stop in (0, 22, 50, 75, 98, 100):
        ref, before = run(old, path, 3, stop=stop)
        rec, after = run(new, path, 3, stop=stop)
        assert ref == rec and rec["cancelled"] and not rec["staged"] and not rec["error"]
        ticks = bytes.fromhex(rec["progress"])
        assert ticks[-1] >= stop and all(t < stop for t in ticks[:-1])
        assert run(new, path, 3)[0] == expected and expected["staged"]
        cancels.append(dict(stop=stop, actual=ticks[-1], old=before, new=after, retry=True))
    return dict(line23_errors=errors, full_length_ok=3, cancels=cancels)


def log(**row):
    print(json.dumps(row, ensure_ascii=False, separators=(",", ":")), flush=True)


def summary(pairs):
    result = {}
    for key in ("wall_ms", "cpu_ms", "validate_ms", "write_pass_ms", "max_poll_gap_ms", "rss_KiB"):
        a = [p["old"][key] for p in pairs]
        b = [p["new"][key] for p in pairs]
        pa = [100 * (x-y) / x for x, y in zip(a, b)]
        result[key] = [median(a), median(b), median(pa), sum(x > y for x, y in zip(a, b))]
    return result


def bench(folder, name, old, new):
    path = folder / "測站 data.ptx"
    spec, rounds = CASES[name]
    make(path, spec)
    n = len(spec)
    ref = run(old, path, n, save=folder)[0]
    counts = verify(ref, folder, spec)
    assert run(new, path, n, match=folder)[0] == ref
    log(case=name, cells=sum(rows * COLS for _, rows in spec), input_bytes=path.stat().st_size,
        source_sha256=sha(path), stations=counts, digests=ref["digests"],
        polls=len(bytes.fromhex(ref["progress"])), qt=ref["qt"])
    for runs, mode in [(1, "fresh"), (2, "repeat")]:
        binaries = [("old", old), ("new", new)]
        pairs = []
        for i in range(rounds):
            pair = {}
            for label, exe in (reversed(binaries) if i % 2 else binaries):
                rec, timing = run(exe, path, n, runs=runs)
                log(case=name, mode=mode, pair=i+1, version=label, timing=timing)
                assert rec == ref
                pair[label] = timing
            pairs.append(pair)
        log(case=name, mode=mode, summary=summary(pairs))


if __name__ == "__main__":
    if not __debug__:
        sys.exit("Enable assertions")
    stage, before, after = sys.argv[1:]
    if stage == "controls":
        with tempfile.TemporaryDirectory() as td:
            log(controls=controls(Path(td) / "測站 data.ptx", before, after))
    else:
        names = {"primary": list(CASES)[:4], "holdout": list(CASES)[4:]}[stage]
        for name in names:
            with tempfile.TemporaryDirectory() as td:
                bench(Path(td), name, before, after)
