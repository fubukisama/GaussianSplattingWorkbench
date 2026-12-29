"""Crop-at-creation acceptance. Only aggregate results are printed.
Optional Pump.ptx test data © Copyright 2008, Carnahan-Proctor and Cross, Inc.
https://e57-3d-imgfmt.sourceforge.net/data.html sections 7 and 17. No data included.
"""
import argparse
import contextlib
import heapq
import math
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


def run(args, error=None):
    proc = subprocess.run(args, capture_output=True, timeout=100)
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
    assert meta["schema"] == "gsw.ptx_crop/1" and meta["cropManifestSha256"] == sha(output/"crop.json")
    assert meta["stationReceiptSha256"] == args[args.index("--receipt-sha256")+1]
    assert meta["station"]["sourceSha256"] == args[args.index("--source-sha256")+1]
    assert meta["station"]["plySha256"] == args[args.index("--ply-sha256")+1]
    mask = "--edits" in args
    assert meta["edits"] == ("GSWEDIT1" if mask else "none")
    assert meta["editRecordSha256"] == (args[args.index("--edits-sha256")+1] if mask else None)
    assert meta["selection"]["deletedVertices"] == int(mask)
    station = meta["station"]
    assert station["station1"] == int(args[args.index("--station")+1])
    assert station["rowIndex"] is None and station["columnIndex"] is None
    manifest = json.loads((output/"crop.json").read_bytes())
    for k in ("boundsMin", "boundsMax", "grid", "outside", "sourcePoints", "keptPoints"):
        assert manifest[k] == meta["selection"][k]
    full = args[args.index("--ply")+1]
    stride = 90 if station["sourceFields"] == 7 else 62
    with full.open("rb") as source:
        start = ply_header(source)
    assert [part["cell"] for part in meta["parts"]] == list(expected)
    assert len(meta["parts"]) == status["parts"] == len(expected)
    assert sum(map(len, expected.values())) == status["keptPoints"]
    for part in meta["parts"]:
        side = output/part["rows"]
        assert sha(side) == part["rowsSha256"] and sha(output/part["file"]) == part["fileSha256"]
        rows = expected[part["cell"]]
        assert len(rows) == part["count"]
        with side.open("rb") as f, (output/part["file"]).open("rb") as tile, full.open("rb") as source:
            ply_header(tile)
            last = -1
            for i, (raw, row) in enumerate(zip(f, rows, strict=True)):
                assert json.loads(raw) == row, f"provenance row mismatch at local ordinal {i}"
                source.seek(start + row[1]*stride)
                data = tile.read(stride)
                assert data == source.read(stride) and len(data) == stride
                assert row[2:5] == [None, None, "kept"] and row[0] > last
                assert int.from_bytes(data[-4:], "little") == row[0]
                last = row[0]
            assert not tile.read(1)
    return pin


def cli(tools, ply, control, region):
    assert run([tools.control, "--crop-point-cloud", ply, control, *region])["ok"]
    return control


def ply_header(f):
    last = b""
    for _ in range(32):
        b = f.readline()
        if b == b"end_header\n":
            assert last == b"property uint ptx_cell\n"
            return f.tell()
        last = b
    raise AssertionError("working header")


def synthetic(tools, root):
    work = root/"格位 検証"
    work.mkdir()
    source = work/"多站 試験.ptx"
    pose = "41 5 15\n0 -1 0\n1 0 0\n0 0 1\n"
    turn = "0 1 0 0\n-1 0 0 0\n0 0 1 0\n10 -1 0 1\n"
    unit = "1 0 0 0\n0 1 0 0\n0 0 1 0\n0 0 0 1\n"
    first = ("4\n2\n" + pose + turn +
             "1 8 1 0 0 0 0\n0 0 0 .5 0 0 0\n1 8 1 0 0 0 0\n1 7 1 .25 0 1 2\n"
             "1 6 1 .5 2 0 1\n0 0 0 0 1 0 1\n1 5 1 .75 1 1 1\n1 4 1 1 2 2 2\n")
    third = ("2\n4\n" + pose + unit +
             "0 0 0 0\n2 0 1 0\n2 0 1 0\n3 0 1 .25\n4 0 1 .5\n5 0 1 .75\n6 0 1 1\n0 0 0 .5\n")
    source.write_bytes((first + first + third.rstrip()).replace("\n","\r\n").encode())
    inputs = {source: identity(source)}
    bases = []
    for n in (1,2,3):
        p, ledger = work/f"{n}.ply", work/f"{n}.jsonl"
        subprocess.run([tools.fixture,source,str(n),p], check=True, timeout=30)
        bases.append(create_station(tools,source,p,n,ledger))
        inputs[p], inputs[ledger] = identity(p), identity(ledger)
    base, ply = bases[0], work/"1.ply"
    grid = ["--bounds","2,0,1,6,0,1","--grid","2,1,1"]
    # Two indistinguishable observations at the lower bound, an included
    # interior plane at x=4 and the closed upper bound at x=6.
    rows = [[cell, i, None, None, "kept", i < 2, i < 2] for i,cell in enumerate((0,2,3,4,6,7))]
    header, body = ply.read_bytes().split(b"end_header\n",1)
    assert body[:86] == body[90:176] and body[86:90] != body[176:180]
    assert body == (work/"2.ply").read_bytes().split(b"end_header\n",1)[1]
    assert [struct.unpack_from("<3d",body,i*90) for i in range(6)] == [(x,0,1) for x in (2,2,3,4,5,6)]
    left, right = rows[:3],rows[3:]
    plain = root/"no edits"
    old = cli(tools,ply,root/"old",grid)
    direct = [*base,*grid,"--no-edits","--bundle",plain]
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
    # Compared to E57, a PTX tile actually retains the original cell.
    # Opposite deletions: same ordinary manifest, different cell bytes.
    assert sha(controls[0]/"crop.json") == sha(controls[1]/"crop.json")
    assert len(set(pins)) == 2
    maps = [json.loads((d/"lineage.json").read_bytes())["parts"] for d in bundles]
    assert maps[0][0]["rowsSha256"] != maps[1][0]["rowsSha256"]
    assert maps[0][0]["fileSha256"] != maps[1][0]["fileSha256"]
    assert maps[0][1] == maps[1][1]
    other_control = cli(tools,work/"2.ply",root/"control-2",grid)
    accept([*bases[1],*grid,"--no-edits","--bundle",root/"s2"],other_control,{0:left,1:right})
    raw = [[i+1,i,None,None,"kept",i<2,None] for i in range(6)]
    accept([*bases[2],*grid,"--no-edits","--bundle",root/"s3"],
           cli(tools,work/"3.ply",root/"control-3",grid),{0:raw[:3],1:raw[3:]})
    outside = ["--bounds","2,0,1,4,0,1","--outside"]
    out_control = cli(tools,ply,root/"outside-native",outside)
    out_base = [*base,*outside,"--no-edits","--bundle",root/"outside"]
    out_pin = accept(out_base,out_control,{0:rows[4:]})
    # An edit outside the selection leaves *all* ordinary crop files equal.
    excluded = [*base,*outside,"--edits",masks[0],"--edits-sha256",sha(masks[0]),
                "--bundle",root/"outside-edited"]
    excluded_pin = accept(excluded,out_control,{0:rows[4:]})
    assert out_pin != excluded_pin

    protected = {p:identity(p) for d in [plain,*bundles,*controls,old,other_control,out_base[-1],excluded[-1]] for p in d.iterdir()}
    rejected = []
    fresh = root/"retry"
    def refuse(label,cmd,code):
        run(cmd,code)
        assert not fresh.exists()
        rejected.append(label)

    first = commands[0]
    candidate = replace(first,"--bundle",fresh)
    check = verify(first,pins[0])
    refuse("legacy_crop_no_mask_identity",replace(check,"--bundle",controls[0]),"missing_lineage")
    refuse("no_edit_choice",[*base,*grid,"--bundle",fresh],"edit_policy_required")
    refuse("both_edit_choices",[*candidate,"--no-edits"],"edit_policy_required")
    refuse("swapped_mask",replace(candidate,"--edits",masks[1]),"input_digest")
    refuse("other_mask_same_tile_bytes",replace(verify(excluded,out_pin),"--bundle",out_base[-1]),
           "lineage_replay")
    refuse("missing_mask",replace(candidate,"--edits",root/"missing.bin"),"unreadable_input")
    stale = root/"stale"
    p = subprocess.run([tools.control,"edited",work/"2.ply",stale,"0"],check=True,
                       capture_output=True,timeout=30)
    key = p.stdout.decode("ascii").strip()
    path = stale/".gsw"/"point-edits"/(key+".bin")
    refuse("same_count_foreign_mask",replace(replace(candidate,"--edits",path),"--edits-sha256",key),
           "edits_mismatch")
    refuse("wrong_source_pin",replace(candidate,"--source-sha256","0"*64),"source_digest")
    refuse("wrong_ply_pin",replace(candidate,"--ply-sha256","0"*64),"input_digest")
    refuse("wrong_receipt_pin",replace(candidate,"--receipt-sha256","0"*64),"input_digest")
    refuse("wrong_station_same_payload",replace(candidate,"--station","2"),"station_ply_mismatch")
    refuse("no_full_receipt",replace(candidate,"--receipt",work/"absent.jsonl"),"unreadable_input")
    wrong = work/"2.jsonl"
    refuse("station_receipt_swap",replace(replace(candidate,"--receipt",wrong),
                                         "--receipt-sha256",sha(wrong)),"receipt_mismatch")
    for label, changed in (
        ("missing_cell",header.replace(b"uint ptx_cell",b"uint test_id")+b"end_header\n"+body),
        ("duplicate_cell",header+b"end_header\n"+body[:176]+body[86:90]+body[180:]),
        ("hole_cell",header+b"end_header\n"+body[:86]+(1).to_bytes(4,"little")+body[90:]),
        ("wrong_station_header",(work/"2.ply").read_bytes()),
    ):
        modified = work/(label+".ply")
        modified.write_bytes(changed)
        inputs[modified] = identity(modified)
        refuse(label,replace(replace(candidate,"--ply",modified),"--ply-sha256",sha(modified)),
               "station_ply_mismatch")
    refuse("no_lineage_pin",[first[0],"crop-verify",*first[2:]],"lineage_pin_policy")
    refuse("wrong_lineage_pin",replace(check,"--lineage-sha256",pins[1]),"lineage_digest")
    refuse("old_target",first,"output_exists")
    refuse("changed_grid",replace(check,"--grid","1,1,1"),"lineage_replay")
    refuse("empty_selection",replace(candidate,"--bounds","7,0,1,9,0,1"),"native_crop_failed")
    for change,code in [("manifest","bundle_mismatch"),("reordered_tile","bundle_mismatch"),
                        ("replicated_cell","bundle_mismatch"),("different_station_tile","bundle_mismatch"),
                        ("swapped_rows","bundle_mismatch"),("missing_rows","bundle_inventory"),
                        ("extra_file","bundle_inventory"),("replaced_index","lineage_digest")]:
        target = root/change
        if change == "missing_rows":
            shutil.copytree(bundles[0],target,ignore=shutil.ignore_patterns("*.rows.jsonl"))
        else:
            shutil.copytree(bundles[0],target)
        if change == "manifest":
            (target/"crop.json").write_bytes((plain/"crop.json").read_bytes())
        elif change in ("reordered_tile","replicated_cell","different_station_tile"):
            tile = target/maps[0][0]["file"]
            head,part = tile.read_bytes().split(b"end_header\n",1)
            assert len(part) == 180
            if change == "reordered_tile":
                part = part[90:]+part[:90]
            elif change == "replicated_cell":
                part = part[:176]+part[86:90]
            else:
                # Same vertex count and body in the second station, different station metadata.
                other_head,other_body=(stale/"control"/tile.name).read_bytes().split(b"end_header\n",1)
                assert part == other_body and head != other_head
                head = other_head
            tile.write_bytes(head+b"end_header\n"+part)
        elif change == "swapped_rows":
            name = maps[0][0]["rows"]
            (target/name).write_bytes((bundles[1]/name).read_bytes())
        elif change == "extra_file":
            (target/"extra").write_bytes(b"unlisted")
        elif change == "replaced_index":
            (target/"lineage.json").write_bytes((bundles[1]/"lineage.json").read_bytes())
        before = {p:identity(p) for p in target.iterdir()}
        refuse(change,replace(check,"--bundle",target),code)
        assert all(identity(p) == v for p,v in before.items())
    # The native worker requires absolute staging paths even when a user
    # supplies a relative destination. Retry in the same private directory.
    with contextlib.chdir(root):
        relative = replace(candidate,"--bundle",Path("retry"))
        assert accept(relative,controls[0],{0:left[1:],1:right}) == pins[0]
    assert not list(root.glob(".gsw-structure-crop-*"))
    assert all(identity(p) == v for p,v in (inputs|protected).items())

    # SIGINT and an occupied directory after crop.json exists, before publication.
    large = work/"cancellation.ptx"
    large.write_bytes(("1\n96000\n"+pose+unit+"2 0 1 0\n"*96000).encode())
    full,ledger = work/"large.ply", work/"large.jsonl"
    subprocess.run([tools.fixture,large,"1",full],check=True,timeout=30)
    args = [*create_station(tools,large,full,1,ledger),*grid,"--no-edits","--bundle",root/"cancel"]
    held = [identity(p) for p in (large,full,ledger)]
    cancel = interrupt(args,False)
    race = interrupt([*args[:-1],root/"competing"],True)
    created = run(args)
    verified = run(verify(args,created["lineageSha256"]))
    assert verified == dict(created,status="verified") and verified["keptPoints"] == 96000
    assert held == [identity(p) for p in (large,full,ledger)]
    assert not list(root.glob(".gsw-structure-crop-*"))
    return dict(distinct_small_bundles=7, unmasked_grid_counts=[3,3], masked_grid_counts=[2,3],
                alternate_station_counts=[6,6], outside_count=2, same_manifest_opposite_deletions=True,
                different_tile_cells=True, identical_native_crop_when_edit_excluded=True,
                distinct_lineage_when_edit_excluded=True, unchanged_inputs_and_existing_outputs=True,
                refused_exit_2=rejected, relative_target_retry_verified=True, cancel_after_native_crop_exit=cancel,
                concurrent_directory_exit=race, retry_after_cancel_verified=verified["keptPoints"])


def interrupt(args, race):
    dest = args[-1]
    with subprocess.Popen(args,stdout=subprocess.PIPE,stderr=subprocess.PIPE) as p:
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
    assert before[:2] == (qa.PUMP,94464444)
    ply, ledger = root/"pump4.ply", root/"station.jsonl"
    subprocess.run([tools.fixture,source,"4",ply],check=True,timeout=90)
    assert sha(ply) == tools.pump_ply_sha256
    base = create_station(tools,source,ply,4,ledger)
    assert sha(ledger) == tools.pump_receipt_sha256
    full = [identity(ply),identity(ledger)]

    # Derive the selection independently from PTX records, not from the
    # receipt or tile. Do not log bounds, coordinates, or per-point records.
    def points():
        with source.open("rb") as f:
            for _ in range(3):
                n = int(f.readline()) * int(f.readline())
                for _ in range(n+8):
                    assert f.readline()
            assert (int(f.readline()),int(f.readline())) == (190,1358)
            for _ in range(4):
                assert f.readline()
            mat = [list(map(float,f.readline().split())) for _ in range(4)]
            verts = 0
            for cell in range(258020):
                local = list(map(float,f.readline().split()))
                assert len(local) == 7
                if not any(local[:3]):
                    continue
                x = math.fsum([*(local[j]*mat[j][0] for j in range(3)),mat[3][0]])
                yield x, [cell,verts,None,None,"kept",local[3] == 0,not any(local[4:])]
                verts += 1
            assert verts == 118053

    # Select a closed box with the dividing plane strictly between observations.
    n = 118053//100
    first = heapq.nsmallest(n+1, (x for x,_ in points()))
    assert first[-1]-first[-2] > 1e-10
    limit = (first[-1]+first[-2]) / 2
    region = ["--bounds",f"-1e9,-1e9,-1e9,{limit:.17g},1e9,1e9"]
    expected = [row for x,row in points() if x <= limit]
    assert len(expected) == n and len({row[0] for row in expected}) == n
    original = cli(tools,ply,root/"ordinary",region)
    cmd = [*base,*region,"--no-edits","--bundle",root/"crop"]
    pin = accept(cmd,original,{0:expected})
    assert identity(source) == before and full == [identity(ply),identity(ledger)]
    assert not list(root.glob(".gsw-structure-crop-*"))
    return dict(source_sha256=before[0],station_ply_sha256=full[0][0],station_receipt_sha256=full[1][0],
                station=4, station_slots=258020, station_vertices=118053, missing=139967,
                retained=len(expected), native_manifest_and_ply_equal=True, unchanged_inputs=True,
                raw_source_cells_checked=n, independently_selected=True, lineage_sha256=pin)


def main():
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    for item in ("exe","fixture","control"):
        parser.add_argument("--"+item,type=Path,required=True)
    parser.add_argument("--pump",type=Path)
    parser.add_argument("--pump-ply-sha256")
    parser.add_argument("--pump-receipt-sha256")
    tools = parser.parse_args()
    if tools.pump and not (tools.pump_ply_sha256 and tools.pump_receipt_sha256):
        parser.error("Supply both previous local station 4 SHA-256 pins.")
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
