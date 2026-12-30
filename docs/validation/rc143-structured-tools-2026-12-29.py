"""Local integration control. Only synthetic inputs and explicitly selected CLI builds."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def identity(p):
    return (sha(p), p.stat().st_size, p.stat().st_mtime_ns)


def command(*args, cwd, expected=0):
    run = subprocess.run(args, cwd=cwd, capture_output=True, timeout=60)
    assert run.returncode == expected, (run.returncode, run.stderr[:140])
    if expected:
        assert not run.stdout and json.loads(run.stderr)["status"] == "error"
        return json.loads(run.stderr)["code"]
    return run.stdout


def station(fmt, old, off, on, root):
    commands = [folder/f"gsw-{fmt}-structure" for folder in (old, off, on)]
    folder = root/f"旧站 {fmt}"
    if fmt == "e57":
        command(old/"structure_fixture", "synthetic", folder, cwd=root)
        original, ply, station = folder/"合成 テスト.e57", folder/"4.ply", "4"
    else:
        folder.mkdir()
        original, ply, station = folder/"合成 テスト.ptx", folder/"4.ply", "1"
        original.write_bytes(b"2\n4\n41 5 15\n0 -1 0\n1 0 0\n0 0 1\n"
                             b"0 1 0 0\n-1 0 0 0\n0 0 1 0\n10 -1 0 1\n"
                             b"1 8 1 0\n0 0 0 0\n1 8 1 0\n1 7 1 .25\n"
                             b"1 6 1 .50\n0 0 0 0\n1 5 1 .75\n1 4 1 1\n")
        command(old/"ptx_fixture", original, station, ply, cwd=root)

    full = [f"--{fmt}", original, "--source-sha256", sha(original), "--station", station,
            "--ply", ply, "--ply-sha256", sha(ply)]
    ledger = folder/"original.jsonl"
    held = {p: identity(p) for p in (original, ply)}
    answer = command(commands[0], "export", *full, "--receipt", ledger, cwd=root)
    held[ledger] = identity(ledger)
    pin = json.loads(answer)["receiptSha256"]
    assert pin == sha(ledger) and json.loads(answer)["vertices"] == 6
    expected = command(commands[0], "verify", *full, "--receipt", ledger, cwd=root)
    for exe, name in zip(commands[1:], ("off", "on"), strict=True):
        assert command(exe, "verify", *full, "--receipt", ledger, cwd=root) == expected
        new = folder/f"{name}.jsonl"
        assert command(exe, "export", *full, "--receipt", new, cwd=root) == answer
        assert ledger.read_bytes() == new.read_bytes()
        assert command(commands[0], "verify", *full, "--receipt", new, cwd=root) == expected
    for mode in ("crop-create", "crop-verify"):
        assert mode.encode() not in command(commands[1], "--help", cwd=root)
        assert mode.encode() in command(commands[2], "--help", cwd=root)
        assert command(commands[1], mode, *full, "--receipt", ledger, cwd=root, expected=2) == "usage"
    return commands[2], full, ledger, held


def crop(fmt, pair, root):
    exe, full, ledger, held = pair[fmt]
    foreign = pair["ptx" if fmt == "e57" else "e57"][2]
    bounds = ["--bounds", "2,0,1,6,0,1", "--grid", "2,1,1", "--no-edits"]
    dest = root/f"{fmt} crop"
    def inputs(path):
        return [*full, "--receipt", path, "--receipt-sha256", sha(path), *bounds, "--bundle"]
    assert command(exe, "crop-create", *inputs(foreign), dest, cwd=root, expected=2) == "receipt_mismatch"
    assert not dest.exists()
    result = json.loads(command(exe, "crop-create", *inputs(ledger), dest, cwd=root))
    assert result["keptPoints"] == 6 and result["parts"] == 2
    pin = result["lineageSha256"]
    assert pin == sha(dest/"lineage.json")
    before = {p.name: identity(p) for p in dest.iterdir()}
    replay = [exe, "crop-verify", *inputs(ledger), dest, "--lineage-sha256", pin]
    assert json.loads(command(*replay, cwd=root)) == dict(result,status="verified")
    replay[replay.index("2,1,1")] = "1,1,1"
    assert command(*replay, cwd=root, expected=2) == "lineage_replay"
    assert command(exe, "crop-create", *inputs(ledger), dest, cwd=root, expected=2) == "output_exists"
    # Document what this frozen build does with relative destinations.
    relative = Path("relative-" + fmt)
    proc = subprocess.run([exe, "crop-create", *inputs(ledger), relative],
                          capture_output=True, cwd=root, timeout=60)
    if proc.returncode == 0:
        assert json.loads(proc.stdout) == result
        assert {p.name:sha(p) for p in (root/relative).iterdir()} == {n:v[0] for n,v in before.items()}
        observation = "identical"
    else:
        assert proc.returncode == 2 and not (root/relative).exists() and not proc.stdout
        observation = json.loads(proc.stderr)["code"]
    assert before == {p.name:identity(p) for p in dest.iterdir()}
    assert all(identity(p) == value for p,value in held.items())
    assert not list(root.glob(".gsw-structure-crop-*"))
    return dict(old_station_verified_by_both=True, both_exports_identical=True,
                old_reader_verified_both=True, default_crop_disabled=True,
                cross_format_receipt_rejected=True, absolute_bundle_verified=True,
                changed_grid_rejected=True, overwrite_refused=True,
                relative_bundle_exit=proc.returncode, relative_bundle_result=observation,
                existing_files_unchanged=True)


def main():
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    for fmt in ("e57","ptx"):
        for version in ("old","off","on"):
            parser.add_argument("--"+fmt+"-"+version, type=Path, required=True)
    args = vars(parser.parse_args())
    os.umask(0o077)
    with tempfile.TemporaryDirectory(prefix="structured-qa-") as tmp:
        root = Path(tmp).resolve()
        os.environ["TMPDIR"] = str(root)
        pairs = {}
        for fmt in ("e57","ptx"):
            old,off,on = [args[fmt+"_"+ver].resolve(strict=True) for ver in ("old","off","on")]
            pairs[fmt] = station(fmt, old, off, on, root)
        print(json.dumps({fmt:crop(fmt,pairs,root) for fmt in pairs},indent=2))


if __name__ == "__main__":
    main()
