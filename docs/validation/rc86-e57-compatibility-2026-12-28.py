"""Verify the QtCore reader on synthetic E57 inputs only. Run at the repository root."""
import base64
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

KNOWN = "a9c8555d074b7d7d5fb95b3568b927de41f07d14eece74d9ea01c9adbe3916ae"
IDENTITY = [1, 0, 0, 0]
TURN = [math.sqrt(.5), 0, 0, math.sqrt(.5)]
WKT = 'LOCAL_CS["Synthetic",LOCAL_DATUM["Bench",0],UNIT["metre",1]]'
XYZ = ["double x", "double y", "double z"]
RGB = ["uchar red", "uchar green", "uchar blue", "double e57_color_red",
       "double e57_color_green", "double e57_color_blue", "uchar e57_color_valid"]
AMP = ["double intensity", "uchar e57_intensity_valid", "uchar gsw_e57_intensity_code"]


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read(exe, src, temp, stop=101, reject=False):
    original = digest(src.read_bytes())
    p = subprocess.run([exe, src, temp, str(stop)], check=True, capture_output=True)
    result = json.loads(p.stdout)
    ticks = result["ticks"]
    assert ticks and ticks[0] == 0 and ticks == sorted(ticks) and ticks[-1] <= 100
    dirs = list(Path(temp).iterdir())
    files = []
    if stop <= 100 or reject:
        assert not dirs and not result["staged"] and not result["layers"]
        assert result["cancelled"] == (stop <= 100) and bool(result["error"]) == reject
        if stop <= 100:
            assert ticks[-1] >= stop and all(pc < stop for pc in ticks[:-1])
    else:
        assert result["staged"] and ticks[-1] == 100 and not result["error"] and not result["cancelled"]
        assert len(dirs) == 1 and len(list(dirs[0].iterdir())) == len(result["layers"]) > 0
        for j, layer in enumerate(result["layers"], 1):
            assert layer["file"] == f"station-{j:05d}.ply"
            files.append((dirs[0] / layer["file"]).read_bytes())
    assert digest(src.read_bytes()) == original
    return result, files


def fields(layer, raw, src, index, name, counts, scale, intensity, limits, translation, rotation):
    meta = layer["meta"]
    total, kept, measured = counts
    assert meta["name"] == name and meta["index"] == index and meta["guid"] and meta["fileGuid"]
    assert meta["sourceFile"] == src.name and meta["schema"] == "gsw.e57_station/1"
    assert meta["pointFrame"] == "file" and meta["translationMetres"] == translation
    assert meta["poseProvided"] == (rotation is not None)
    assert all(abs(x-y) < 1e-14 for x, y in zip(meta["rotationWxyz"], rotation or IDENTITY, strict=True))
    assert meta["sourcePointCount"] == total and meta["pointCount"] == kept
    assert meta["hasRgb"] == bool(scale) and meta.get("rgbMaximum") == scale
    assert meta["hasIntensity"] == intensity and meta["validIntensityCount"] == measured
    assert meta["intensityRange"] == limits
    header, body = raw.split(b"end_header\n", 1)
    lines = header.decode("ascii").splitlines()
    assert lines[:3] == ["ply", "format binary_little_endian 1.0", "comment unit m"]
    prefix = "comment gsw_e57_station "
    assert lines[3].startswith(prefix)
    assert json.loads(base64.b64decode(lines[3][len(prefix):], validate=True)) == meta
    assert lines[4] == f"element vertex {kept}"
    expected = XYZ + (RGB if scale else []) + (AMP if intensity else [])
    assert lines[5:] == ["property " + name for name in expected]
    fmt = struct.Struct("<3d" + ("3B3dB" if scale else "") + ("dBB" if intensity else ""))
    assert len(body) == kept * fmt.size
    return fmt.iter_unpack(body)


def validate_known(src, result, files):
    # Independent pye57 grid, as generated in .github/qa/e57/make_fixture.py.
    assert len(files) == 2
    for k, (name, t, q, rgb) in enumerate([
        ("West", [650000.125, 4500000.25, 101.5], IDENTITY, (229, 43, 27)),
        ("東站", [650008.125, 4500001.25, 101.5], TURN, (32, 78, 229)),
    ]):
        pts = fields(result["layers"][k], files[k], src, k+1, name, (1617,1617,1617),
                     255, True, [12.125,36.125], t, q)
        for i, point in enumerate(pts):
            row, col = divmod(i, 49)
            x, y = 1+col/16, 2+row/16
            xyz = (t[0]-y, t[1]+x, 102) if k else (t[0]+x, t[1]+y, 102)
            level = (255*col+24)//48
            code = 1 + (254*level+127)//255
            assert point == (*xyz, *rgb, *rgb, 1, 12.125+col/2, 1, code)


def validate_three(src, result, files):
    assert len(files) == 3
    a, b, c = result["layers"]
    assert all(v["meta"]["coordinateMetadata"] == WKT for v in (a,b,c))
    pts = fields(a, files[0], src, 1, "測站 A", (6,4,2), 65535, True, [0,100], [0,0,0], None)
    assert list(pts) == [
        (0,0,0, 0,0,0, 0,0,0,1, 0,1,1),
        (650000.12500001,-4500000.2500001,1.00000000004, 160,160,160, 65535,444,333,0, 511,0,0),
        (-3.25,3,3, 0,128,255, 1,32768,65535,1, 37.125,1,96),
        (5,5,5, 255,1,0, 65535,257,0,1, 0,0,0),
    ]
    pts = fields(b, files[1], src, 2, "測站 A", (4,3,3), None, True, [0,100], [100.125,-20.5,3.25], TURN)
    # Quarter-turn around +Z after converting spherical radians to local XYZ.
    expected = [(100.125,-18.5,3.25, 100,1,255), (97.125,-20.5,3.25, 0,1,1),
                (100.125,-20.5+2*math.sqrt(3),5.25, 25.125,1,65)]
    for point, wanted in zip(pts, expected, strict=True):
        assert all(abs(x-y) < 1e-12 for x,y in zip(point[:3], wanted[:3]))
        assert point[3:] == wanted[3:]
    pts = fields(c, files[2], src, 3, "C", (2,2,0), None, False, [0,100], [0,0,4], IDENTITY)
    assert list(pts) == [(1.25,2.375,4), (-.5,-3.125,4.125)]


def validate_boundary(src, result, files):
    assert len(files) == 1
    pts = fields(result["layers"][0], files[0], src, 1, "Boundary", (32771,32770,32769),
                 None, True, [0,0], [0,0,0], None)
    for point, i in zip(pts, (k for k in range(32771) if k != 32767), strict=True):
        amp = (200,0,0) if i == 32768 else (0,1,128)
        assert point == ((i%1024)*.125, i//1024, -4.25, *amp)


def check(exe, root):
    official = root / "stations"
    official.mkdir()
    subprocess.run([exe, "fixtures", official], check=True)
    triple = official / "站点 3.e57"
    grid = official / "boundary.e57"
    last = official / "no-valid-last.e57"
    known = root / "測量.e57"
    fixture = Path("native/tests/e57/stations.e57.zlib.b64")
    blob = zlib.decompress(base64.b64decode(fixture.read_bytes()))
    assert digest(blob) == KNOWN and len(blob) == 69632
    known.write_bytes(blob)
    short = root / "incomplete.e57"
    short.write_bytes(blob[:-1024])
    originals = {s: digest(s.read_bytes()) for s in (known, triple, grid, last, short)}
    records, cancels, rejected = [], [], []
    for src, validate, stops in (
        (known, validate_known, [74]),
        (triple, validate_three, [0,24,49,50,90,99,100]),
        (grid, validate_boundary, [48,98]),
    ):
        with tempfile.TemporaryDirectory(dir=root) as temp:
            baseline = read(exe, src, temp)
            result, outputs = baseline
            validate(src, result, outputs)
            meta = [v["meta"] for v in result["layers"]]
            assert len({m["guid"] for m in meta}) == len(meta)
            assert len({m["fileGuid"] for m in meta}) == 1
            records.append(dict(source=src.name, progress=result["ticks"], qt=result["qt"],
                                stations=[dict(index=m["index"], name=m["name"], count=m["pointCount"],
                                               source_count=m["sourcePointCount"], valid_i=m["validIntensityCount"],
                                               sha256=digest(raw), bytes=len(raw))
                                          for m,raw in zip(meta, outputs, strict=True)]))
        for stop in stops:
            with tempfile.TemporaryDirectory(dir=root) as temp:
                r, _ = read(exe, src, temp, stop=stop)
                assert r["ticks"][-1] == stop
                assert read(exe, src, temp) == baseline
                cancels.append(dict(source=src.name, at=stop, empty=True, same_directory_retry=True))
        if src == triple:
            for invalid in (last, short):
                with tempfile.TemporaryDirectory(dir=root) as temp:
                    r, _ = read(exe, invalid, temp, reject=True)
                    if invalid == last:
                        assert "3" in r["error"]
                    assert read(exe, src, temp) == baseline
                    rejected.append(dict(source=invalid.name, empty=True, same_directory_retry=True,
                                         progress=r["ticks"]))
    assert all(digest(p.read_bytes()) == h for p,h in originals.items())
    return dict(inputs=[dict(name=p.name, before=h, after=digest(p.read_bytes()), bytes=p.stat().st_size)
                        for p,h in originals.items()], accepted=records, cancelled=cancels, rejected=rejected)


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        sys.exit("Use Python with assertions enabled and supply the compiled QtCore probe")
    with tempfile.TemporaryDirectory() as folder:
        print(json.dumps(check(str(Path(sys.argv[1]).resolve()), Path(folder)), ensure_ascii=False, indent=2))
