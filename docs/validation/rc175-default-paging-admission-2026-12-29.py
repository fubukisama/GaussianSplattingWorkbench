"""One fixed Linux fixture. Pass only a trusted RC175 probe and corresponding app."""
import hashlib
import json
import os
from pathlib import Path
import resource
import shutil
import struct
import subprocess
import sys
import tempfile
import time

N = 10_000_001
ROW = struct.Struct("<fffBBBBH")
CUT = 5_000_000


def restrict():
    for kind, limit in ((resource.RLIMIT_AS, 512 << 20),
                        (resource.RLIMIT_CPU, 90),
                        (resource.RLIMIT_FSIZE, 200 << 20)):
        soft, hard = resource.getrlimit(kind)
        value = limit if soft == resource.RLIM_INFINITY else min(limit, soft)
        resource.setrlimit(kind, (value, hard))


def header(count):
    return (f"ply\nformat binary_little_endian 1.0\ncomment unit m\nelement vertex {count}\n"
            "property float x\nproperty float y\nproperty float z\n"
            "property uchar red\nproperty uchar green\nproperty uchar blue\n"
            "property uchar gsw_point_intensity_code\nproperty ushort intensity\nend_header\n").encode()


def point(i):
    return ROW.pack(i/1024, (i%211-105)/16, (i%113-56)/8, i & 255, (i>>8) & 255,
                    i>>16, 1+i%255, i%65536)


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def create(path, ids):
    missing = struct.pack("<I", 0x7fc00000) + bytes(ROW.size-4)
    pos = 0
    with path.open("xb") as f:
        f.write(header(N))
        for start in range(0, N, 100_000):
            end = min(start+100_000, N)
            block = bytearray(missing * (end-start))
            while pos < len(ids) and ids[pos] < end:
                offset = (ids[pos]-start)*ROW.size
                block[offset:offset+ROW.size] = point(ids[pos])
                pos += 1
            f.write(block)
    assert pos == len(ids) and path.stat().st_size == len(header(N))+N*ROW.size


def run(probe, app, root):
    available = next(int(line.split()[1]) for line in Path("/proc/meminfo").read_text().splitlines()
                     if line.startswith("MemAvailable:"))
    if available < 1024**2 or shutil.disk_usage(root).free < 1 << 30:
        raise SystemExit("Insufficient runtime headroom")
    env = dict(os.environ, HOME=str(root), TMPDIR=str(root), XDG_CACHE_HOME=str(root),
               XDG_CONFIG_HOME=str(root), XDG_DATA_HOME=str(root))
    env.pop("GSW_FORCE_POINT_PAGING", None)
    ids = sorted(set(range(0, N, 251)) |
                 {b+d for b in range(0, N, 1_000_000) for d in (-1, 0, 1) if 0 <= b+d < N})
    kept = [i for i in ids if i <= CUT]
    assert (len(ids), len(kept), kept[-1]) == (39871, 19936, CUT)
    src, finite, target = root/"fixture.ply", root/"finite.ply", root/"crop"
    create(src, ids)
    sha = digest(src)
    report = dict(bytes=src.stat().st_size, sha256=sha, checks=[])
    print(f"created {report['bytes']} bytes, sha256 {sha}", file=sys.stderr, flush=True)

    def call(args, expected, timeout):
        t = time.monotonic()
        proc = subprocess.run(args, cwd=root, env=env, capture_output=True,
                              timeout=timeout, preexec_fn=restrict)
        elapsed = time.monotonic()-t
        assert proc.returncode == expected, (proc.returncode, proc.stderr[-600:])
        assert digest(src) == sha
        report["checks"].append(dict(exit=proc.returncode, wallMs=round(elapsed*1000, 1)))
        return json.loads(proc.stderr if expected else proc.stdout)

    report["paging"] = call([probe], 0, 120)
    assert finite.read_bytes() == header(len(ids))+b"".join(map(point, ids))
    report["finiteSha256"] = digest(finite)
    print(json.dumps(report["paging"]), file=sys.stderr, flush=True)
    bounds = ["--bounds", "0,-16,-16,4882.8125,16,16"]
    refused = call([app, "--crop-point-cloud", src, target, *bounds], 2, 30)
    assert not refused["ok"] and refused["error"] and not target.exists()
    report["sparseRefusal"] = refused["error"]
    result = call([app, "--crop-point-cloud", finite, target, *bounds], 0, 30)
    receipt = json.loads((target/"crop.json").read_bytes())
    assert result["ok"] and result["result"] == receipt
    assert receipt["sourceSha256"] == report["finiteSha256"] == digest(finite)
    assert (receipt["sourcePoints"], receipt["keptPoints"]) == (len(ids), len(kept))
    tile, = receipt["tiles"]
    assert tile["validIntensityCount"] == tile["validColorCount"] == tile["count"] == len(kept)
    assert tile["intensityRange"] == [0, max(i % 65536 for i in kept)]
    output = target/"crop.ply"
    assert output.read_bytes() == header(len(kept))+b"".join(map(point, kept))
    report.update(cropSha256=digest(output), crop=receipt,
                  finalFilesBytes=sum(p.stat().st_size for p in root.rglob("*") if p.is_file()))
    return report


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    t0 = time.monotonic()
    restrict()
    with tempfile.TemporaryDirectory(prefix="rc175-") as job:
        data = run(Path(sys.argv[1]).resolve(strict=True), Path(sys.argv[2]).resolve(strict=True), Path(job))
    assert not Path(job).exists()
    here = resource.getrusage(resource.RUSAGE_SELF)
    child = resource.getrusage(resource.RUSAGE_CHILDREN)
    data.update(cleaned=True, wallSeconds=round(time.monotonic()-t0, 3),
                cpuSeconds=round(here.ru_utime+here.ru_stime+child.ru_utime+child.ru_stime, 3),
                maxChildRssKiB=child.ru_maxrss, runnerRssKiB=here.ru_maxrss)
    print(json.dumps(data, indent=2))
