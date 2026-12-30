"""Linux CPU only. Two trusted probes, one bounded synthetic RC175 source, no cache load."""
from hashlib import sha256
import json
import os
from pathlib import Path
import resource
import runpy
import shutil
import sys
import tempfile
import time


FIXTURE = Path(__file__).with_name("rc175-default-paging-admission-2026-12-29.py")
GENERATOR = "3a9a50b386421235d96ee3c5ce38786de88dae9747ac37123648952b062483c2"
SOURCE = "451d76a61dd36711bcc05889f15338b251ae338e2948e11569dde2adf381e074"
FILTERED = "c4af1d85bbfa1dcbcec4d3f4d389f474df0b911c21887536ac16c598aab96e0b"


def limit(kind, value):
    soft, hard = resource.getrlimit(kind)
    if soft != resource.RLIM_INFINITY:
        value = min(value, soft)
    resource.setrlimit(kind, (value, hard))


def cpu():
    return sum(r.ru_utime + r.ru_stime for r in
               (resource.getrusage(resource.RUSAGE_SELF), resource.getrusage(resource.RUSAGE_CHILDREN)))


def mask_hash(size, ids):
    bits = bytearray(b"\xff" * ((size + 7)//8))
    if size % 8:
        bits[-1] = (1 << (size % 8)) - 1
    for i in ids:
        bits[i//8] &= ~(1 << (i % 8))
    return sha256(bits).hexdigest()


def compare(probes, root):
    import subprocess
    if sha256(FIXTURE.read_bytes()).hexdigest() != GENERATOR:
        raise SystemExit("Wrong RC175 generator")
    data = runpy.run_path(str(FIXTURE))
    header, point, digest, n = (data[k] for k in ("header", "point", "digest", "N"))
    width = data["ROW"].size
    assert n == 10_000_001 and width == 18
    avail = next(int(s.split()[1]) for s in Path("/proc/meminfo").read_text().splitlines()
                 if s.startswith("MemAvailable:"))
    if avail < 1024**2 or shutil.disk_usage(root).free < 1 << 30:
        raise SystemExit("Need at least 1 GiB RAM and 1 GiB free storage")
    env = dict(os.environ, HOME=str(root), TMPDIR=str(root), XDG_CONFIG_HOME=str(root),
               XDG_DATA_HOME=str(root), XDG_CACHE_HOME=str(root))
    ids = sorted(set(range(0, n, 251)) |
                 {i+d for i in range(0, n, 1_000_000) for d in (-1, 0, 1) if 0 <= i+d < n})
    assert len(ids) == 39871 and ids[0] == 0 and ids[-1] == n-1
    expected = header(len(ids)) + b"".join(map(point, ids))
    assert sha256(expected).hexdigest() == FILTERED
    old = header(1) + point(0)
    out, tiny, src = (root / s for s in ("output.ply", "prefix.ply", "fixture.ply"))
    mask = mask_hash(n, ids)
    report = {"rows": n, "kept": len(ids), "maskSha256": mask, "filteredBytes": len(expected),
              "filteredSha256": FILTERED, "protectedSha256": sha256(old).hexdigest(),
              "checks": [], "runs": [], "cancel": [], "peakFilesBytes": 0}

    def invoke(tag, mode, policy, kept, wanted, retry=False):
        if cpu() >= 60 or time.monotonic() - start >= 110:
            raise SystemExit("Stop before starting another probe")
        if not retry:
            out.write_bytes(old)
        assert out.read_bytes() == old
        big = policy == "finite"
        source, count = (src, n) if big else (tiny, 4097)
        before = SOURCE if big else digest(source)
        size = source.stat().st_size
        entries = set(root.iterdir())
        child = subprocess.run([probes[tag], mode, policy], cwd=root, env=env,
                               preexec_fn=lambda: limit(resource.RLIMIT_CPU, 25),
                               capture_output=True, timeout=35)
        code = 0 if wanted is not None else 3 if mode == "cancel" else 2
        assert child.returncode == code, (tag, mode, policy, child.returncode, child.stderr[-300:], child.stdout[:200])
        r = json.loads(child.stdout)
        assert r["ok"] == (code == 0) and r["cancelled"] == (code == 3)
        assert bool(r["error"]) == (code == 2) and r["keptBits"] == len(kept)
        assert r["maskSha256"] == (mask if big else mask_hash(count, kept))
        assert set(root.iterdir()) == entries and digest(source) == before
        assert out.read_bytes() == (wanted if wanted is not None else old)
        report["peakFilesBytes"] = max(report["peakFilesBytes"], sum(p.stat().st_size for p in entries))
        ticks = r.pop("ticks")
        predicted = []
        if mode != "filter" and kept:
            predicted = [int((len(header(count)) + i*width) * 99.0 / size) for i in range(0, count, 4096)]
            if code == 3:
                predicted = predicted[:245]
            elif code == 0:
                predicted.append(99)
        assert ticks == predicted, (tag, mode, len(ticks), ticks[-5:], predicted[-5:])
        r.update(version=tag, mode=mode, mask=policy, exit=code, callbacks=len(ticks),
                 last=ticks[-1] if ticks else None, ticksSha256=sha256(bytes(ticks)).hexdigest(),
                 sourceSha256=before, outputSha256=digest(out))
        if big:
            print(tag, mode, code, r["wallMs"], r["cpuMs"], r["peakKiB"], flush=True, file=sys.stderr)
        return r

    # One 4097-row prefix. The last row is a NaN placeholder. Check both sides of a 4096-row split.
    valid = set(ids)
    missing = b"\x00\x00\xc0\x7f" + bytes(14)
    rows = [point(i) if i in valid else missing for i in range(4097)]
    assert rows[-2] == rows[-1] == missing
    prefix = header(4097) + b"".join(rows)
    for label, kept, truncated in (("keep-last", [4096], False), ("drop-last", [0, 4095], False),
                                    ("drop-last", [0, 4095], True), ("drop-all", [], False)):
        tiny.write_bytes(prefix[:-1] if truncated else prefix)
        wanted = None if truncated or not kept else header(len(kept)) + b"".join(rows[i] for i in kept)
        for mode in ("filter", "export"):
            pair = [invoke(tag, mode, label, kept, wanted) for tag in probes]
            def status(r):
                return {k: v for k, v in r.items() if k not in ("version", "wallMs", "cpuMs", "peakKiB")}
            assert status(pair[0]) == status(pair[1])
            report["checks"].append(dict(truncated=truncated, both=status(pair[0])))
    print("8 boundary pairs matched", flush=True, file=sys.stderr)

    data["create"](src, ids)
    assert src.stat().st_size == 180000281 and digest(src) == SOURCE
    with src.open("rb") as f:
        assert f.read(len(header(n))) == header(n)
        assert f.read(4097*width) == prefix[len(header(4097)):]
    report.update(sourceSha256=SOURCE, sourceBytes=src.stat().st_size)
    print("RC175 SHA matched", SOURCE, flush=True, file=sys.stderr)
    for iteration in (1, 2):
        for mode in ("filter", "export"):
            order = ("RC176", "RC177") if (iteration == 1) == (mode == "filter") else ("RC177", "RC176")
            for tag in order:
                retry = mode == "export" and iteration == 1
                if retry:
                    report["cancel"].append(invoke(tag, "cancel", "finite", ids, None))
                r = invoke(tag, mode, "finite", ids, expected, retry)
                report["runs"].append(dict(round=iteration, samePathRetry=retry, **r))
    assert digest(src) == SOURCE and {f.name for f in root.iterdir()} == {"fixture.ply", "prefix.ply", "output.ply"}
    assert len({r["ticksSha256"] for r in report["runs"] if r["mode"] == "export"}) == 1
    assert len({r["ticksSha256"] for r in report["cancel"]}) == 1
    return report


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 3:
        raise SystemExit("Pass RC176_PROBE RC177_PROBE without -O")
    start = time.monotonic()
    limit(resource.RLIMIT_AS, 512 << 20)
    limit(resource.RLIMIT_FSIZE, 200 << 20)
    limit(resource.RLIMIT_CPU, 45)
    apps = {k: Path(v).resolve(strict=True) for k, v in zip(("RC176", "RC177"), sys.argv[1:])}
    assert apps["RC176"] != apps["RC177"]
    with tempfile.TemporaryDirectory(prefix="rc178-") as work:
        result = compare(apps, Path(work))
    assert not Path(work).exists()
    result.update(cleaned=True, totalCpuSeconds=cpu(), elapsedSeconds=time.monotonic()-start,
                  runnerRssKiB=resource.getrusage(resource.RUSAGE_SELF).ru_maxrss,
                  maxChildRssKiB=resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)
    print(json.dumps(result, indent=2, sort_keys=True))
