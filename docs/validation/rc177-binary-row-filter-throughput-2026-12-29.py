"""Reproduce small CPU-only filter measurements with probes built from the paired sources."""
import hashlib
import json
import math
from pathlib import Path
import resource
import statistics
import struct
import subprocess
import sys
import tempfile

N = 262149
FIELDS = ("double X", "double y", "double z", "uint source_id", "float intensity",
          "uchar red", "uchar green", "uchar blue", "uchar text_color_valid",
          "uchar intensity_valid", "ushort custom_class", "uchar reserved")
PREVIOUS = b"previous-good"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def header(count, coarse=False, endian="<"):
    order = "little" if endian == "<" else "big"
    props = FIELDS[:5] + ("double payload",) if coarse else FIELDS
    return (f"ply\nformat binary_{order}_endian 1.0\ncomment units m\nelement vertex {count}\n"
            + "".join(f"property {prop}\n" for prop in props) + "end_header\n").encode()


def block(n, endian="<"):
    pack = struct.Struct(endian+"dddIfBBBBBHB")
    assert pack.size == 40
    data = bytearray(n * pack.size)
    for i in range(n):
        # Keep measured zero and black distinct from flagged non-measurements.
        good = int(i % 17 != 1)
        pack.pack_into(data, i*pack.size, 650000.+i/1024, -4200000.-(i % 123)/256, (i % 97)/128,
                       i, (i % 4096)/8 if good else math.nan, i % 256, i*3 % 256, i*7 % 256,
                       int(i % 13 != 4), good, i % 65536, 0)
    return data


def keep(i, n, mask):
    if mask == "sparse":
        return i % 251 == 0 or i in (4095, 4096, n-1)
    return i % 8 != 3


def expect(raw, n, mask, tail=b""):
    h, payload = raw.split(b"end_header\n", 1)
    result = bytearray()
    for i in range(n):
        if keep(i, n, mask):
            result.extend(payload[40*i:40*i+40])
    count = len(result)//40
    return h.replace(b"element vertex %d" % n, b"element vertex %d" % count) + b"end_header\n" + result + tail


def limits():
    for key, size in ((resource.RLIMIT_AS, 512 << 20), (resource.RLIMIT_FSIZE, 32 << 20),
                      (resource.RLIMIT_CPU, 12)):
        resource.setrlimit(key, (size, size))


def invoke(exe, source, n, mode, mask, expected, guard=False, retry=None):
    with tempfile.TemporaryDirectory(dir=source.parent) as scratch:
        p = subprocess.run([exe, mode, mask, str(n), source, scratch, "guard" if guard else "new"],
                           capture_output=True, preexec_fn=limits, timeout=20)
        assert p.returncode in (0, 2, 3), (mode, p.returncode, p.stderr[-500:])
        r = json.loads(p.stdout)
        r["exit"] = p.returncode
        cancel = mode in ("cancel", "late")
        assert p.returncode == (0 if expected is not None else 3 if cancel else 2), r
        assert r["ok"] == (expected is not None) and r["cancelled"] == cancel, r
        assert bool(r["error"]) == (p.returncode == 2), r
        wanted = expected if expected is not None else PREVIOUS if guard else None
        folder = Path(scratch)
        out = folder / "filtered.ply"
        assert list(folder.iterdir()) == ([out] if wanted is not None else [])
        if wanted is not None:
            assert out.read_bytes() == wanted, (mode, mask, out.stat().st_size, len(wanted))
        if retry is not None:
            assert not guard and cancel
            q = subprocess.run([exe, "export", mask, str(n), source, scratch, "new"], capture_output=True,
                               timeout=20, preexec_fn=limits)
            assert q.returncode == 0 and json.loads(q.stdout)["ok"] and out.read_bytes() == retry
            assert list(folder.iterdir()) == [out]
            r["retry"] = sha(retry)
        return r


def paired(i):
    return ("before", "after") if i % 2 == 0 else ("after", "before")


def overview(rows):
    return {k: statistics.median(r[k] for r in rows) for k in ("wallMs", "cpuMs", "peakKiB")}


def profile(root, exe, data):
    results = {"payloadSha256": sha(data)}
    for label, coarse in (("six", True), ("twelve", False)):
        raw = header(N, coarse) + data
        (root / (label + ".ply")).write_bytes(raw)
        results[label] = {"raw": sha(raw), "kept": expect(raw, N, "sparse"), "samples": []}
    for turn in range(3):
        for label in (("six", "twelve") if turn % 2 == 0 else ("twelve", "six")):
            source = root / (label + ".ply")
            r = results[label]
            r["samples"].append(invoke(exe, source, N, "filter", "sparse", r["kept"]))
            assert sha(source.read_bytes()) == r["raw"]
    for label in ("six", "twelve"):
        r = results[label]
        r["median"] = overview(r["samples"])
        r["out"] = sha(r.pop("kept"))
    return results


def signature(r):
    return {k: v for k, v in r.items() if k not in ("wallMs", "cpuMs", "peakKiB")}


def controls(root, probes):
    results = {}

    def pair(key, raw, n, mode, expected=None, mask="dense", guard=True):
        src = root / "tiny.ply"
        src.write_bytes(raw)
        a, b = (invoke(probe, src, n, mode, mask, expected, guard) for probe in probes.values())
        assert src.read_bytes() == raw
        assert signature(a) == signature(b), (key, a, b)
        results[key] = {"same": signature(a), "source": sha(raw),
                        "destination": sha(expected) if expected is not None else sha(PREVIOUS) if guard else None}

    data = block(12)
    raw = header(12) + data
    for mode in ("filter", "export"):
        def test(key, payload, n=12, expected=None, mask="dense", guard=True):
            pair(key + "_" + mode, payload, n, mode, expected, mask, guard)
        test("short_kept", header(10) + data[:399], 10)
        test("short_deleted", raw[:-1])  # Last row (index 11) is deleted, but must still be read.
        test("bad_type", raw.replace(b"double X", b"unrecognized X"))
        test("short_mask", raw, 11)
        test("long_mask", raw, 13)
        test("all_deleted", raw, mask="all")
        test("no_deletions", raw, expected=raw if mode == "export" else None, mask="none")
        test("short_no_target", raw[:-1], guard=False)
        for endian in ("<", ">"):
            values = block(12, endian)
            struct.pack_into(endian + "d", values, 40, math.nan)  # Kept verbatim in raw export.
            tail = b"\x00trailer\n"
            src = header(12, endian=endian) + values + tail
            test("le" if endian == "<" else "be", src, expected=expect(src, 12, "dense", tail))
        base = b"ply\nformat %s 1.0\nelement vertex 12\nproperty float x\nproperty float y\nproperty float z\n"
        for label, fmt, extra, rows in (
            ("list", b"binary_little_endian", b"property list uchar ushort samples\n",
             [struct.pack("<fffBHH", i, .5, -1., 2, i, 2*i) for i in range(12)]),
            ("ascii", b"ascii", b"", [f"{i}.00\t0.5  -1e0\r\n".encode() for i in range(12)])):
            h = base % fmt + extra + b"end_header\n"
            wanted = h.replace(b"vertex 12", b"vertex 10") + b"".join(row for i, row in enumerate(rows) if i % 8 != 3)
            test(label, h+b"".join(rows), expected=wanted)
        test("short_list", (base % b"binary_little_endian") + b"property list uchar ushort samples\nend_header\n"
             + struct.pack("<fffB", 0, 0, 0, 2))
        # 131 bytes do not divide the buffer or 4096-row progress interval.
        n = 8201
        h = (base % b"binary_little_endian").replace(b"vertex 12", b"vertex 8201")
        h += b"".join(b"property uchar p%d\n" % i for i in range(119)) + b"end_header\n"
        rows = [struct.pack("<fff", i, .5, -1) + bytes([i % 256])*119 for i in range(n)]
        kept = [row for i, row in enumerate(rows) if i % 8 != 3]
        test("wide", h+b"".join(rows), n, h.replace(b"8201", str(len(kept)).encode()) + b"".join(kept))
        test("late_short", (h + b"".join(rows))[:-1], n)
        # Entirely deleted middle block, surrounded by retained source rows.
        count = 256
        h = (base % b"binary_little_endian").replace(b"vertex 12", b"vertex 256")
        h += b"".join(b"property uchar a%d\n" % i for i in range(2164)) + b"end_header\n"
        rows = [struct.pack("<fff", i, .5, -1) + bytes([i])*2164 for i in range(count)]
        wanted = h.replace(b"vertex 256", b"vertex 3") + rows[0] + rows[251] + rows[255]
        test("empty_block", h + b"".join(rows), count, wanted, mask="sparse")
    return results


def compare(root, probes):
    checked = controls(root, probes)
    raw = header(N) + block(N)
    src = root / "fixture.ply"
    src.write_bytes(raw)
    digest = sha(raw)
    output = {"input": digest, "bytes": len(raw), "rows": N, "trials": {}, "cancel": {}}
    for mask in ("sparse", "dense"):
        expected = expect(raw, N, mask)
        for mode in ("filter", "export"):
            samples = {"before": [], "after": []}
            for i in range(4):
                for tag in paired(i):
                    v = invoke(probes[tag], src, N, mode, mask, expected)
                    assert sha(src.read_bytes()) == digest
                    samples[tag].append(v)
            first = signature(samples["before"][0])
            assert all(signature(v) == first for rows in samples.values() for v in rows)
            assert first["kept"] == sum(keep(i, N, mask) for i in range(N))
            if mode == "export":
                assert len(first["progress"]) == (N + 4095)//4096 + 1 and first["progress"][-1] == 99
            for rows in samples.values():
                for i, v in enumerate(rows):
                    rows[i] = {k: v[k] for k in ("wallMs", "cpuMs", "peakKiB")}
            output["trials"][mode+"_"+mask] = {
                "out": sha(expected), "same": first, "samples": samples,
                "median": {k: overview(v) for k, v in samples.items()}}
    for mode, guard in (("cancel", False), ("cancel", True), ("late", True)):
        a, b = (invoke(exe, src, N, mode, "dense", None, guard,
                       retry=expected if not guard else None) for exe in probes.values())
        assert signature(a) == signature(b) and sha(src.read_bytes()) == digest
        output["cancel"][mode + ("_guard" if guard else "_retry")] = signature(a)
    output["controls"] = checked
    return output


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    before = Path(sys.argv[1]).resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="fixed-row-") as tmp:
        root = Path(tmp)
        if len(sys.argv) == 2:
            result = profile(root, before, block(N))
        else:
            result = compare(root, {"before": before, "after": Path(sys.argv[2]).resolve(strict=True)})
        print(json.dumps(result, sort_keys=True))
