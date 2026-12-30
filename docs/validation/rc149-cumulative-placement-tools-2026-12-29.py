# Synthetic Linux CPU integration. Uses executables from explicitly selected builds only.
import argparse
import importlib.util
import json
import os
from pathlib import Path
import tempfile

HERE = Path(__file__).resolve().parent


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    obj = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(obj)
    return obj


qa = module("station_controls", HERE / "rc143-structured-tools-2026-12-29.py")
command, sha, identity = qa.command, qa.sha, qa.identity


def files(folder):
    return {p.name: p.read_bytes() for p in sorted(folder.iterdir())}


def check_layer(app, src, folder, drop, public):
    # The application worker uses a sequential bitmap, the optional tool a
    # bound GSWEDIT1 record. The test supplies the same explicit deletion.
    folder.mkdir()
    spool = folder / "cloud-crop-spool-test"
    spool.mkdir()
    if drop is not None:
        (folder / "mask.bits").write_bytes(bytes([1 << drop]))
    req = dict(schema="gsw.crop_request/1", source=str(src), survey={},
               low=[2, 0, 1], high=[6, 0, 1], grid=[2, 1, 1], outside=False,
               maskBits=0 if drop is None else 6, prepareLayers=True, spool=str(spool),
               language="en_US", editSourceSha256="" if drop is None else sha(src),
               loadedBytes=src.stat().st_size, loadedModifiedMs=-1)
    (folder / "request.json").write_text(json.dumps(req), encoding="utf8")
    command(app, "--internal-cloud-crop", folder, cwd=folder)
    reply = json.loads((folder / "result.json").read_bytes())
    assert reply["ok"] and reply["schema"] == "gsw.crop_response/1"
    manifest = reply["manifest"]
    bounds = [tile.pop("placementBounds") for tile in manifest["tiles"]]
    assert bounds == [[[2, 0, 1], [2, 0, 1], [3, 0, 1]],
                      [[4, 0, 1], [4, 0, 1], [6, 0, 1]]]
    assert manifest == json.loads(public["crop.json"])
    assert files(folder / "tiles") == public
    return bounds


def compare(fmt, pair, builds, app, root):
    new, full, ledger, held = pair[fmt]
    old = builds["old"] / f"gsw-{fmt}-structure"
    control = builds["on"] / "crop_control"
    ply = full[full.index("--ply") + 1]
    selection = ["--bounds", "2,0,1,6,0,1", "--grid", "2,1,1"]
    args = [*full, "--receipt", ledger, "--receipt-sha256", sha(ledger), *selection]
    report = []
    for drop in (None, 0, 1):
        tag = fmt + ("-full" if drop is None else f"-drop{drop}")
        work = root / tag
        work.mkdir()
        if drop is None:
            edits = ["--no-edits"]
            plain = work / "ordinary"
            command(app, "--crop-point-cloud", ply, plain, *selection, cwd=work)
        else:
            stage = work / "edit"
            key = command(control, "edited", ply, stage, str(drop), cwd=work).decode().strip()
            mask = stage / ".gsw" / "point-edits" / (key + ".bin")
            assert sha(mask) == key
            held[mask] = identity(mask)
            edits = ["--edits", mask, "--edits-sha256", key]
            plain = stage / "control"
        public = files(plain)
        bounds = check_layer(app, ply, work / "cloud-crop-layer", drop, public)
        respective = []
        for exe, other, label in ((old, new, "old"), (new, old, "new")):
            dest = work / label
            inputs = [*args, *edits, "--bundle", dest]
            stdout = command(exe, "crop-create", *inputs, cwd=work)
            created = json.loads(stdout)
            assert created["keptPoints"] == (6 if drop is None else 5)
            pin = sha(dest / "lineage.json")
            assert created["lineageSha256"] == pin and created["parts"] == 2
            bundle = files(dest)
            assert all(bundle[k] == v for k, v in public.items())
            assert len(bundle) == 6 and all(b"placementBounds" not in v for v in bundle.values())
            record = json.loads(bundle["lineage.json"])
            assert record["stationReceiptSha256"] == sha(ledger)
            assert record["cropManifestSha256"] == sha(plain / "crop.json")
            for part in record["parts"]:
                assert part["rowsSha256"] == sha(dest / part["rows"])
                assert part["fileSha256"] == sha(dest / part["file"])
            existing = {p: identity(p) for p in dest.iterdir()}
            replay = command(other, "crop-verify", *inputs, "--lineage-sha256", pin, cwd=work)
            assert json.loads(replay) == dict(created, status="verified")
            assert command(exe, "crop-create", *inputs, cwd=work, expected=2) == "output_exists"
            assert existing == {p: identity(p) for p in dest.iterdir()}
            respective.append((bundle, stdout, replay))
        assert respective[0] == respective[1]
        assert all(identity(p) == initial for p, initial in held.items())
        report.append(dict(deletedIndex=drop, crossReplay=2, overwriteRefusals=2,
                           byteIdentical={p.name: sha(p) for p in sorted(dest.iterdir())},
                           privateBounds=bounds, publicManifestAndTilesEqual=True))
    left, right = [r["byteIdentical"] for r in report[1:]]
    assert left["lineage.json"] != right["lineage.json"]
    assert left["crop.json"] == right["crop.json"]
    assert (left["tile_0_0_0.ply"] == right["tile_0_0_0.ply"]) == (fmt == "e57")
    return dict(receipt=sha(ledger), stationPLY=sha(ply), cases=report)


def e57_late_cancel(folder, writer, root):
    check = module("e57_crop_tests", HERE.parents[1] / "scripts/e57_provenance/test_crop.py")
    exe = folder / "gsw-e57-structure"
    command(writer, root / "grid", cwd=root)
    src = root / "grid/grid.e57"
    command(folder / "structure_fixture", src, root / "grid-station", cwd=root)
    ply = root / "grid-station/1.ply"
    ledger = root / "grid-receipt.jsonl"
    cmd = check.qa.command(exe, src, ply, 1, ledger)
    answer = check.qa.invoke(cmd)
    assert answer["vertices"] == 8192 and answer["receiptSha256"] == sha(ledger)
    held = {p: identity(p) for p in (src, ply, ledger)}
    args = [exe, "crop-create", *cmd[2:], "--receipt-sha256", sha(ledger),
            "--bounds", "0,0,1,127,63,1", "--grid", "2,1,1", "--no-edits", "--bundle", root / "retry"]
    cancel = check.interrupt(args, False)
    race = check.interrupt([*args[:-1], root / "occupied"], True)
    new = check.run(args)
    assert check.run(check.verify(args, new["lineageSha256"])) == dict(new, status="verified")
    assert new["keptPoints"] == 8192 and new["parts"] == 2
    assert all(identity(p) == before for p, before in held.items())
    assert not list(root.glob(".gsw-structure-crop-*"))
    return dict(afterPrivateManifest=cancel, occupiedDuringPublication=race, verifiedRetry=8192)


def main():
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser()
    for k in ("build-root", "app", "writer"):
        parser.add_argument("--" + k, type=Path, required=True)
    args = parser.parse_args()
    builds = {fmt: {v: (args.build_root / f"build-{fmt}-{v}").resolve(strict=True)
                    for v in ("old", "off", "on")} for fmt in ("e57", "ptx")}
    with tempfile.TemporaryDirectory(prefix="rc149-") as tmp:
        root = Path(tmp).resolve()
        os.environ["TMPDIR"] = str(root)
        pair = {fmt: qa.station(fmt, b["old"], b["off"], b["on"], root)
                for fmt, b in builds.items()}
        result = {}
        for fmt, folders in builds.items():
            compatibility = qa.crop(fmt, pair, root)
            assert compatibility["relative_bundle_result"] == "identical"
            result[fmt] = dict(stationAndRefusals=compatibility,
                               cross=compare(fmt, pair, folders, args.app.resolve(strict=True), root))
        result["e57LateCancel"] = e57_late_cancel(builds["e57"]["on"], args.writer.resolve(strict=True), root)
        print(json.dumps(result, indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
