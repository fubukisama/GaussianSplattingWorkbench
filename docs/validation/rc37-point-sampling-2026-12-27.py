"""Small legal scalar PLY controls. Pass --buckets PROBE or --cli SOURCE_CROP_FILES."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile

FORMATS = {"ascii": None, "binary_little_endian": "<", "binary_big_endian": ">"}
# Fixed membership by source row ID, including coincident rows 3 and 4.
GRID = {0: [1, 5], 1: [3, 4, 6], 2: [7], 4: [8], 7: [0, 2]}
OUTSIDE = [9, 10]


def fixture(fmt, unit, order, channels, flag):
    k = 1 if unit == "m" else 100
    points = [(k, k, k), (0, 0, 0), (2*k, 2*k, 2*k), (k, 0, 0), (k, 0, 0),
              (math.nextafter(k, 0), 0, 0), (math.nextafter(k, math.inf), 0, 0),
              (0, k, 0), (0, 0, k), (-k, 0, 0), (2*k, 2*k, 3*k)]
    fields = ["uint original_id", "double z", "ushort intensity", "double x",
              "uchar intensity_valid", "double y", "float confidence"]
    fields.extend("uchar " + name for name in channels.split())
    if flag:
        fields.append("uchar " + flag)
    header = (f"ply\nformat {fmt} 1.0\ncomment unit {unit}\nelement vertex 11\n"
              + "".join("property " + name + "\n" for name in fields) + "end_header\n").encode()
    rows = {}
    for i in order:
        x, y, z = points[i]
        values = [i, z, 100*i, x, int(i not in (4, 7, 10)), y, .25]
        values.extend(10*i + j for j, _ in enumerate(channels.split()))
        if flag:
            values.append(int(i not in (1, 4, 8)))
        if fmt == "ascii":
            rows[i] = ("  ".join(map(str, values)) + "\n").encode()
        else:
            rows[i] = struct.pack(FORMATS[fmt] + "IdHdBdf" + "B"*(len(values)-7), *values)
    return header, rows


def read_buckets(stdout):
    first, *buckets = stdout.splitlines()
    total, kept, digest = first.split()
    result = {"sourcePoints": int(total), "keptPoints": int(kept), "sourceSha256": digest,
              "tiles": []}
    for row in buckets:
        key, n, color, intensity, lo, hi, name = row.split()
        tile = {"cell": int(key), "count": int(n), "validColorCount": int(color),
                "validIntensityCount": int(intensity), "file": name}
        if int(intensity):
            tile["intensityRange"] = [float(lo), float(hi)]
        result["tiles"].append(tile)
    return result


def run(args, fmt, unit, order, channels, flag, rgb, mode, errors):
    header, rows = fixture(fmt, unit, order, channels, flag)
    source = header + b"".join(rows.values())
    expected = GRID if mode == "grid" else {0: OUTSIDE if mode == "outside" else list(range(9))}
    with tempfile.TemporaryDirectory() as d:
        root = Path(d).resolve()
        src, dst = root/"測点-点云.ply", root/"分块"
        src.write_bytes(source)
        if args.buckets:
            proc = subprocess.run([args.buckets, src, dst, unit, mode], check=True,
                                  stdout=subprocess.PIPE, text=True, timeout=10)
            result = read_buckets(proc.stdout)
        else:
            high = "2,2,2" if unit == "m" else "200,200,200"
            grid = "2,2,2" if mode == "grid" else "1,1,1"
            cmd = [args.cli, "--crop-point-cloud", src, dst, "--bounds", "0,0,0," + high,
                   "--grid", grid]
            if mode == "outside":
                cmd.append("--outside")
            proc = subprocess.run(cmd, check=True, stdout=subprocess.PIPE, timeout=15)
            result = json.loads((dst/"crop.json").read_bytes())
            assert json.loads(proc.stdout)["result"] == result
            assert result["grid"] == list(map(int, grid.split(",")))
            assert result["outside"] == (mode == "outside")
        assert src.read_bytes() == source
        assert result["sourceSha256"] == hashlib.sha256(source).hexdigest()
        assert result["sourcePoints"] == 11 and result["keptPoints"] == sum(map(len, expected.values()))
        assert sorted(t["cell"] for t in result["tiles"]) == sorted(expected)
        assert sorted(p.name for p in dst.glob("*.ply")) == sorted(t["file"] for t in result["tiles"])
        for t in result["tiles"]:
            cell = t["cell"]
            name = f"tile_{cell%2}_{cell//2%2}_{cell//4}.ply" if mode == "grid" else "crop.ply"
            ids = [i for i in order if i in expected[cell]]
            assert t["file"] == name and t["count"] == len(ids)
            out = header.replace(b"vertex 11", f"vertex {len(ids)}".encode())
            assert (dst/name).read_bytes() == out + b"".join(rows[i] for i in ids)
            vals = [100*i for i in ids if i not in (4, 7, 10)]
            assert t["validIntensityCount"] == len(vals)
            if vals:
                assert t["intensityRange"] == [min(vals), max(vals)]
            else:
                assert "intensityRange" not in t
            colors = sum(rgb and (not flag or i not in (1, 4, 8)) for i in ids)
            if t["validColorCount"] != colors:
                errors.append([fmt, channels, flag, mode, cell, t["validColorCount"], colors])
        return result, {p.name: p.read_bytes() for p in dst.glob("*.ply")}


def main():
    if not __debug__:
        raise SystemExit("Run without -O so every check is enabled")
    ap = argparse.ArgumentParser()
    choice = ap.add_mutually_exclusive_group(required=True)
    choice.add_argument("--buckets", type=Path)
    choice.add_argument("--cli", type=Path)
    args = ap.parse_args()
    failures = []
    checks = tiles = rows = repeated = 0
    direct = list(range(11))
    for fmt in FORMATS:
        for unit in ("m", "cm"):
            for order in (direct, direct[::-1]):
                original = None
                for mode in ("grid", "inside", "outside", "grid"):
                    data = run(args, fmt, unit, order, "blue red green", "text_color_valid",
                               True, mode, failures)
                    checks += 1
                    tiles += len(data[0]["tiles"])
                    rows += data[0]["keptPoints"]
                    if mode == "grid":
                        if original is not None:
                            assert original == data
                            repeated += 1
                        original = data
        for channels, rgb in (("red", False), ("red green", False), ("green blue", False),
                              ("r", False), ("diffuse_red diffuse_blue", False),
                              ("Red Green Blue", True), ("r g b", True),
                              ("diffuse_red diffuse_green diffuse_blue", True),
                              ("R green diffuse_blue", True), ("red r diffuse_red", False)):
            data = run(args, fmt, "m", direct, channels, "", rgb, "inside", failures)
            checks += 1
            tiles += len(data[0]["tiles"])
            rows += data[0]["keptPoints"]
    print(json.dumps(dict(entry="buckets" if args.buckets else "cli", checks=checks, tiles=tiles,
                          outputRows=rows, identicalRepeats=repeated, colorMismatches=failures)))
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
