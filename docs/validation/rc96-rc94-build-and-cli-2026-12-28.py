"""RC96, Linux little-endian CPU, synthetic independent PLYs only.

Run with Python 3.11+ and the trusted RC94 CMake executable. Give a NEW
directory. All original versions, receipts and cache files remain there.
"""
from hashlib import sha256
import json
import os
from pathlib import Path
import struct
import subprocess
import sys


def check(ok, note):
    if not ok:
        raise RuntimeError(note)


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def cloud(binary, rows):
    fmt = "binary_little_endian" if binary else "ascii"
    header = f"""ply
format {fmt} 1.0
comment unit m
element vertex 2
property double x
property double y
property double z
property uchar red
property uchar green
property uchar blue
property uchar gsw_point_intensity_code
end_header
""".encode("ascii")
    if binary:
        return header + b"".join(struct.pack("<ddd4B", *row) for row in rows)
    return header + b"".join((" ".join(map(str, row)) + "\n").encode("ascii") for row in rows)


def verify(exe, root, binary):
    root.mkdir()
    path = root / "計測 替换.PLY"
    directory = root / ".gsw-cache"
    marker = root / "停止.flag"
    first = [(1, 0, 0, 255, 0, 0, 0), (2, 0, 0, 0, 0, 0, 1)]
    # Same XYZ, size, time, point count and bounds. Only two attributes differ.
    second = [(1, 0, 0, 0, 0, 0, 1), (2, 0, 0, 0, 0, 255, 0)]
    a, b = cloud(binary, first), cloud(binary, second)
    check(a != b and len(a) == len(b), "fixture length")
    stamp = 1_700_000_000_000_000_000
    calls = []

    def write(data):
        with path.open("xb") as f:
            f.write(data)
        os.utime(path, ns=(stamp, stamp))
        check(path.stat().st_mtime_ns == stamp, "timestamp")

    def invoke(code, status, *args):
        before = digest(path)
        proc = subprocess.run([exe, "--rebuild-point-cache", path, *args],
                              cwd=root, capture_output=True, timeout=45)
        check(proc.returncode == code, f"{status} exit {proc.returncode}")
        receipt = json.loads(proc.stdout)
        check(receipt["status"] == status and digest(path) == before, "receipt or source changed")
        calls.append([code, status])
        return receipt

    def published(reply, rows):
        index, = directory.glob("*.json")
        meta = json.loads(index.read_bytes())
        check(meta["formatVersion"] == 3 and "deletionDigest" not in meta, "wrong index")
        check(Path(meta["sourcePath"]) == Path(reply["source"]) == path, "source path")
        check(meta["sourceModifiedMilliseconds"] == stamp // 1_000_000, "source time")
        check(meta["sourceSize"] == len(a) and meta["fullPointCount"] == reply["points"] == 2, "size")
        frame = meta["coordinates"]
        check(frame == reply["coordinates"] and frame["unit"] == "metres" and
              frame["unitDeclared"] and frame["sourceUsesFloat64"], "frame")
        check(frame["globalMinimum"] == [1, 0, 0] and frame["globalMaximum"] == [2, 0, 0],
              "coordinates")
        data = directory / meta["dataFile"]
        check(data.parent == directory and data.is_file(), "expected cache file")
        raw = data.read_bytes()
        leaves = []
        for node in meta["nodes"]:
            if not node.get("children"):
                start, count = node["dataOffset"], node["pointCount"]
                check(0 <= start <= start + 16 * count <= len(raw), "leaf range")
                leaves.extend(struct.iter_unpack("<fff4B", raw[start:start + 16 * count]))
        check(sorted(leaves) == rows, "leaf coordinates, RGB or display intensity code")
        return index, data, digest(data)

    def snapshot():
        return {p.name: digest(p) if p.is_file() else None for p in directory.iterdir()}

    write(a)
    original = invoke(0, "rebuilt")
    idx, payload, old_sha = published(original, first)
    before = snapshot()
    prior = root / "first.ply"
    path.rename(prior)
    write(b)
    marker.touch(exist_ok=False)
    invoke(3, "cancelled", "--cancel-file", marker)
    check(snapshot() == before and marker.is_file(), "cancel must keep old cache")
    saved = root / "second.ply"
    path.rename(saved)
    write(b[:-10])
    invoke(1, "failed")
    check(snapshot() == before, "incomplete read changed cache")
    path.rename(root / "short.ply")
    saved.rename(path)
    final = invoke(0, "rebuilt", "--cancel-file", root / "retry.flag")
    new_index, new_payload, new_sha = published(final, second)
    check(original == final, "expected same public bounds and counts")
    check(idx == new_index and payload != new_payload and old_sha != new_sha, "stale data")
    check(digest(payload) == old_sha and prior.read_bytes() == a and path.read_bytes() == b,
          "originals or previous payload")
    check(marker.is_file() and not any(directory.glob("*-build-*")), "signal or staging")
    return dict(length=len(a), mtime_ms=stamp // 1_000_000, calls=calls, identical_receipts=True,
                original_sha256=digest(prior), replacement_sha256=digest(path),
                old_cache_sha256=old_sha, new_cache_sha256=new_sha,
                original_vertices=first, refreshed_vertices=second, preserved=True)


def main():
    if len(sys.argv) != 3 or sys.byteorder != "little":
        raise SystemExit("Use Python on little-endian Linux: script.py TRUSTED_WORKBENCH NEW_DIR")
    exe = Path(sys.argv[1]).resolve(strict=True)
    root = Path(sys.argv[2]).resolve()
    root.mkdir()
    initial = digest(exe)
    results = {fmt: verify(exe, root / fmt, fmt == "binary") for fmt in ("ascii", "binary")}
    check(digest(exe) == initial, "executable changed")
    check(results["ascii"]["new_cache_sha256"] == results["binary"]["new_cache_sha256"],
          "equivalent ASCII and binary payloads")
    print(json.dumps(dict(executable_sha256=initial, cases=results), indent=2))


if __name__ == "__main__":
    main()
