"""Full-resolution PLY crop contract. Run with the native application path as argv[1]."""
from hashlib import sha256
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


BOUNDS = "650000.125,4500000,-3,650002.125,4500001,-2"
PROJECTION = b'LOCAL_CS["test",UNIT["metre",1]]\r\n'
TYPES = {"d": "double", "f": "float", "I": "uint", "H": "ushort", "B": "uchar"}


def fixture(encoding, axes, extra=None):
    # Rows 1 and 4 coincide. Row 2 is one double below the internal X plane.
    x = 650001.125
    columns = [
        (axes[0], "d", [-2.5]*6), (axes[1], "d", [x-1, x, math.nextafter(x, 0), x+1, x, x+2]),
        (axes[2], "d", [4500000.125]*6), ("Tag", "I", range(6)), ("tag", "I", range(10, 16)),
        ("RED", "H", [0, 65535, 1, 2, 3, 4]), ("g", "H", [0, 42, 4, 5, 6, 7]),
        ("diffuse_blue", "H", [0, 65534, 4, 5, 6, 7]), ("text_color_valid", "B", [1, 0, 0, 1, 0, 0]),
        ("intensity", "d", [0, 888, 999, 2.75, 12.5, 42]), ("intensity_valid", "B", [1, 0, 0, 1, 1, 1]),
        ("scale_0", "f", [0.25]*6),  # a lone survey scalar
    ]
    if extra:
        name, first = extra
        columns.insert(0 if first else len(columns), (name, "d", [-999]*6))
    header = ("ply\nformat " + encoding + " 1.0\ncomment preserve\nelement vertex 6\n"
              + "".join(f"property {TYPES[t]} {key}\n" for key, t, _ in columns)
              + "end_header\n").replace("\n", "\r\n").encode()
    rows = list(zip(*(values for _, _, values in columns)))
    if encoding == "ascii":
        data = [("  " + "\t".join(map(str, row)) + " \r\n").encode() for row in rows]
    else:
        layout = struct.Struct(("<" if "little" in encoding else ">") + "".join(t for _, t, _ in columns))
        data = [layout.pack(*row) for row in rows]
    return header, data


def verify(exe, root):
    root.mkdir()
    observations = {}
    mismatches = []

    def crop(key, encoding, axes, extra=None, *, accept=True, outside=False, target=None):
        src = root / (key + ".ply")
        dst = target or root / key
        header, rows = fixture(encoding, axes, extra)
        raw = header + b"".join(rows)
        src.write_bytes(raw)
        side = src.with_suffix(".prj")
        side.write_bytes(PROJECTION)
        before = {f.name: f.read_bytes() for f in dst.iterdir()} if dst.exists() else None
        args = ["--outside"] if outside else ["--grid", "2,1,1"]
        p = subprocess.run([str(exe), "--crop-point-cloud", str(src), str(dst), "--bounds", BOUNDS, *args],
                           capture_output=True, timeout=20)
        assert p.returncode in (0, 2) and not (p.stdout and p.stderr), (key, p.returncode, p.stderr)
        msg = json.loads(p.stdout if p.returncode == 0 else p.stderr)
        assert src.read_bytes() == raw and side.read_bytes() == PROJECTION
        assert not list(root.glob("cloud-crop-*"))
        actual = p.returncode == 0
        assert msg["ok"] is actual and bool(msg["error"]) != actual
        sample = {"exit": p.returncode, "source": sha256(raw).hexdigest()}
        observations[key] = sample
        if actual != accept:
            mismatches.append(key)
        if not actual:
            assert msg["result"] == {}
            if before is None:
                assert not dst.exists()
            else:
                assert {f.name: f.read_bytes() for f in dst.iterdir()} == before
            return
        assert before is None
        info = msg["result"]
        assert json.loads((dst / "crop.json").read_bytes()) == info
        assert info["sourceSha256"] == sample["source"] and info["sourceName"] == src.name
        assert info["sourcePoints"] == 6 and info["keptPoints"] == (1 if outside else 5)
        assert info["outside"] is outside and info["grid"] == ([1, 1, 1] if outside else [2, 1, 1])
        expected = [([5], 0, 1, [42, 42])] if outside else [([0, 2], 1, 1, [0, 0]), ([1, 3, 4], 1, 2, [2.75, 12.5])]
        assert len(info["tiles"]) == len(expected)
        for cell, (ids, colors, intensities, limits) in enumerate(expected):
            name = "crop.ply" if outside else f"tile_{cell}_0_0.ply"
            assert info["tiles"][cell] == dict(file=name, cell=cell, count=len(ids), validColorCount=colors,
                                                validIntensityCount=intensities, intensityRange=limits)
            tile = dst / name
            new_header = header.replace(b"element vertex 6", b"element vertex %d" % len(ids))
            assert tile.read_bytes() == new_header + b"".join(rows[i] for i in ids)
            assert tile.with_suffix(".prj").read_bytes() == PROJECTION
        assert len(list(dst.iterdir())) == 1 + 2*len(expected)
        sample["files"] = {f.name: sha256(f.read_bytes()).hexdigest() for f in dst.iterdir()}

    for axis, encoding, mixed in (("x", "ascii", "ZXy"), ("y", "binary_little_endian", "zXY"),
                                  ("z", "binary_big_endian", "ZXY")):
        crop(axis + "-normal", encoding, "zxy")
        crop(axis + "-mixed", encoding, mixed)
        for first in (True, False):
            crop(axis + ("-first" if first else "-last"), encoding, "zxy", (axis.upper(), first), accept=False)
    crop("missing", "ascii", "zxt", accept=False)
    crop("retry", "ascii", "zxy", target=root / "missing")
    crop("occupied", "ascii", "zxy", target=root / "missing", accept=False)
    crop("same", "ascii", "zxy", ("x", True), accept=False)
    crop("splat", "ascii", "zxy", ("rot_0", False), accept=False)
    crop("splat-case", "ascii", "zxy", ("ROT_0", False), accept=False)
    crop("splat-mixed", "binary_big_endian", "ZxY", ("RoT_0", False), accept=False)
    crop("outside", "binary_little_endian", "ZxY", outside=True)
    print(json.dumps({"cases": observations, "mismatches": mismatches}, sort_keys=True), flush=True)
    if mismatches:
        raise AssertionError(mismatches)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    with tempfile.TemporaryDirectory(prefix="ply-crop-") as work:
        verify(Path(sys.argv[1]).resolve(), Path(work) / "axes")
