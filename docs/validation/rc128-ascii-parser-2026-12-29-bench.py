"""Real RC124 / RC126 / trial CLI controls. Requires the sibling RC126 harness and the frozen plan."""
from hashlib import sha256
import json
from pathlib import Path
import runpy
import sys
import tempfile

HERE = Path(__file__).parent
HARNESS = HERE / "rc126-crop-performance-2026-12-29.py"
if sha256(HARNESS.read_bytes()).hexdigest() != "55728ec4b75f0f2b2464a05811bf5f3bb90fcdafad6a90e418efac5cef987557":
    raise RuntimeError("Use the original RC126 harness")
H = runpy.run_path(str(HARNESS))
PLAN = json.loads((HERE / "rc128-ascii-parser-2026-12-29-plan.json").read_bytes())


def prepare(source, fmt, n, fields):
    expected, hashes = H["fixture"](source, fmt, n)
    if fields == 11:
        return expected, hashes
    assert fields == 24 and fmt == "ascii"
    # Append 13 ordinary custom survey attributes. Keep the original mixed whitespace.
    extra = b"".join(f"property float sample_{i}\n".encode() for i in range(13))
    narrow = source.with_suffix(".narrow")
    source.rename(narrow)
    with narrow.open("rb") as src, source.open("xb") as dst:
        header = b""
        while not header.endswith(b"end_header\n"):
            line = src.readline()
            assert line
            header += line
        header = header.replace(b"end_header\n", extra + b"end_header\n")
        dst.write(header)
        keys = [sha256(header.replace(f"vertex {n}\n".encode(), f"vertex {t['count']}\n".encode()))
                for t in expected["tiles"]]
        buffered = peak = 0
        for i, row in enumerate(src):
            eol = b"\r\n" if row.endswith(b"\r\n") else b"\n"
            values = b"  +1.5e-3\t-0.5 1.25 0 7 2.5 -4 27 1 3 42 .125 " + str(i % 127).encode()
            raw = row[:-len(eol)] + values + eol
            dst.write(raw)
            cell = H["row_key"](i)[2]
            if cell is not None:
                keys[cell].update(raw)
                if buffered + len(raw) > 4 * 1024**2:
                    buffered = 0
                buffered += len(raw)
                peak = max(peak, buffered)
        assert i + 1 == n
    expected.update(sourceSha256=H["digest"](source), peakBufferedPayload=peak)
    return expected, [key.hexdigest() for key in keys]


def run(programs, fmt, n, fields):
    with tempfile.TemporaryDirectory(prefix="crop-rows-") as root:
        src = Path(root) / "測量 cloud.ply"
        expected, hashes = prepare(src, fmt, n, fields)
        orders = PLAN["triples"] + (PLAN["extraAscii"] if fmt == "ascii" else [])
        reference = None
        print(json.dumps(dict(scenario=[fmt,n,fields], sourceBytes=src.stat().st_size,
                              sourceSha256=expected["sourceSha256"], count=expected["keptPoints"],
                              tilesSha256=sha256("".join(hashes).encode("ascii")).hexdigest(),
                              peakPayload=expected["peakBufferedPayload"])), flush=True)
        for order in orders:
            sample = dict(order=order)
            for label in order:
                with tempfile.TemporaryDirectory(dir=root) as work:
                    sample[label], proof = H["invoke"](programs[label], src, Path(work)/"tiles", expected, hashes)
                    if reference is None:
                        reference = proof
                    assert reference == proof
            print(json.dumps(dict(**sample, **reference)), flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    exe = dict(zip("ABC", (Path(x).resolve(strict=True) for x in sys.argv[1:]), strict=True))
    for scenario in PLAN["scenarios"]:
        run(exe, *scenario)
