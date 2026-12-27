# SPDX-License-Identifier: MIT
"""Run with two locally built QtCore probes, baseline first. Linux CPU, no input data required."""
import hashlib
import json
from pathlib import Path
from statistics import median
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

N = 6
BINS = [Path(x).resolve() for x in sys.argv[1:]]
if len(BINS) != 2 or not __debug__:
    raise SystemExit("Use python3 -B <driver.py> <baseline> <candidate>")


def sha(b):
    return hashlib.sha256(b).hexdigest()


def fixture(count, with_i):
    raw, body = bytearray(), bytearray()
    if with_i:
        raw += b"\xef\xbb\xbfx[mm],y[mm],z[mm],red,green,blue,intensity\r\n"
    for k in range(count):
        x = 650000 + k
        y = k % 31
        colors = k % 256, 128, 255
        if with_i:
            value = ("0", "NA", "12.5")[k % 3]
            raw += f'+{x}.125,{y}.5,"-2.5e-1",{colors[0]},128,255,{value}\r\n'.encode()
        else:
            raw += f"{x}.125  {y}.5 -0.25 {colors[0]} 128 255\n".encode()
        body += struct.pack("<dddBBBdddB", x + .125, y + .5, -.25, *colors, *colors, 1)
        if with_i:
            body += struct.pack("<dBB", (0., float("nan"), 12.5)[k % 3], k % 3 != 1, (1, 0, 255)[k % 3])
    return bytes(raw), bytes(body)


def case(root, count, with_i, boundary=False):
    raw, body = fixture(count, with_i)
    if boundary:
        # Maximal CRLF comment on both sides of the preview boundary. No final newline.
        line = b"#" + b" " * (256 * 1024 - 3) + b"\r\n"
        raw = line + raw.rstrip(b"\n") + b"\n" + line + b"1 2 3 0 128 255"
        body += struct.pack("<dddBBBdddB", 1, 2, 3, 0, 128, 255, 0, 128, 255, 1)
        count += 1
    assert len(raw) < 2**20
    path = root / (str(count) + (".csv" if with_i else ".xyz"))
    with path.open("xb") as f:
        f.write(raw)
    reference = None

    def run(idx, mode):
        nonlocal reference
        result = subprocess.run([BINS[idx], mode, path], check=True, capture_output=True, timeout=15)
        envelope, ply = result.stdout.split(b"\n", 1)
        data = json.loads(envelope)
        meta, prefix, qt = (data.pop(key) for key in ("metadata", "prefixBytes", "qt"))
        assert not result.stderr and path.read_bytes() == raw
        assert meta["pointCount"] == count and meta["sourceSha256"] == sha(raw)
        assert meta["hasIntensity"] == with_i and meta["validColorCount"] == count
        assert meta["validIntensityCount"] == (count - (count + 1) // 3 if with_i else 0)
        if reference is None:
            header, data_bytes = ply.split(b"end_header\n", 1)
            assert data_bytes == body and len(ply) < 2**20
            assert (b"comment unit mm\n" in header) == with_i
            assert with_i or (b"comment unit" not in header and b"intensity" not in header)
            reference = qt, prefix, meta, ply
        assert (qt, prefix, meta, ply) == reference
        return data

    for idx in (0, 1):
        run(idx, "time")
    qt, prefix, meta, ply = reference
    details = dict(name=path.name, qt=qt, points=count, sourceBytes=len(raw), sourceSha256=sha(raw),
                   plyBytes=len(ply), plySha256=sha(ply), previewPrefixBytes=prefix)
    if boundary:
        return details
    details["rounds"] = []
    for round_no in range(2):
        pairs = []
        for i in range(N):
            pair = [None, None]
            for idx in ((0, 1) if (i + round_no) % 2 == 0 else (1, 0)):
                trial = run(idx, "time")
                pair[idx] = [trial["previewNs"], trial["convertNs"], trial["totalNs"]]
            pairs.append(pair)
        med = [[median(p[i][j] for p in pairs) for j in range(3)] for i in (0, 1)]
        details["rounds"].append(dict(pairsNs=pairs, mediansNs=med,
                                      totalReductionPct=round(100*(1-med[1][2]/med[0][2]), 3),
                                      faster=sum(p[1][2] < p[0][2] for p in pairs)))
    details["warmRounds"] = []
    for order in ((0, 1), (1, 0)):
        trials = [None, None]
        for idx in order:
            trials[idx] = run(idx, "warm")["ns"]
        med = [[median(row[j] for row in batch) for j in range(3)] for batch in trials]
        details["warmRounds"].append(dict(timesNs=trials, mediansNs=med,
                                          totalReductionPct=round(100*(1-med[1][2]/med[0][2]), 3)))
    details["heapPairs"] = [[run(0, "heap"), run(1, "heap")] for _ in range(3)]
    return details


with TemporaryDirectory() as tmp:
    folder = Path(tmp)
    cases = [case(folder, n, csv_input) for n in (512, 12288) for csv_input in (False, True)]
    edge = case(folder, 24, False, True)
print(json.dumps(dict(variants=["baseline", "reuse"], columns=["preview", "convert", "total"],
                      cases=cases, limitAndLastLine=edge), indent=2))
