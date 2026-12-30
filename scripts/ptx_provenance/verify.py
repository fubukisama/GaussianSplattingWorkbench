"""Linux CPU acceptance for the opt-in tool. Synthetic by default.
Optional Pump.ptx test data © Copyright 2008, Carnahan-Proctor and Cross, Inc.
https://e57-3d-imgfmt.sourceforge.net/data.html sections 7, 17. No data included.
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
import math


PUMP = "02fbb5f6d8978d068b6397a1a33bb18dda487f4ded7ee4ab06c7d595f6a538d4"


def sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def identity(path):
    st = path.stat()
    return sha(path), st.st_size, st.st_mtime_ns


def command(exe, source, ply, n, output, action="export", pin=None, ply_pin=None):
    # Test fixtures only. Operators must supply independently trusted hashes.
    return [exe, action, "--ptx", source, "--source-sha256", pin or sha(source),
            "--ply", ply, "--ply-sha256", ply_pin or sha(ply),
            "--station", str(n), "--receipt", output]


def invoke(args, expected=None):
    p = subprocess.run(args, capture_output=True, timeout=90)
    if expected:
        assert p.returncode == 2 and not p.stdout and json.loads(p.stderr)["code"] == expected, (expected, p.returncode, p.stderr[:140])
        return
    assert p.returncode == 0, p.stderr[:140]
    obj = json.loads(p.stdout)
    assert obj["status"] == ("exported" if args[1] == "export" else "verified")
    assert obj["receiptSha256"] == sha(args[-1])
    return obj


def verify_rows(args):
    """Check PTX, full native PLY and receipt as separate ordered streams."""
    raw, ply, index, out = args[3], args[7], int(args[11]), args[-1]
    counts = invoke(args)
    saved = identity(out)
    checked = invoke([args[0], "verify", *args[2:]])
    assert checked == dict(counts, status="verified") and identity(out) == saved
    row_hash = hashlib.sha256()
    with raw.open("rb") as source, ply.open("rb") as vertices, out.open("rb") as rows:
        head = json.loads(rows.readline())
        assert (head["schema"], head["station1"], head["sourceUnit"]) == ("gsw.ptx_structure/1", index, "m")
        assert head["sourceSha256"] == sha(raw) and head["plySha256"] == sha(ply)
        assert head["cellOrder"] == "file" and head["rowIndex"] is None and head["columnIndex"] is None
        assert head["columns"] == ["sourceRecord0", "plyVertex0", "returnIndex", "returnCount",
                                   "status", "intensityZero", "rgbZero"]
        first = 1
        for _ in range(index - 1):
            n = int(source.readline()) * int(source.readline())
            first += 10 + n
            for _ in range(n + 8):
                assert source.readline()
        cols, height = int(source.readline()), int(source.readline())
        assert (cols, height, first + 10) == (head["gridColumns"], head["gridRows"], head["firstRecordLine1"])
        for _ in range(4):
            assert len(source.readline().split()) == 3
        matrix = [list(map(float, source.readline().split())) for _ in range(4)]

        def transform(local):
            return tuple(math.fsum(a*b for a, b in zip((*local, 1.), axis, strict=True))
                         for axis in list(zip(*matrix))[:3])

        while True:
            line = vertices.readline()
            assert line
            if line == b"end_header\n":
                break
        rgb = head["sourceFields"] == 7
        fmt = struct.Struct("<3d" + ("3B3dB" if rgb else "") + "dBB3dI")
        zero_i = zero_rgb = kept = distinguishable = 0
        greatest = 0.
        for cell in range(cols * height):
            values = list(map(float, source.readline().split()))
            assert len(values) == head["sourceFields"]
            local, intensity = tuple(values[:3]), values[3]
            row = rows.readline()
            row_hash.update(row)
            if not any(local):
                assert json.loads(row) == [cell, None, None, None, "no_return", None, None]
                continue
            blank = not any(values[4:]) if rgb else None
            expected = [cell, kept, None, None, "kept", intensity == 0, blank]
            assert json.loads(row) == expected
            record = fmt.unpack(vertices.read(fmt.size))
            assert record[-1] == cell and record[-4:-1] == local
            assert record[-7] == intensity and record[-6] == 1
            if rgb:
                assert record[3:6] == ((160,)*3 if blank else tuple(values[4:]))
                assert record[6:9] == tuple(values[4:]) and record[9] == int(not blank)
            expected_xyz = transform(local)
            delta = max(abs(x-y) for x, y in zip(expected_xyz, record[:3]))
            greatest = max(greatest, delta)
            assert delta <= 1e-12
            distinguishable += all(any(abs(x-y) > 1e-10 for x, y in zip(other, record[:3]))
                                   for other in (local, transform(expected_xyz)))
            kept += 1
            zero_i += intensity == 0
            zero_rgb += bool(blank)
        assert not vertices.read(1)
        totals = json.loads(rows.readline())
        assert not rows.read(1)
        assert totals == dict(records=cols*height, vertices=kept, noReturn=cols*height-kept,
                              zeroIntensity=zero_i, zeroRgb=zero_rgb if rgb else None,
                              rowsSha256=row_hash.hexdigest())
        assert all(counts[k] == v for k, v in totals.items())
        return dict(station=index, grid_columns=cols, grid_rows=height, **totals,
                    excludes_zero_and_twice=distinguishable, max_once_abs_m=greatest,
                    verification_exit=0, receipt_unchanged=True)


def during_write(args, race):
    # Observe only our empty private test output area, never a real workspace.
    dest = args[-1]
    with subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as p:
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline and p.poll() is None:
            if any(f.stat().st_size >= 1024*1024 for f in dest.parent.glob(".gsw-ptx-*/receipt.jsonl")):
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
        assert not stdout and not list(dest.parent.glob(".gsw-ptx-*"))
        if race:
            assert p.returncode == 2 and json.loads(stderr)["code"] == "output_exists"
            assert identity(dest) == saved
        else:
            assert p.returncode == 130 and json.loads(stderr)["code"] == "cancelled"
            assert not dest.exists()
        return p.returncode


def synthetic(exe, fixture, root):
    raw = root / "多站 試験.ptx"
    pose = "10 20 30\n0 -1 0\n1 0 0\n0 0 1\n"
    turn = "0 1 0 0\n-1 0 0 0\n0 0 1 0\n2 -1 -3 1\n"
    unit = "1 0 0 0\n0 1 0 0\n0 0 1 0\n0 0 0 1\n"
    # Two identical valid observations land at the world origin on either
    # side of a local hole. The scanner pose is not the point matrix.
    first = ("3\n2\n" + pose + turn +
             "1 2 3 0 0 0 0\n0 0 0 .5 3 1 2\n1 2 3 0 0 0 0\n"
             "2 3 1 .25 0 64 255\n-0 0 0 0 0 0 0\n+4 1 0 +1 9 10 11\n")
    second = "2\n2\n" + pose + unit + "0 0 0 0\n2 0 0 0\n2 0 0 0\n4 1 3 .5\n"
    data = (first + second + first.rstrip()).replace("\n", "\r\n").encode()
    raw.write_bytes(data)
    layers = [root / f"station{i}.ply" for i in (1, 2, 3)]
    for i, layer in enumerate(layers, 1):
        subprocess.run([fixture, raw, str(i), layer], check=True, timeout=15)
    saved = {p: identity(p) for p in [raw, *layers]}
    samples = [command(exe, raw, p, i, root / f"station{i}.jsonl") for i, p in enumerate(layers, 1)]
    verified = [verify_rows(args) for args in samples]
    assert [(v["vertices"], v["noReturn"], v["zeroIntensity"], v["zeroRgb"],
             v["excludes_zero_and_twice"]) for v in verified] == [(4,2,2,2,4),(3,1,2,None,0),(4,2,2,2,4)]
    ply = layers[0]
    original = ply.read_bytes()
    header, body = original.split(b"end_header\n")
    assert body == layers[2].read_bytes().split(b"end_header\n")[1]
    assert body[:86] == body[90:176] and body[86:90] != body[176:180]
    rejected = []
    target = root / "retry.jsonl"

    def refuse(name, code, args):
        old = {p: identity(p) for p in [*(a for a in args if isinstance(a, Path)), exe] if p.is_file()}
        missing = not args[-1].exists()
        invoke(args, code)
        assert not missing or not args[-1].exists()
        assert all(identity(p) == v for p, v in old.items())
        assert not list(root.glob(".gsw-ptx-*"))
        rejected.append(name)

    good = command(exe, raw, ply, 1, target)
    refuse("existing_receipt", "output_exists", samples[0])
    refuse("wrong_source_pin", "source_digest", command(exe, raw, ply, 1, target, pin="0"*64))
    refuse("wrong_ply_pin", "ply_digest", command(exe, raw, ply, 1, target, ply_pin="0"*64))
    refuse("missing_pin", "usage", good[:4] + good[6:])
    refuse("duplicate_station", "usage", good[:-2] + ["--station", "2", *good[-2:]])
    for i in (0, 4):
        refuse("bad_station_"+str(i), "invalid_station", command(exe, raw, ply, i, target))
    refuse("identical_body_wrong_station", "station_ply_mismatch", command(exe, raw, ply, 3, target))
    other = root / "another.ptx"
    for name, raw_bytes, error in (
        ("path_changed", data, "station_ply_mismatch"),
        ("changed_hole", data.replace(b".5 3 1 2", b".6 3 1 2", 1), "station_ply_mismatch"),
        ("partial_later_station", data[:-20], "import_failed"),
    ):
        other.write_bytes(raw_bytes)
        refuse(name, error, command(exe, other, ply, 1, target))
    for name, wrong in (
        ("reordered_duplicates", body[90:180] + body[:90] + body[180:]),
        ("trimmed", body[:-90]),
        ("different_display_only", body[:24] + b"Q" + body[25:]),
    ):
        changed = root / (name + ".ply")
        changed.write_bytes(header + b"end_header\n" + wrong)
        refuse(name, "station_ply_mismatch", command(exe, raw, changed, 1, target))
    for i in (3, 7):
        missing = good.copy()
        missing[i] = root / "missing"
        refuse("missing_" + ("ptx" if i == 3 else "ply"), "unreadable_input", missing)
    corrupted = root / "altered.jsonl"
    corrupted.write_bytes(samples[0][-1].read_bytes().replace(b'"kept"', b'"gone"', 1))
    refuse("edited_receipt", "receipt_mismatch", command(exe, raw, ply, 1, corrupted, "verify"))
    verify_rows(good)
    assert target.read_bytes() == samples[0][-1].read_bytes()
    assert all(identity(k) == v for k, v in saved.items())

    # Allow observation of a real in-progress write without a test hook.
    large = root / "cancel.ptx"
    large.write_bytes(("1\n96000\n" + pose + unit + "1 2 3 0\n"*96000).encode())
    full = root / "cancel.ply"
    subprocess.run([fixture, large, "1", full], check=True, timeout=30)
    before = identity(large), identity(full)
    args = command(exe, large, full, 1, root / "cancel.jsonl")
    cancelled = during_write(args, False)
    conflict = during_write([*args[:-1], root/"taken.jsonl"], True)
    retry = invoke(args)
    assert retry["vertices"] == retry["zeroIntensity"] == 96000
    assert invoke([exe, "verify", *args[2:]]) == dict(retry, status="verified")
    assert (identity(large), identity(full)) == before and not list(root.glob(".gsw-ptx-*"))
    return dict(verified=verified, refused_exit_2=rejected, cancel_exit=cancelled,
                concurrent_target_exit=conflict, cancel_retry_verified=retry["vertices"],
                inputs_unchanged=True, repeat_byte_equal=True, scratch_clean=True)


def pump(exe, fixture, path, root):
    original = identity(path)
    assert original[:2] == (PUMP, 94464444)
    ply = root / "pump4.ply"
    subprocess.run([fixture, path, "4", ply], check=True, timeout=90)
    before = identity(ply)
    args = command(exe, path, ply, 4, root / "pump4.jsonl", pin=PUMP)
    result = verify_rows(args)
    assert (result["records"], result["vertices"], result["noReturn"],
            result["excludes_zero_and_twice"]) == (258020, 118053, 139967, 118053)
    assert identity(path) == original and identity(ply) == before
    assert not list(root.glob(".gsw-ptx-*"))
    return dict(source_sha256=PUMP, **result, receipt_sha256=sha(args[-1]),
                station_ply_sha256=before[0], receipt_bytes=args[-1].stat().st_size,
                station_ply_bytes=before[1], inputs_unchanged=True)


def main():
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--fixture", type=Path, required=True)
    parser.add_argument("--pump", type=Path)
    args = parser.parse_args()
    os.umask(0o077)
    with tempfile.TemporaryDirectory(prefix="gsw-ptx-test-") as private:
        root = Path(private)
        os.environ["TMPDIR"] = str(root)
        exe, fixture = args.exe.resolve(strict=True), args.fixture.resolve(strict=True)
        results = dict(executable_sha256=sha(exe), synthetic=synthetic(exe, fixture, root))
        if args.pump:
            results["pump"] = pump(exe, fixture, args.pump.resolve(strict=True), root)
        print(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
