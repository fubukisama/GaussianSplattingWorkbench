"""Linux CPU acceptance for the opt-in tool. Synthetic by default.
Optional Pump A test data © Copyright 2008, Carnahan-Proctor and Cross, Inc.
https://e57-3d-imgfmt.sourceforge.net/data.html sections 5, 17. No data included.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import signal
import struct
import subprocess
import tempfile
import time
from xml.etree import ElementTree as ET


PUMP = "c705b2d16098a97d902f39363e227a4356f308279a016bc956457e680663607b"
FIELDS = ["rowIndex", "columnIndex", "returnIndex", "returnCount"]


def sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def identity(path):
    st = path.stat()
    return sha(path), st.st_size, st.st_mtime_ns


def command(exe, source, ply, n, output, action="export", pin=None, ply_pin=None):
    # Test fixtures only. Operators must supply independently trusted hashes.
    return [exe, action, "--e57", source, "--source-sha256", pin or sha(source),
            "--ply", ply, "--ply-sha256", ply_pin or sha(ply),
            "--station", str(n), "--receipt", output]


def invoke(args, expected=None):
    p = subprocess.run(args, capture_output=True, timeout=90)
    if expected:
        assert p.returncode == 2 and not p.stdout and json.loads(p.stderr)["code"] == expected
        return
    assert p.returncode == 0, p.stderr[:140]
    obj = json.loads(p.stdout)
    assert obj["status"] == ("exported" if args[1] == "export" else "verified")
    assert obj["receiptSha256"] == sha(args[-1])
    return obj


def verify_rows(args, expected, present, polar=False):
    out = args[-1]
    counts = invoke(args)
    before = identity(out)
    check = invoke([args[0], "verify", *args[2:]])
    assert check == dict(counts, status="verified") and identity(out) == before
    flag = "sphericalInvalidState" if polar else "cartesianInvalidState"
    with out.open("rb") as f:
        head = json.loads(next(f))
        assert head["schema"] == "gsw.e57_structure/1"
        assert head["columns"] == ["sourceRecord0", "plyVertex0", *FIELDS, flag, "status"]
        assert head["present"] == present and head["station1"] == int(args[-3])
        assert head["sourceSha256"] == args[5] and head["plySha256"] == args[9]
        assert head["fileGuid"] and head["stationGuid"]
        rows = hashlib.sha256()
        n = vertices = invalid = 0
        for i, row in enumerate(expected):
            line = next(f)
            assert json.loads(line) == row, f"row mismatch at ordinal {i}"
            rows.update(line)
            n += 1
            vertices += row[1] is not None
            invalid += row[-1] == "invalid"
        trailer = json.loads(next(f))
        assert not f.read(1)
    summary = dict(records=n, vertices=vertices, invalid=invalid, nonfinite=n-vertices-invalid)
    assert trailer == dict(summary, rowsSha256=rows.hexdigest())
    assert all(counts[k] == v for k, v in summary.items())
    return head, trailer


def tiny(scan):
    j = 0
    for i in range(6):
        row = col = ret = total = flag = None
        if scan == 1:
            row, col = divmod(i, 3)
            flag = [0, 2, 0, 0, 1, 0][i]
        elif scan == 2:
            row, col = [7, 0, 4, 5, 1, 8][i], [0, 3, 4, 2, 0, 4][i]
        elif scan == 3:
            flag = [0, 0, 2, 0, 0, 0][i]
        else:
            row = col = i//3
            ret, total = i % 3, 3
        yield [i, None if flag else j, row, col, ret, total, flag, "invalid" if flag else "kept"]
        j += not flag


def synthetic(exe, fixture, root):
    work, alt = root/"input a", root/"input b"
    for arg, dest in (("synthetic", work), ("alternate", alt)):
        subprocess.run([fixture, arg, dest], check=True, timeout=20)
    source = work/"合成 テスト.e57"
    other = alt/source.name
    inputs = {p: identity(p) for d in (work, alt) for p in d.iterdir()}
    guids, files, summaries = set(), set(), []
    for n, present in enumerate([FIELDS[:2]+["cartesianInvalidState"], FIELDS[:2],
                                 ["sphericalInvalidState"], FIELDS], start=1):
        args = command(exe, source, work/f"{n}.ply", n, root/f"記録 {n}.jsonl")
        header, summary = verify_rows(args, tiny(n), present, n == 3)
        guids.add(header["stationGuid"])
        files.add(header["fileGuid"])
        summaries.append(summary)
    assert len(guids) == 4 and len(files) == 1
    old = {p: identity(p) for p in root.glob("*.jsonl")}
    fresh, ply = root/"retry.jsonl", work/"2.ply"
    errors = []

    def refuse(label, args, code):
        invoke(args, code)
        assert not fresh.exists()
        errors.append(label)

    assert sha(source) != sha(other) and sha(ply) == sha(alt/ply.name)
    refuse("same_ply_different_e57", command(exe, other, ply, 2, fresh, pin=sha(source)), "source_digest")
    refuse("other_structure_vs_receipt", command(exe, other, ply, 2, root/"記録 2.jsonl", "verify"),
           "receipt_mismatch")
    refuse("wrong_station", command(exe, source, ply, 4, fresh), "station_ply_mismatch")
    refuse("station_absent", command(exe, source, ply, 5, fresh), "invalid_station")
    refuse("old_output", command(exe, source, ply, 2, root/"記録 2.jsonl"), "output_exists")
    refuse("wrong_ply_pin", command(exe, source, ply, 2, fresh, ply_pin=sha(work/"1.ply")), "ply_digest")
    refuse("missing_pin", command(exe, source, ply, 2, fresh)[:4] +
           command(exe, source, ply, 2, fresh)[6:], "usage")
    # Same header/count and same source attributes, different vertex sequence.
    prefix, body = ply.read_bytes().split(b"end_header\n", 1)
    assert len(body) == 6*24
    stale = root/"reordered.ply"
    stale.write_bytes(prefix + b"end_header\n" + body[24:] + body[:24])
    inputs[stale] = identity(stale)
    refuse("new_pin_reordered", command(exe, source, stale, 2, fresh), "station_ply_mismatch")
    partial = root/"partial.ply"
    partial.write_bytes(prefix.replace(b"element vertex 6", b"element vertex 5") +
                        b"end_header\n" + body[24:])
    inputs[partial] = identity(partial)
    refuse("subset", command(exe, source, partial, 2, fresh), "station_ply_mismatch")
    data = (root/"記録 2.jsonl").read_bytes().splitlines(keepends=True)
    data[1], data[2] = data[2], data[1]
    modified = root/"stale.jsonl"
    modified.write_bytes(b"".join(data))
    inputs[modified] = identity(modified)
    refuse("reordered_receipt", command(exe, source, ply, 2, modified, "verify"), "receipt_mismatch")
    invoke(command(exe, source, ply, 2, fresh))
    assert fresh.read_bytes() == (root/"記録 2.jsonl").read_bytes()
    assert all(identity(p) == v for p, v in (inputs | old).items())
    assert not list(root.glob(".gsw-e57-*"))
    return dict(stations=summaries, refusals=errors, equal_ply_distinct_source=True,
                deterministic_retry=True, unchanged_inputs_and_receipts=True)


def pump_rows(path):
    # Independent bit-stream check for the exact public section 5 file only.
    data = path.read_bytes()
    assert len(data) == 8131584 and hashlib.sha256(data).hexdigest() == PUMP
    magic, major, minor, size, xml_start, length, page = struct.unpack_from("<8sIIQQQQ", data)
    assert (magic, major, minor, size, page) == (b"ASTM-E57", 1, 0, len(data), 1024)
    raw = b"".join(data[p:p+1020] for p in range(0, size, 1024))
    xml_start -= (xml_start//1024)*4
    tree = ET.fromstring(raw[xml_start:xml_start+length])
    for node in tree.iter():
        node.tag = node.tag.split("}")[-1]
    scan, = tree.find("data3D")
    points = scan.find("points")
    assert int(points.get("recordCount")) == 465603 and not len(points.find("codecs"))
    start = int(points.get("fileOffset"))
    assert start == 48
    kind, length, pos, index = struct.unpack_from("<B7xQQQ", raw, start)
    assert kind == 1 and pos == 80 and index == 0
    proto = list(points.find("prototype"))
    fields = FIELDS + ["cartesianInvalidState"]
    streams = {k: bytearray() for k in fields}
    while pos < start+length:
        tag, flags, minus_one, count = struct.unpack_from("<BBHH", raw, pos)
        assert tag == 1 and flags == 0 and count == len(proto)
        sizes = struct.unpack_from("<"+"H"*count, raw, pos+6)
        off = pos+6+count*2
        for f, num in zip(proto, sizes, strict=True):
            if f.tag in streams:
                streams[f.tag].extend(raw[off:off+num])
            off += num
        pos += minus_one+1
        assert 0 <= pos-off < 4
    assert pos == start+length

    def column(name):
        f = points.find("prototype/"+name)
        assert f.get("type") == "Integer"
        lo, hi = int(f.get("minimum")), int(f.get("maximum"))
        bits = (hi-lo).bit_length()
        assert 1 <= bits <= 11
        s = streams[name]
        assert 0 <= len(s)*8-465603*bits < 64
        for i in range(465603):
            byte, shift = divmod(i*bits, 8)
            v = int.from_bytes(s[byte:byte+3], "little")
            yield ((v >> shift) & ((1 << bits)-1))+lo

    def rows():
        for i, values in enumerate(zip(*(column(k) for k in fields), strict=True)):
            assert values[-1] == 0 and values[-2] == 3
            yield [i, i, *values, "kept"]
    return rows(), scan.findtext("guid"), tree.findtext("guid")


def during_write(args, race):
    # Observe only our empty private test output area, never a real workspace.
    dest = args[-1]
    with subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as p:
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline and p.poll() is None:
            if any(f.stat().st_size >= 1024*1024 for f in dest.parent.glob(".gsw-e57-*/receipt.jsonl")):
                if race:
                    with dest.open("xb") as f:
                        f.write(b"private fixture\n")
                    saved = identity(dest)
                else:
                    p.send_signal(signal.SIGINT)
                break
            time.sleep(.002)
        else:
            raise AssertionError("stage not observed")
        stdout, stderr = p.communicate(timeout=90)
        assert not stdout and not list(dest.parent.glob(".gsw-e57-*"))
        if race:
            assert p.returncode == 2 and json.loads(stderr)["code"] == "output_exists"
            assert identity(dest) == saved
        else:
            assert p.returncode == 130 and json.loads(stderr)["code"] == "cancelled"
            assert not dest.exists()
        return p.returncode


def pump(exe, fixture, path, root):
    original = identity(path)
    assert original[:2] == (PUMP, 8131584)
    scratch = root/"native"
    subprocess.run([fixture, path, scratch], check=True, timeout=60)
    ply = scratch/"1.ply"
    before = identity(ply)
    args = command(exe, path, ply, 1, root/"test.jsonl", pin=PUMP)
    cancelled = during_write(args, False)
    conflict = during_write([*args[:-1], root/"taken.jsonl"], True)
    rows, guid, file_guid = pump_rows(path)
    head, summary = verify_rows(args, rows, FIELDS + ["cartesianInvalidState"])
    assert head["stationGuid"] == guid and head["fileGuid"] == file_guid
    assert identity(path) == original and identity(ply) == before
    assert not list(root.glob(".gsw-e57-*"))
    return dict(source_sha256=PUMP, **summary, receipt_sha256=sha(args[-1]),
                station_ply_sha256=before[0], receipt_bytes=args[-1].stat().st_size,
                native_cancel_exit=cancelled, simultaneous_target_exit=conflict,
                retry_and_verify=True, inputs_unchanged=True, direct_fields=5)


def main():
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--fixture", type=Path, required=True)
    parser.add_argument("--pump", type=Path)
    args = parser.parse_args()
    os.umask(0o077)
    with tempfile.TemporaryDirectory(prefix="gsw-structure-") as private:
        root = Path(private)
        os.environ["TMPDIR"] = str(root)
        exe, fixture = args.exe.resolve(strict=True), args.fixture.resolve(strict=True)
        results = dict(executable_sha256=sha(exe), synthetic=synthetic(exe, fixture, root))
        if args.pump:
            results["pump"] = pump(exe, fixture, args.pump.resolve(strict=True), root)
        print(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
