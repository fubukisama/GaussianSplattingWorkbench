"""Use the integrated application and the sibling QtCore worker probe. Synthetic data only."""
from hashlib import sha256
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


# Z, x, Y, scale_0, ID, raw RGB, color flag, intensity, intensity flag.
COLUMNS = ("double Z", "double x", "double Y", "float scale_0", "uint source_id",
           "ushort red", "ushort green", "ushort blue", "uchar text_color_valid",
           "double intensity", "uchar intensity_valid")
ROWS = [(1.5, 650000.125, 4500000.25, .125, 91, 0, 0, 0, 1, 0, 1),
        (-.5, 650000.375, 4500000.75, .25, 44, 2, 3, 4, 1, 6, 1),
        (-.5, 650000.375, 4500000.75, .75, 13, 88, 77, 66, 0, 999, 0),
        (-1, 650002.625, 4500001.25, 1.25, 4000000123, 65535, 257, 7, 1, 12.5, 1),
        (0, 650001.125, 4500000.25, .5, 42, 42, 2, 1, 0, 42.25, 1),
        (3, 650001.125, 4500000.25, .625, 31, 65535, 0, 65535, 1, 750, 1)]
# Manually computed results for 2*(P-pivot)+pivot+translation with row 1 deleted.
EDITED = [(4, 650000.625, 4500000, *ROWS[0][3:]),
          (0, 650001.125, 4500001, *ROWS[2][3:]),
          (-1, 650005.625, 4500002, *ROWS[3][3:]),
          (1, 650002.625, 4500000, *ROWS[4][3:])]
PRJ = b'LOCAL_CS["Synthetic survey",UNIT["metre",1]]\r\n'


def ply(fmt, rows):
    header = (f"ply\nformat {fmt} 1.0\ncomment units m\nelement vertex {len(rows)}\n"
              + "".join(f"property {field}\n" for field in COLUMNS) + "end_header\n").encode("ascii")
    if fmt == "ascii":
        return header + "".join(" ".join(format(x, ".17g") for x in row) + "\n" for row in rows).encode("ascii")
    layout = struct.Struct(("<" if "little" in fmt else ">") + "dddfIHHHBdB")
    return header + b"".join(layout.pack(*row) for row in rows)


def invoke(*args):
    p = subprocess.run(args, capture_output=True, timeout=20)
    if p.returncode:
        raise RuntimeError(f"{Path(args[0]).name} exit {p.returncode} {p.stderr[-320:]!r}")
    return json.loads(p.stdout)


def crop(app, source, folder, bounds, before, after, colors, intensities):
    raw = source.read_bytes()
    message = invoke(app, "--crop-point-cloud", source, folder, "--bounds", bounds)
    assert message["ok"] and message["error"] == ""
    result = message["result"]
    assert json.loads((folder / "crop.json").read_bytes()) == result
    assert result["sourcePoints"] == before and result["keptPoints"] == after
    assert result["sourceSha256"] == sha256(raw).hexdigest()
    assert result["tiles"] == [dict(cell=0, file="crop.ply", count=after, validColorCount=colors,
                                    validIntensityCount=intensities, intensityRange=[0, 42.25])]
    assert source.read_bytes() == raw
    return folder / "crop.ply"


def run(app, probe, work, fmt):
    work.mkdir()
    source = work / "測量 cloud.ply"
    original = ply(fmt, ROWS)
    source.write_bytes(original)
    side = source.with_suffix(".prj")
    side.write_bytes(PRJ)
    tile = crop(app, source, work/"first", "650000.125,4500000.25,-1,650002.625,4500001.25,1.5",
                6, 5, 3, 4)
    assert tile.read_bytes() == ply(fmt, ROWS[:5]) and tile.with_suffix(".prj").read_bytes() == PRJ
    out = work / "worker"
    observed = invoke(probe, tile, out)
    assert observed == list(map(list, EDITED))
    assert (out/"protected.ply").read_bytes() == b"previous"
    assert (out/"protected.prj").read_bytes() == PRJ
    scene = out / "scene.ply"
    assert scene.read_bytes() == ply(fmt, EDITED)
    assert set(p.name for p in out.iterdir()) == {"protected.ply", "protected.prj", "scene.ply"}
    again = crop(app, scene, work/"second", "650000.625,4500000,-1,650005.625,4500002,4", 4, 4, 2, 3)
    assert again.read_bytes() == scene.read_bytes() and not again.with_suffix(".prj").exists()
    assert source.read_bytes() == original and side.read_bytes() == PRJ
    assert tile.read_bytes() == ply(fmt, ROWS[:5]) and tile.with_suffix(".prj").read_bytes() == PRJ
    assert not list(work.glob("cloud-crop-*"))
    return dict(ids=[r[4] for r in observed], rows=observed,
                sha256={k: sha256(p.read_bytes()).hexdigest() for k, p in
                        (("input", source), ("projection", side), ("crop", tile), ("scene", scene), ("recrop", again))})


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    exe, worker = (Path(s).resolve(strict=True) for s in sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix="gsw-cross-") as scratch:
        for encoding in ("ascii", "binary_little_endian", "binary_big_endian"):
            print(json.dumps({encoding: run(exe, worker, Path(scratch)/encoding, encoding)}, sort_keys=True), flush=True)
