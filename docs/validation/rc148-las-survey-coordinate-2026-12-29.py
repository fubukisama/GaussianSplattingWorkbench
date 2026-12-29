"""RC148. Run only the paired headless probe on generated LAS 1.4 point format 8."""
from hashlib import sha256
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

if not __debug__:
    raise RuntimeError("Run with assertions enabled")
PROBE = Path(sys.argv[1]).resolve(strict=True)
WKT = (b'LOCAL_CS["Synthetic survey",LOCAL_DATUM["Local",10000],UNIT["metre",1],'
       b'AXIS["Easting",EAST],AXIS["Northing",NORTH],AXIS["Height",UP]]\0')
RECORD = struct.Struct("<iiiHBBBBhHd4H")
ROW = struct.Struct("<3dHBBBBH3B3HdH")
RGB = [(0, 0, 0), (65535, 65535, 65535), (128, 129, 257),
       (1, 2048, 32768), (65534, 256, 514), (4095, 65280, 255)]
INTENSITY = [0, 65535, 1, 222, 32768, 65400]
STEPS = (0.001, 0.0005, 0.00025)
PATCH = [(-1, 0, 0), (0, 0, 0), (1, 0, 0), (-2, 0, 0), (2, 0, 0), (7, -37, 10000)]
EDGE = (100000.0, -41000.125, 12.75)
# Dyadic step sizes give two analytically identical point sets with different
# signed integers, scales, offsets and file identities, without decimal drift.
SITE = (-41300.625, 127950.125, 24.0625)
COARSE = (2.**-10, 2.**-11, 2.**-12)
FINE = tuple(v / 2 for v in COARSE)
BASE = (1600000000, -1400000000, 1720000000)
RECENTERED = tuple(v - n * s for v, n, s in zip(SITE, BASE, FINE))
ALT_RAW = [tuple(2 * raw + n for raw, n in zip(point, BASE)) for point in PATCH]
CASES = {
    "site": (COARSE, SITE, PATCH, [0, 1, 2, 3, 4, 5]),
    "site_recoded": (FINE, RECENTERED, ALT_RAW, [0, 1, 2, 3, 4, 5]),
    "small": (STEPS, (0., 0., 0.), PATCH, [0, 1, 2, 3, 4, 5]),
    "below_first": (STEPS, EDGE, PATCH, [0, 1, 2, 3, 4, 5]),
    "at_first": (STEPS, EDGE, PATCH, [1, 0, 2, 3, 4, 5]),
    "above_first": (STEPS, EDGE, PATCH, [2, 1, 0, 3, 4, 5]),
    "negative_edge": (STEPS, (-100000., 32768.25, -9.75), PATCH, [1, 0, 2, 3, 4, 5]),
    "large_signed": ((0.0001, 0.0002, 0.00001), (308790.125, -415600.25, 11024.75),
                     [(x - 1850000000, y + 1740000000, z - 1100000000)
                      for x, y, z in PATCH], [0, 1, 2, 3, 4, 5]),
}


def digest(b):
    return sha256(b).hexdigest()


def unpack(fmt, data, at):
    return struct.unpack_from("<" + fmt, data, at)


def vlr(owner, number, description, payload):
    return struct.pack("<H16sHH32s", 0, owner, number, len(payload), description) + payload


def make_las(case, extra=False):
    scale, offset, raw, order = case
    vlrs = vlr(b"LASF_Projection", 2112, b"OGC Coordinate System WKT", WKT)
    if extra:
        # Legitimate unsigned-byte Extra Bytes description. Explicitly outside product scope.
        descriptor = struct.pack("<HBB32s", 0, 1, 0, b"Example") + bytes(156)
        vlrs += vlr(b"LASF_Spec", 4, b"Extra Bytes Record", descriptor)
    h = bytearray(375)
    struct.pack_into("<4sHH", h, 0, b"LASF", 0, 17)  # adjusted GPS time and WKT
    struct.pack_into("<BB32s32sHH", h, 24, 1, 4, b"OTHER", b"RC148 synthetic", 1, 2026)
    struct.pack_into("<HIIBH", h, 94, 375, 375 + len(vlrs), 1 + extra, 8, RECORD.size + extra)
    bounds = []
    for k in range(3):
        axis = [point[k] * scale[k] + offset[k] for point in raw]
        bounds.extend([max(axis), min(axis)])
    struct.pack_into("<12d", h, 131, *scale, *offset, *bounds)
    struct.pack_into("<QQ", h, 247, len(order), len(order))
    records = bytearray()
    for i in order:
        records += RECORD.pack(*raw[i], INTENSITY[i], 0x11, ((i % 4) << 4) | (i % 2),
                               [2, 205, 0, 6, 1, 9][i], 200 + i, -1200 + i, 13 + i,
                               432100000.25 + i / 8, *RGB[i], [0, 65535, 5, 11, 13, 60000][i])
        if extra:
            records.append(i)
    return bytes(h + vlrs + records)


def check_header(data, compressed):
    assert data[:4] == b"LASF" and data[24:26] == b"\1\4" and unpack("H", data, 6) == (17,)
    start, off, count, fmt, size = unpack("HIIBH", data, 94)
    assert (start, count, fmt, size) == (375, 1 + compressed, 8 + 128 * compressed, 38)
    assert data[107:131] == bytes(24) and unpack("16Q", data, 247) == (6, 6) + (0,) * 14
    payloads = {}
    for _ in range(count):
        reserved, name, tag, length, _label = unpack("H16sHH32s", data, start)
        assert reserved == 0
        start += 54
        payloads[name.rstrip(b"\0"), tag] = data[start:start+length]
        start += length
    assert start == off and payloads[b"LASF_Projection", 2112] == WKT
    if compressed:
        assert payloads[b"laszip encoded", 22204] and off < len(data)
    else:
        assert len(data) == off + size * 6
    return off


def run(action, src, dest, code=0):
    proc = subprocess.run([str(PROBE), action, str(src), str(dest)], capture_output=True, timeout=30)
    if proc.returncode != code:
        raise RuntimeError((action, src.name, proc.returncode, proc.stdout[:400], proc.stderr[:400]))
    return json.loads(proc.stdout)


def f32(x):
    return unpack("f", struct.pack("<f", x), 0)[0]


def measure(root, key, case):
    las = root / (key + ".las")
    laz = las.with_suffix(".laz")
    original = make_las(case)
    las.write_bytes(original)
    offset = check_header(original, False)
    records = list(RECORD.iter_unpack(original[offset:]))
    scales, offsets = unpack("3d", original, 131), unpack("3d", original, 155)
    xyz = [tuple(rec[k] * scales[k] + offsets[k] for k in range(3)) for rec in records]
    assert len(set(xyz)) == 6
    lo, hi = [min(col) for col in zip(*xyz)], [max(col) for col in zip(*xyz)]
    assert unpack("6d", original, 179) == tuple(n for pair in zip(hi, lo) for n in pair)
    shift = max(map(abs, xyz[0])) >= 100000.
    delta = [-v for v in xyz[0]] if shift else [0., 0., 0.]
    expected = b""
    for point, record in zip(xyz, records):
        intensity, returns, _, cls, _, _, source, gps, r, g, b, nir = record[3:]
        # Integer half-up reference for the two display mappings.
        code = 1 + (intensity * 254 + 32767) // 65535
        rgb8 = [(value + 128) // 257 for value in (r, g, b)]
        expected += ROW.pack(*point, intensity, code, cls, returns & 15, returns >> 4, source,
                             *rgb8, r, g, b, gps, nir)
    version = run("pack", las, laz)["laszip"]
    assert version[:3] == [3, 5, 0]
    summary = {"laszip": version, "records_sha256": digest(original[offset:]),
               "unordered_records_sha256": digest(b"".join(sorted(RECORD.pack(*r) for r in records))),
               "display_shift": shift, "files": {}}
    previous = None
    for src in (las, laz):
        encoded = src.read_bytes()
        before = src.stat().st_mtime_ns
        zipped = src == laz
        check_header(encoded, zipped)
        assert encoded[131:227] == original[131:227]
        out = root / (src.name + ".results")
        guards = key == "large_signed"
        res = run("guards" if guards else "inspect", src, out)
        assert res["guards"] == guards
        assert src.read_bytes() == encoded and src.stat().st_mtime_ns == before
        assert (out / "source.lasblob").read_bytes() == encoded
        if guards:
            assert (out / "protected.las").read_bytes() == b"previous synthetic result"
        work = (out / "work.ply").read_bytes()
        header, body = work.split(b"end_header\n", 1)
        assert header.startswith(b"ply\nformat binary_little_endian 1.0\ncomment crs: " + WKT[:-1] + b"\n")
        assert b"element vertex 6\nproperty double x\nproperty double y\nproperty double z\n" in header
        assert body == expected and len(body) == 6 * 51
        if previous is not None:
            assert previous == work
        previous = work
        m = res["metadata"]
        assert m["schema"] == "gsw.las_points/1" and m["compressed"] == zipped
        assert m["pointCount"] == m["validIntensityCount"] == 6 and m["pointFormat"] == 8
        assert m["hasIntensity"] and m["hasRgb"] and m["intensityRange"] == [0, 65535]
        assert m["scale"] == list(scales) and m["offset"] == list(offsets)
        assert m["crs"].encode() + b"\0" == WKT and m["crsEncoding"] == "WKT"
        assert m["sourceSha256"] == digest(encoded) and m["workingSha256"] == digest(work)
        assert res["usesDouble"] and res["scale"] == 1 and not res["unitDeclared"]
        assert res["autoShift"] == shift and res["shift"] == delta
        assert res["min"] == lo and res["max"] == hi
        assert len(res["points"]) == 6
        errors, positions = [], set()
        for mapped, values in zip(res["points"], xyz):
            local = tuple(f32(value + move) for value, move in zip(values, delta))
            back = [v - move for v, move in zip(local, delta)]
            assert mapped[:3] == list(local) and mapped[3] == back
            errors.extend(abs(x - y) for x, y in zip(values, back))
            positions.add(local)
        restored = (out / "back.las").read_bytes()
        start = check_header(restored, False)
        assert restored[131:227] == original[131:227] and restored[start:] == original[offset:]
        summary["files"][src.suffix[1:]] = {"source_sha256": digest(encoded), "bytes": len(encoded),
                                            "back_las_sha256": digest(restored), "work_sha256": digest(work)}
        stats = [len(positions), max(errors)]
        if "local_unique" in summary:
            assert stats == [summary["local_unique"], summary["max_abs_back_error"]]
        summary["local_unique"], summary["max_abs_back_error"] = stats
    assert las.read_bytes() == original
    return summary


def main():
    with tempfile.TemporaryDirectory(prefix="rc148 測量 ") as tmp:
        root = Path(tmp).resolve(strict=True)
        data = {k: measure(root, k, v) for k, v in CASES.items()}
        edge = [data[k] for k in ("below_first", "at_first", "above_first")]
        assert len({r["unordered_records_sha256"] for r in edge}) == 1
        assert [r["local_unique"] for r in edge] == [2, 6, 6]
        site_files = [root / (k + "." + ext) for k in ("site", "site_recoded") for ext in ("las", "laz")]
        assert len({p.read_bytes() for p in site_files}) == 4
        assert len({(root / (p.name + ".results") / "work.ply").read_bytes() for p in site_files}) == 1
        assert data["site"]["records_sha256"] != data["site_recoded"]["records_sha256"]
        invalid = {}
        for suffix in ("las", "laz"):
            raw = (root / ("large_signed." + suffix)).read_bytes()
            invalid["short." + suffix] = raw[:-1]
            invalid["zero_step." + suffix] = raw[:131] + bytes(8) + raw[139:]
        invalid["extra.las"] = make_las(CASES["small"], True)
        for name, content in invalid.items():
            source, target = root / name, root / (name + ".refused")
            source.write_bytes(content)
            entries = set(root.iterdir())
            failure = run("inspect", source, target, 2)
            assert failure["refused"]
            # This probe does not embed the translator resources.
            assert ("未支持的扩展数据" if name == "extra.las" else "点记录或坐标无效") in failure["message"]
            assert source.read_bytes() == content and not target.exists() and set(root.iterdir()) == entries
        assert not any(f.name.startswith(("las-points-", ".gsw-las-job-", "result-", "pack-"))
                       for f in root.rglob("*"))
        print(json.dumps({"cases": data, "rejected": sorted(invalid), "guards": ["large_signed.las",
                          "large_signed.laz"], "measurement": "max absolute axis difference after local float32 inverse, source units"},
                         indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
