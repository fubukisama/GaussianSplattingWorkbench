"""Crop-at-creation acceptance. Only aggregate results are printed.
Optional Pump A test data © Copyright 2008, Carnahan-Proctor and Cross, Inc.
https://e57-3d-imgfmt.sourceforge.net/data.html sections 5 and 17. No data included.
"""
import argparse
import heapq
import importlib.util
import json
import os
from pathlib import Path
import shutil
import signal
import struct
import subprocess
import tempfile
import time


spec = importlib.util.spec_from_file_location("station_qa", Path(__file__).with_name("verify.py"))
qa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(qa)
sha, identity = qa.sha, qa.identity


def replace(args, flag, value):
    cmd = list(args)
    cmd[cmd.index(flag)+1] = value
    return cmd


def run(args, error=None, *, cwd=None):
    proc = subprocess.run(args, cwd=cwd, capture_output=True, timeout=100)
    if error:
        assert proc.returncode == 2 and not proc.stdout, error
        assert json.loads(proc.stderr)["code"] == error, (error, proc.stderr[:120])
        return
    assert proc.returncode == 0, proc.stderr[:120]
    return json.loads(proc.stdout)


def create_station(tools, source, ply, station, receipt):
    args = qa.command(tools.exe, source, ply, station, receipt)
    reply = qa.invoke(args)
    return [tools.exe, "crop-create", *args[2:], "--receipt-sha256", reply["receiptSha256"]]


def verify(args, pin):
    return [args[0], "crop-verify", *args[2:], "--lineage-sha256", pin]


def accept(args, control, expected):
    output = args[args.index("--bundle")+1]
    status = run(args)
    root = output/"lineage.json"
    pin = sha(root)
    assert status["lineageSha256"] == pin and status["status"] == "created"
    before = {p: identity(p) for p in output.iterdir()}
    assert run(verify(args, pin)) == dict(status, status="verified")
    assert all(identity(p) == v for p, v in before.items())
    for p in control.iterdir():
        assert sha(p) == sha(output/p.name)
    meta = json.loads(root.read_bytes())
    assert meta["schema"] == "gsw.e57_crop/1" and meta["cropManifestSha256"] == sha(output/"crop.json")
    assert meta["stationReceiptSha256"] == args[args.index("--receipt-sha256")+1]
    assert meta["station"]["sourceSha256"] == args[args.index("--source-sha256")+1]
    assert meta["station"]["plySha256"] == args[args.index("--ply-sha256")+1]
    mask = "--edits" in args
    assert meta["edits"] == ("GSWEDIT1" if mask else "none")
    assert meta["editRecordSha256"] == (args[args.index("--edits-sha256")+1] if mask else None)
    assert [part["cell"] for part in meta["parts"]] == list(expected)
    assert len(meta["parts"]) == status["parts"] == len(expected)
    assert sum(map(len, expected.values())) == status["keptPoints"]
    for part in meta["parts"]:
        side = output/part["rows"]
        assert sha(side) == part["rowsSha256"] and sha(output/part["file"]) == part["fileSha256"]
        rows = expected[part["cell"]]
        assert len(rows) == part["count"]
        with side.open("rb") as f:
            for i, (raw, row) in enumerate(zip(f, rows, strict=True)):
                assert json.loads(raw) == row, f"provenance row mismatch at local ordinal {i}"
    return pin


def cli(tools, ply, control, region):
    assert run([tools.control, "--crop-point-cloud", ply, control, *region])["ok"]
    return control


def relative_outputs(root, plain, edited):
    # Use a private cwd for the CLI only. Keep both absolute controls intact.
    parent = Path("測定 数据")
    (root/parent).mkdir()
    for policy, args in (("whole", plain), ("edited", edited)):
        control = args[-1]
        pin = sha(control/"lineage.json")
        expected = {p.name: sha(p) for p in control.iterdir()}
        for dest in (Path(policy), parent/(policy+" 結果")):
            cmd = replace(args, "--bundle", dest)
            status = run(cmd, cwd=root)
            assert status["lineageSha256"] == pin
            assert {p.name:sha(p) for p in (root/dest).iterdir()} == expected
            saved = {p:identity(p) for p in (root/dest).iterdir()}
            assert run(verify(cmd,pin), cwd=root) == dict(status, status="verified")
            run(cmd, "output_exists", cwd=root)
            assert saved == {p:identity(p) for p in (root/dest).iterdir()}

    occupied = parent/"file"
    (root/occupied).write_bytes(b"preserve")
    before = identity(root/occupied)
    for dest in (parent/"missing"/"out", occupied/"out", occupied):
        run(replace(plain,"--bundle",dest), "output_exists", cwd=root)
    assert identity(root/occupied) == before and not (root/parent/"missing").exists()
    for name, target in (("existing", plain[-1]), ("dangling", root/"absent")):
        link = parent/name
        (root/link).symlink_to(target, target_is_directory=True)
        cmd = replace(plain, "--bundle", link)
        run(cmd, "output_exists", cwd=root)
        run(verify(cmd,sha(plain[-1]/"lineage.json")), "missing_lineage", cwd=root)
        assert (root/link).readlink() == target
    assert not (root/"absent").exists()
    assert not list((root/parent).glob(".gsw-structure-crop-*"))
    return dict(byte_identical=4, verified=4, overwrite_refusals=4,
                invalid_destinations=3, symlink_refusals=4)


def synthetic(tools, root):
    work = root/"試験 甲"
    alt = root/"試験 乙"
    for name, path in (("synthetic",work), ("alternate",alt)):
        subprocess.run([tools.fixture, name, path], check=True, timeout=30)
    source = work/"合成 テスト.e57"
    other = alt/source.name
    ply = work/"4.ply"
    inputs = {p:identity(p) for d in (work,alt) for p in d.iterdir()}
    ledger = root/"station.jsonl"
    base = create_station(tools,source,ply,4,ledger)
    inputs[ledger] = identity(ledger)
    grid = ["--bounds","2,0,1,6,0,1","--grid","2,1,1"]
    rows = list(qa.tiny(4))
    assert sha(other) != sha(source) and sha(alt/ply.name) == sha(ply)
    body = ply.read_bytes().split(b"end_header\n",1)[1]
    assert body[:24] == body[24:48] and rows[0][4] != rows[1][4]
    left, right = rows[:3], rows[3:]  # internal plane goes to the upper cell
    plain = root/"no edits"
    old = cli(tools,ply,root/"old",grid)
    direct = [*base, *grid, "--no-edits","--bundle",plain]
    unedited_pin = accept(direct,old,{0:left,1:right})
    masks, bundles, controls, pins, commands = [], [], [], [], []
    for i in (0,1):
        dest, out = root/f"edit-{i}", root/f"result-{i}"
        process = subprocess.run([tools.control,"edited",ply,dest,str(i)],capture_output=True,
                                 check=True,timeout=30)
        key = process.stdout.decode("ascii").strip()
        mask = dest/".gsw"/"point-edits"/(key+".bin")
        assert sha(mask) == key
        inputs[mask] = identity(mask)
        args = [*base,*grid,"--edits",mask,"--edits-sha256",key,"--bundle",out]
        controls.append(dest/"control")
        pins.append(accept(args,controls[-1],{0:[r for r in left if r[1] != i],1:right}))
        masks.append(mask)
        bundles.append(out)
        commands.append(args)
    # The legacy products are indistinguishable despite the different retained return.
    old_hashes = lambda d: {p.name:sha(p) for p in d.iterdir()}
    assert old_hashes(controls[0]) == old_hashes(controls[1])
    assert len(set(pins)) == 2
    maps = [json.loads((d/"lineage.json").read_bytes())["parts"] for d in bundles]
    assert maps[0][0]["rowsSha256"] != maps[1][0]["rowsSha256"]
    assert maps[0][1] == maps[1][1]
    cases = []
    for n in (1,2,3):
        p = work/f"{n}.ply"
        actual = root/f"s{n}.jsonl"
        cmd = create_station(tools,source,p,n,actual)
        inputs[actual] = identity(actual)
        box = ["--bounds","-10,-10,-10,10,10,10"]
        control = cli(tools,p,root/f"native-{n}",box)
        kept = [r for r in qa.tiny(n) if r[1] is not None]
        accept([*cmd,*box,"--no-edits","--bundle",root/f"station-{n}"],control,{0:kept})
        cases.append(len(kept))
    outside = ["--bounds","2,0,1,4,0,1","--outside"]
    accept([*base,*outside,"--no-edits","--bundle",root/"outside"],
           cli(tools,ply,root/"outside-native",outside),{0:rows[4:]})

    protected = {p:identity(p) for d in [plain,*bundles,*controls,old] for p in d.iterdir()}
    rejected = []
    fresh = root/"retry"
    def refuse(label,cmd,code):
        run(cmd,code)
        assert not fresh.exists()
        rejected.append(label)

    first = commands[0]
    relative = relative_outputs(root, direct, first)
    candidate = replace(first,"--bundle",fresh)
    check = verify(first,pins[0])
    refuse("legacy_crop_no_mask_identity",replace(check,"--bundle",controls[0]),"missing_lineage")
    refuse("no_edit_choice",[*base,*grid,"--bundle",fresh],"edit_policy_required")
    refuse("both_edit_choices",[*candidate,"--no-edits"],"edit_policy_required")
    refuse("swapped_mask",replace(candidate,"--edits",masks[1]),"input_digest")
    refuse("other_mask_same_tile_bytes",replace(verify(commands[1],pins[0]),"--bundle",bundles[0]),
           "lineage_replay")
    refuse("missing_mask",replace(candidate,"--edits",root/"missing.bin"),"unreadable_input")
    stale = root/"stale"
    p = subprocess.run([tools.control,"edited",work/"2.ply",stale,"0"],check=True,
                       capture_output=True,timeout=30)
    key = p.stdout.decode("ascii").strip()
    path = stale/".gsw"/"point-edits"/(key+".bin")
    refuse("same_count_foreign_mask",replace(replace(candidate,"--edits",path),"--edits-sha256",key),
           "edits_mismatch")
    refuse("same_ply_foreign_source",replace(candidate,"--e57",other),"source_digest")
    refuse("replaced_source_pin",replace(replace(candidate,"--e57",other),"--source-sha256",sha(other)),
           "receipt_mismatch")
    refuse("missing_receipt",replace(candidate,"--receipt",root/"missing.jsonl"),"unreadable_input")
    wrong = root/"s2.jsonl"
    refuse("other_station_ledger",replace(replace(candidate,"--receipt",wrong),
                                        "--receipt-sha256",sha(wrong)),"receipt_mismatch")
    refuse("no_lineage_pin",[first[0],"crop-verify",*first[2:]],"lineage_pin_policy")
    refuse("wrong_lineage_pin",replace(check,"--lineage-sha256",pins[1]),"lineage_digest")
    refuse("old_target",first,"output_exists")
    refuse("changed_grid",replace(check,"--grid","1,1,1"),"lineage_replay")
    refuse("empty_selection",replace(candidate,"--bounds","7,0,1,9,0,1"),"native_crop_failed")
    for change,code in [("manifest","bundle_mismatch"),("reordered_tile","bundle_mismatch"),
                        ("swapped_rows","bundle_mismatch"),("missing_rows","bundle_inventory"),
                        ("replaced_index","lineage_digest")]:
        target = root/change
        if change == "missing_rows":
            shutil.copytree(bundles[0],target,ignore=shutil.ignore_patterns("*.rows.jsonl"))
        else:
            shutil.copytree(bundles[0],target)
        if change == "manifest":
            (target/"crop.json").write_bytes((plain/"crop.json").read_bytes())
        elif change == "reordered_tile":
            tile = target/maps[0][0]["file"]
            head,body = tile.read_bytes().split(b"end_header\n",1)
            assert len(body) == 48
            tile.write_bytes(head+b"end_header\n"+body[24:]+body[:24])
        elif change == "swapped_rows":
            name = maps[0][0]["rows"]
            (target/name).write_bytes((bundles[1]/name).read_bytes())
        elif change == "replaced_index":
            (target/"lineage.json").write_bytes((bundles[1]/"lineage.json").read_bytes())
        before = {p:identity(p) for p in target.iterdir()}
        refuse(change,replace(check,"--bundle",target),code)
        assert all(identity(p) == v for p,v in before.items())
    assert run(candidate)["lineageSha256"] == pins[0]
    assert not list(root.glob(".gsw-structure-crop-*"))
    assert all(identity(p) == v for p,v in (inputs|protected).items())
    return dict(verified_bundles=7,relative=relative,unmasked_grid_counts=[3,3],masked_grid_counts=[2,3],
                other_station_counts=cases,outside_count=2,identical_native_outputs_with_opposite_masks=True,
                distinct_provenance=True,unchanged_inputs_and_existing_outputs=True,
                refusals=rejected,deterministic_retry=True,unmasked_lineage_sha256=unedited_pin)


def interrupt(args, race, *, cwd=None):
    dest = args[-1] if cwd is None else cwd/args[-1]
    with subprocess.Popen(args,cwd=cwd,stdout=subprocess.PIPE,stderr=subprocess.PIPE) as p:
        deadline = time.monotonic()+90
        while time.monotonic() < deadline and p.poll() is None:
            # Observe only an isolated synthetic output parent. The native crop
            # already exists privately, while its structural stream is pending.
            if any(dest.parent.glob(".gsw-structure-crop-*/tiles/crop.json")):
                if race:
                    dest.mkdir()
                    marker = dest/"marker"
                    marker.write_bytes(b"occupied")
                    original = identity(marker)
                else:
                    p.send_signal(signal.SIGINT)
                break
            time.sleep(.002)
        else:
            raise AssertionError("native crop staging not observed")
        stdout,stderr = p.communicate(timeout=90)
        assert not stdout and not list(dest.parent.glob(".gsw-structure-crop-*"))
        if race:
            assert p.returncode == 2 and json.loads(stderr)["code"] == "output_exists"
            assert list(dest.iterdir()) == [marker] and identity(marker) == original
        else:
            assert p.returncode == 130 and json.loads(stderr)["code"] == "cancelled"
            assert not dest.exists()
        return p.returncode


def pump(tools, root):
    source = tools.pump.resolve(strict=True)
    before = identity(source)
    assert before[:2] == (qa.PUMP,8131584) and source.name == "pumpARowColumnIndex3ReturnIndex.e57"
    work = root/"native"
    subprocess.run([tools.fixture,source,work],check=True,timeout=90)
    ply,ledger = work/"1.ply", root/"station.jsonl"
    # Fixed independent RC136 receipt and PLY identities for the published file.
    assert sha(ply) == "34df9eda4cf3ded71068a9364dabb856dd4be96a1de388b4a1511ae429211fdb"
    base = create_station(tools,source,ply,1,ledger)
    assert sha(ledger) == "60f22a8625d5791d18c7a7b6fe94dae7c4b89e4b46a2efa31801d2354de2c188"
    full = [identity(ply),identity(ledger)]

    def points():
        with ply.open("rb") as f:
            for _ in range(32):
                if f.readline() == b"end_header\n":
                    break
            else:
                raise AssertionError("working header")
            for _ in range(465603):
                yield struct.unpack("<3d38x",f.read(62))
            assert not f.read(1)

    # Same closed order-statistic box as RC134. Do not print bounds or rows.
    smallest = heapq.nsmallest(465603//100 + 1, (v[0] for v in points()))
    lo,hi = [float("inf")]*3,[float("-inf")]*3
    for xyz in points():
        for i,x in enumerate(xyz):
            lo[i] = min(lo[i],x)
            hi[i] = max(hi[i],x)
    hi[0] = smallest[-1]
    region = ["--bounds",",".join(format(x,".17g") for x in (*lo,*hi))]
    original = cli(tools,ply,root/"control",region)
    cmd = [*base,*region,"--no-edits","--bundle",root/"crop"]
    cancel = interrupt(cmd,False)
    collision = interrupt([*cmd[:-1],root/"competing"],True)
    records,_,_ = qa.pump_rows(source)
    expected = [r for xyz,r in zip(points(),records,strict=True)
                if all(lo[i] <= xyz[i] <= hi[i] for i in range(3))]
    by_return = [sum(r[4] == i for r in expected) for i in range(3)]
    assert len(expected) == 4657 and by_return == [914,1530,2213]
    pin = accept(cmd,original,{0:expected})
    subdir = Path("測定 数据")
    (root/subdir).mkdir()
    relative = replace(cmd, "--bundle", subdir/"retry 結果")
    rel_cancel = interrupt(relative, False, cwd=root)
    rel_race = interrupt([*relative[:-1], subdir/"competing"], True, cwd=root)
    assert run(relative, cwd=root)["lineageSha256"] == pin
    assert run(verify(relative,pin), cwd=root)["status"] == "verified"
    assert not list((root/subdir).glob(".gsw-structure-crop-*"))
    assert identity(source) == before and [identity(ply),identity(ledger)] == full
    return dict(source_sha256=before[0],station_ply_sha256=full[0][0],station_receipt_sha256=full[1][0],
                station_vertices=465603,retained=len(expected),per_return=by_return,
                compared_with_independent_bitstreams=True,unchanged_inputs=True,
                identical_native_crop_and_manifest=True,verified_lineage_sha256=pin,
                cancellation_after_native_crop_exit=cancel,publication_race_exit=collision,retry=True,
                relative_cancel_exit=rel_cancel,relative_publication_race_exit=rel_race,
                relative_retry_verified=True)


def main():
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    for item in ("exe","fixture","control"):
        parser.add_argument("--"+item,type=Path,required=True)
    parser.add_argument("--pump",type=Path)
    tools = parser.parse_args()
    for k in ("exe","fixture","control"):
        setattr(tools,k,getattr(tools,k).resolve(strict=True))
    os.umask(0o077)
    with tempfile.TemporaryDirectory(prefix="gsw-crop-proof-") as temp:
        os.environ["TMPDIR"] = temp
        root = Path(temp)
        result = dict(executable_sha256=sha(tools.exe))
        if tools.pump:
            result["pump"] = pump(tools,root)
        else:
            result["synthetic"] = synthetic(tools,root)
        print(json.dumps(result,indent=2))


if __name__ == "__main__":
    main()
