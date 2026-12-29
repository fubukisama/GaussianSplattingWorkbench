"""RC126 real Linux CLI comparison. Use -I -B, not -O. Only generates temporary data."""
from collections import Counter
from hashlib import file_digest, sha256
import json
import os
from pathlib import Path
import statistics
import struct
import subprocess
import sys
import tempfile
import time

PLAN = json.loads(Path(__file__).with_name(Path(__file__).stem + "-plan.json").read_bytes())
PROJECTION = b'LOCAL_CS["Synthetic test",UNIT["metre",1]]\r\n'
FIELDS = ["double Z", "double x", "double Y", "float scale_0", "uint original_id", "ushort red",
          "ushort green", "ushort blue", "uchar text_color_valid", "double intensity", "uchar intensity_valid"]
BOUNDS = "650000,4500000,-4,650004,4500004,4"


def digest(path):
    with path.open("rb") as f:
        return file_digest(f, "sha256").hexdigest()


def row_key(i):
    # Pairs of coincident rows with distinct attributes. Step is a quarter metre.
    slot = (i // 2 * 97) % (18 * 17)
    x, y = slot % 18, slot // 18
    cell = min(x // 4, 3) + 4 * min(y // 4, 3) if x <= 16 else None
    return x, y, cell


def fixture(src, fmt, n):
    def header(count):
        return (f"ply\nformat {fmt} 1.0\ncomment units m\nelement vertex {count}\n" +
                "".join(f"property {field}\n" for field in FIELDS) + "end_header\n").encode("ascii")
    counts = Counter(row_key(i)[2] for i in range(n))
    payloads = [sha256(header(counts[k])) for k in range(16)]
    tiles = [dict(cell=k, count=counts[k], file=f"tile_{k%4}_{k//4}_0.ply",
                  validIntensityCount=0, validColorCount=0) for k in range(16)]
    layout = struct.Struct((">" if fmt == "binary_big_endian" else "<") + "dddfIHHHBdB")
    src.with_suffix(".prj").write_bytes(PROJECTION)
    buffered = peak = 0
    with src.open("xb") as out:
        out.write(header(n))
        for i in range(n):
            x, y, k = row_key(i)
            valid_i, valid_c = int(i % 7 != 1), int(i % 5 != 1)
            strength = (i % 2001) / 8 if valid_i else 999
            data = ((i // 2 % 33 - 16) / 4, 650000 + x / 4, 4500000 + y / 4,
                    (i % 8 + 1) / 8, 4000000000 + i, i % 65536, i * 5 % 65536,
                    i * 7 % 65536, valid_c, strength, valid_i)
            if fmt == "ascii":
                text = " ".join(map(str, data))
                row = ((text + "\n") if i % 16 else (" \t" + text.replace(" ", "\t  ") + " \r\n")).encode("ascii")
            else:
                row = layout.pack(*data)
            out.write(row)
            if k is None:
                continue
            if buffered + len(row) > 4 * 1024**2:
                buffered = 0
            buffered += len(row)
            peak = max(peak, buffered)
            payloads[k].update(row)
            t = tiles[k]
            t["validColorCount"] += valid_c
            if valid_i:
                t["validIntensityCount"] += 1
                lo, hi = t.get("intensityRange", [strength, strength])
                t["intensityRange"] = [min(lo, strength), max(hi, strength)]
    return dict(sourceSha256=digest(src), sourceName=src.name, sourcePoints=n,
                keptPoints=n-counts[None], boundsMin=[650000,4500000,-4], boundsMax=[650004,4500004,4],
                blockPayloadLimit=4 * 1024**2, peakBufferedPayload=peak, grid=PLAN["grid"], outside=False,
                schema="gsw.source_cloud_crop/1", tiles=tiles), [h.hexdigest() for h in payloads]


def invoke(exe, src, dst, expected, hashes):
    args = [exe, "--crop-point-cloud", src, dst, "--bounds", BOUNDS, "--grid", "4,4,1"]
    with tempfile.TemporaryFile() as stdout, tempfile.TemporaryFile() as stderr:
        start = time.perf_counter_ns()
        with subprocess.Popen(args, stdout=stdout, stderr=stderr) as proc:
            _, status, r = os.wait4(proc.pid, 0)
            elapsed = time.perf_counter_ns() - start
            proc.returncode = os.waitstatus_to_exitcode(status)
        stdout.seek(0)
        stderr.seek(0)
        raw = stdout.read()
        assert proc.returncode == 0, (proc.returncode, stderr.read()[-500:])
        assert json.loads(raw) == dict(ok=True, error="", result=expected)
    rec = dst / "crop.json"
    assert json.loads(rec.read_bytes()) == expected
    assert digest(src) == expected["sourceSha256"] and src.with_suffix(".prj").read_bytes() == PROJECTION
    assert len(list(dst.iterdir())) == 33 and not list(dst.parent.glob("cloud-crop-*"))
    for tile, h in zip(expected["tiles"], hashes, strict=True):
        f = dst / tile["file"]
        assert digest(f) == h and f.with_suffix(".prj").read_bytes() == PROJECTION
    return dict(exit=proc.returncode, wallMs=round(elapsed / 1e6, 4),
                cpuMs=round((r.ru_utime+r.ru_stime)*1000, 4), maxRssKiB=r.ru_maxrss), \
        dict(stdout=sha256(raw).hexdigest(), cropJson=digest(rec))


def pair_case(a, b, fmt, size, mode):
    records = []
    with tempfile.TemporaryDirectory(prefix="crop-data-") as temp:
        src = Path(temp) / "測量 cloud.ply"
        expected, hashes = fixture(src, fmt, size)
        reference = None
        for order in (["AB"] if mode == "diagnostic" else ["AB", "BA"] * 3):
            sample = dict(order=order)
            for variant in order:
                with tempfile.TemporaryDirectory(dir=temp) as work:
                    sample[variant], proof = invoke(a if variant=="A" else b, src, Path(work)/"tiles",
                                                    expected, hashes)
                    if reference is None:
                        reference = proof
                    assert reference == proof
            records.append(sample)
        out = dict(format=fmt, count=size, retained=expected["keptPoints"], sourceBytes=src.stat().st_size,
                   source=expected["sourceSha256"], sidecar=sha256(PROJECTION).hexdigest(), mode=mode,
                   allTileHashes=sha256("".join(hashes).encode("ascii")).hexdigest(),
                   peakPayload=expected["peakBufferedPayload"], records=records, **reference)
    for metric in ("wallMs", "cpuMs", "maxRssKiB"):
        pairs = [(r["A"][metric],r["B"][metric]) for r in records]
        out[metric] = dict(a=statistics.median(x for x,_ in pairs), b=statistics.median(y for _,y in pairs),
                           wins=sum(y<x for x,y in pairs),
                           pairedReductionPct=round(statistics.median(100*(1-y/x) for x,y in pairs),3))
    print(json.dumps(out, sort_keys=True), flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required.")
    mode = sys.argv[1]
    a, b = [Path(x).resolve(strict=True) for x in sys.argv[2:]]
    assert mode in {"primary", "O2", "diagnostic"}
    for fmt, size in PLAN["cases"] if mode == "primary" else [("ascii", 65536)]:
        pair_case(a, b, fmt, size, mode)
