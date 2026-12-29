"""RC151. Run only with the two trusted adjacent adapters and built Workbench translations."""
import argparse
import gzip
from hashlib import sha256
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile

RUB = [(1.25, -2.5, 3.75), (-4.125, .25, -.5), (.125, 2.75, -3.)]
RDF = [(x, -y, -z) for x, y, z in RUB]
ORIGIN = (4194304.03125, -3145728.0625, 3620000.125)
QUAT = (.5, .5, .5, .5)
AXIS, GEO = 0xADBE0003, 0x4E530001
TAGS = {"standard3": [], "standard4": [], "geo4": [GEO],
        "axis4": [AXIS], "combined4": [AXIS, GEO]}
LOCALES = ("zh_CN", "ja_JP", "en_US")


def digest(data):
    return sha256(data).hexdigest()


def snapshot(folder):
    return {p.name: (digest(p.read_bytes()), p.stat().st_mtime_ns, p.stat().st_ino)
            for p in folder.iterdir()}


def inspect_packet(name, data):
    version = int(name[-1])
    raw = gzip.decompress(data) if version == 3 else data
    assert struct.unpack_from("<IIIBBB", raw) == (
        0x5053474E, version, 3, 1, 12, 3 if TAGS[name] else 1)
    result = {"bytes": len(data), "sha256": digest(data), "version": version,
              "flags": raw[14], "tags": []}
    if version == 3:
        return result, None
    streams, toc = struct.unpack_from("<BI", raw, 15)
    assert streams == 6 and 32 <= toc <= len(raw) - streams * 16
    pos = 32
    for expected in TAGS[name]:
        tag, length = struct.unpack_from("<II", raw, pos)
        pos += 8
        assert tag == expected and pos + length <= toc
        payload = raw[pos:pos + length]
        pos += length
        result["tags"].append(f"0x{tag:08X}")
        if tag == AXIS:
            assert struct.unpack("<I", payload) == (6,)  # RDF storage
        elif tag == GEO:
            fmt = "<BBH3d4d2d"
            record = struct.unpack_from(fmt, payload)
            assert record == (1, 1, 9, *ORIGIN, *QUAT, 1.125, 2026.5)
            assert payload[struct.calcsize(fmt):] == b"EPSG:9988"
            # Active Hamilton (.5,.5,.5,.5) sends RUB (x,y,z) to (z,x,y).
            result["syntheticECEF64"] = [
                [a + record[-2] * b for a, b in zip(record[3:6], (z, x, y))]
                for x, y, z in RUB]
    assert pos == toc
    result.update(tocOffset=toc, tocAndStreamsSha256=digest(raw[toc:]))
    return result, raw[toc:]


def check_ply(data):
    header, body = data.split(b"end_header\n", 1)
    assert header.startswith(b"ply\nformat binary_little_endian 1.0\n")
    assert b"comment gsw_spz_antialiased 1\n" in header
    assert b"comment SPZ decoded to PLY (RDF coordinates; quantized source)\n" in header
    assert b"element vertex 3\n" in header
    assert header.count(b"property float ") == 23
    rows = list(struct.iter_unpack("<23f", body))
    assert [row[:3] for row in rows] == RDF
    assert all(math.isfinite(f) for row in rows for f in row)


def run(root, writer, reader, qm, catalog):
    samples = root / "generated"
    cmd = subprocess.run([writer, samples], cwd=root, capture_output=True,
                         text=True, check=True, timeout=20)
    packets = {n: (samples / (n + ".spz")).read_bytes() for n in TAGS}
    assert set(cmd.stdout.splitlines()) >= {"verified " + n + ".spz" for n in TAGS}
    originals = snapshot(samples)
    reports, streams = {}, {}
    for name, packet in packets.items():
        reports[name], streams[name] = inspect_packet(name, packet)
    assert streams["standard4"] == streams["geo4"]
    assert streams["axis4"] == streams["combined4"] != streams["standard4"]
    assert reports["geo4"]["syntheticECEF64"] == reports["combined4"]["syntheticECEF64"]

    def localized(prefix):
        matches = [v for k, v in catalog.items() if k.startswith(prefix)]
        assert len(matches) == 1 and len({matches[0][loc] for loc in LOCALES}) == 3
        return matches[0]

    flags = localized("This SPZ uses unsupported extensions or flags.")
    alias = localized("Choose a new file name; model export cannot overwrite")
    cases = []

    def setup(name, previous=None):
        folder = root / f"case{len(cases):02d}"
        folder.mkdir()
        (folder / "packet.spz").write_bytes(packets[name])
        (folder / "rc151.synthetic").write_bytes(b"RC151 synthetic only\n")
        if previous is not None:
            (folder / "work.ply").write_bytes(previous)
        return folder

    def invoke(folder, name, op, locale, code, expected_message=""):
        before = snapshot(folder)
        assert before["packet.spz"][0] == reports[name]["sha256"]
        old = "work.ply" in before
        assert not old or code != 0
        proc = subprocess.run([reader, op, qm / f"workbench_{locale}.qm"],
                              cwd=folder, capture_output=True, text=True, timeout=15)
        assert proc.returncode == code, (name, op, proc.returncode, proc.stdout, proc.stderr)
        actual = json.loads(proc.stdout.splitlines()[-1])
        progress = -1 if op == "alias" else (0 if TAGS[name] else 99)
        assert actual == {"success": code == 0, "cancelled": code == 3, "error": expected_message,
                          "lastProgress": progress, "reopenedGaussians": 3 if not code else 0}, actual
        after = snapshot(folder)
        row = dict(sample=name, operation=op, locale=locale, priorPly=old,
                   exit=proc.returncode, **actual)
        ply = None
        if not code:
            ply = (folder / "work.ply").read_bytes()
            check_ply(ply)
            row["plySha256"] = after.pop("work.ply")[0]
        assert before == after, (name, op, before, after)
        cases.append(row)
        return ply

    controls = []
    for name in ("standard3", "standard4"):
        control = invoke(setup(name), name, "import", "en_US", 0)
        controls.append(control)
        invoke(setup(name), name, "alias", "en_US", 2, alias["en_US"])
        invoke(setup(name, control), name, "cancel", "en_US", 3)
        retry = setup(name)
        invoke(retry, name, "cancel", "en_US", 3)
        assert invoke(retry, name, "import", "en_US", 0) == control
    assert controls[0] == controls[1]
    for name in ("geo4", "axis4", "combined4"):
        for locale in LOCALES:
            invoke(setup(name), name, "import", locale, 2, flags[locale])
        invoke(setup(name, controls[1]), name, "import", "zh_CN", 2, flags["zh_CN"])
    assert snapshot(samples) == originals
    return {"samples": reports, "localRUB": RUB, "workingRDF": RDF,
            "matchedSameStorageStreams": True, "unchangedInputsAndPriorFiles": True,
            "workflow": cases, "exitCounts": {str(k): sum(c["exit"] == k for c in cases)
                                             for k in (0, 2, 3)}}


def main():
    if not __debug__:
        raise SystemExit("Run without -O. Checks require assertions.")
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("writer", "reader", "qm_directory", "catalog_json"):
        p.add_argument(name, type=Path)
    a = p.parse_args()
    with tempfile.TemporaryDirectory(prefix="rc151-") as tmp:
        results = run(Path(tmp), a.writer.resolve(strict=True), a.reader.resolve(strict=True),
                      a.qm_directory.resolve(strict=True), json.loads(a.catalog_json.read_bytes()))
    print(json.dumps(results, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
