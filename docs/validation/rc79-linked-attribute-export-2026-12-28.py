"""Exercise the real CLI using only fresh native snapshots and synthetic CSVs."""
import csv
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


PROBE, PRIOR, TOOL = [Path(p).resolve() for p in sys.argv[1:]]
OLD = [sys.executable, "-B", PRIOR]
NEW = [sys.executable, "-B", TOOL]


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def run(cmd, error=None):
    p = subprocess.run(cmd, capture_output=True, timeout=45)
    if error:
        assert p.returncode == (130 if error == "cancelled" else 1) and not p.stdout, p.stdout
        result = json.loads(p.stderr)
        assert result["error"] == error, result
        return
    assert p.returncode == 0, p.stderr
    return json.loads(p.stdout)


def prepare(root, count):
    # Both layers have the same mapping, size and measurement ranges. Only XYZ differs.
    original = root / "source"
    original.mkdir()
    work = root / "workspaces"
    os.environ["GSW_UNTITLED_ROOT"] = str(work)
    os.environ["TMPDIR"] = str(root)
    rows = ["X[mm],Y[mm],Z[mm],R,G,B,text_color_valid,intensity,intensity_valid"]
    for i in range(count):
        tail = {0: "0,0,0,1,0,1", 2: "0,0,0,0,-9999,0", 3: "15,NA,0,0,NA,0"}.get(
            i, "47921,65535,0,1,123.12345678901234,1")
        rows.append(f"{i},0,0,{tail}")
    for stem in ("second", "first"):
        (original / (stem + ".csv")).write_text("\n".join(rows) + "\n", encoding="ascii")
        rows[1] = rows[1].replace("0,0,0,", "9,0,0,", 1)
    state = run([PROBE, original])
    live = json.loads((original / "legacy.gsw").read_bytes())
    selected = live["sceneCollection"]["objects"][1]
    assert "snapshotPlyIdentity" not in live and "pointEditKey" not in selected
    assert selected["id"] == state["layer"]
    assert selected["textCloud"]["sourceSha256"] == sha(original / "second.csv") != sha(original / "second.ply")
    for name in ("legacy.snapshot.json", "edited.snapshot.json", "selected.bin", "legacy.gsw"):
        shutil.copyfile(original / name, root / name)
    for stem in ("first", "second"):
        directory = root / stem
        directory.mkdir()
        shutil.copyfile(original / (stem + ".ply"), directory / "points.ply")
    assert (root / "first/points.ply").stat().st_size == (root / "second/points.ply").stat().st_size
    assert sha(root / "first/points.ply") != sha(root / "second/points.ply")
    # Make both the linked working tree and temporary portable sessions unavailable.
    original.rename(root / "保留 元データ")
    work.rename(root / "保留 sessions")
    assert not original.exists() and not work.exists()
    return state


def small(root):
    state = prepare(root, 10)
    layer = state["layer"]
    old, edited = root / "legacy.snapshot.json", root / "edited.snapshot.json"
    working, wrong = root / "second/points.ply", root / "first/points.ply"
    edit = root / "selected.bin"
    baseline = root / "保留 元データ"
    inputs = {p: sha(p) for p in root.rglob("*") if p.is_file()}
    files = {}
    for name, snap, pkg, key in (("history", old, "copy.gsw", None),
                                 ("edited", edited, "edited.gsw", state["key"])):
        portable = baseline / pkg
        listing = run(NEW + [snap, "--list"])
        assert listing["snapshot_id"] == state[name] and listing["source_scope"] == "saved_snapshot"
        assert listing["snapshot_sha256"] == sha(snap)
        entries = listing["text_layer_candidates"]
        assert len(entries) == 2 and entries[1]["layer_id"] == layer
        assert entries[1]["source_ply_sha256"] == sha(working) and entries[1]["point_edit_key"] == key
        flags = ["--layer-id", layer, "--output"]
        prior = root / (name + "-rc78.csv")
        original = run(OLD + [portable, *flags, prior])
        assert original == run(NEW + [portable, *flags, root / (name + "-portable.csv")])
        result = root / (name + "-移動 属性.csv")
        cmd = NEW + [snap, *flags, result, "--working-ply", working]
        receipt = run(cmd + (["--point-edits", edit] if key else []))
        assert {k: receipt[k] for k in original} == original
        assert receipt["snapshot_id"] == state[name] and receipt["snapshot_sha256"] == sha(snap)
        assert receipt["point_edit_key"] == key and receipt["source_scope"] == "saved_snapshot"
        assert result.read_bytes() == prior.read_bytes() == (root / (name + "-portable.csv")).read_bytes()
        rows = list(csv.DictReader(result.read_text("ascii").splitlines()))
        indices = [int(r["ply_index_0"]) for r in rows]
        assert indices == [i for i in range(10) if not key or i not in (1, 8)]
        assert rows[0]["intensity"] == "0" and rows[0]["text_color_valid"] == "1"
        assert rows[indices.index(2)]["intensity"] == "-9999" and rows[indices.index(2)]["intensity_valid"] == "0"
        assert rows[indices.index(3)]["text_green[0..65535]"] == "NA"
        files[name] = {"indices": indices, "csv_sha256": sha(result)}

    out = root / "retry.csv"
    checked = []

    def refuse(tag, code, snap=old, ply=working, mask=None, selected_id=layer, target=out, extra=()):
        cmd = NEW + [snap, "--layer-id", selected_id, "--output", target, *extra]
        if ply:
            cmd.extend(["--working-ply", ply])
        if mask:
            cmd.extend(["--point-edits", mask])
        before = {p: sha(p) for p in root.rglob("*") if p.is_file()}
        run(cmd, code)
        assert {p: sha(p) for p in root.rglob("*") if p.is_file()} == before
        assert not list(root.glob(".gsw-attrs-*")) and not out.exists()
        checked.append(tag)

    refuse("bare_linked", "legacy", root / "legacy.gsw")
    for suffix in (".gsw.json", ".json", ".gswjson"):
        alias = root / ("old" + suffix)
        shutil.copyfile(root / "legacy.gsw", alias)
        refuse("bare" + suffix, "legacy", alias)
    refuse("copy_override", "selection", baseline / "copy.gsw")
    refuse("wrong_same_name_same_size", "identity", ply=wrong)
    refuse("no_explicit_ply", "selection", ply=None)
    refuse("unknown_layer", "layer", selected_id="missing")
    refuse("unrequested_mask", "mask", mask=edit)
    refuse("required_mask", "mask", edited)
    refuse("missing_mask_file", "mask", edited, mask=root / "absent.bin")
    refuse("edited_wrong_ply", "identity", edited, wrong, edit)
    refuse("existing_destination", "output", target=root / "edited-portable.csv")
    refuse("missing_parent", "output", target=root / "absent/new.csv")
    flag = root / "stop"
    flag.touch()
    refuse("early_cancel", "cancelled", extra=("--cancel-file", flag))

    for tag, code in [("no_digest", "snapshot"), ("unknown_version", "snapshot"),
                      ("asset_order", "snapshot"), ("wrong_layer_binding", "snapshot"),
                      ("incomplete_assets", "snapshot"), ("duplicate_layer", "snapshot"),
                      ("missing_encoding", "mapping"), ("missing_mapping", "mapping"),
                      ("missing_edit_key", "snapshot"), ("other_bound_source", "edit")]:
        is_edit = tag in ("other_bound_source", "missing_edit_key")
        history = json.loads((edited if is_edit else old).read_bytes())
        project = history["project"]
        table = project["snapshotPlyIdentity"]
        entries = table["assets"]
        objects = project["sceneCollection"]["objects"]
        if tag == "no_digest":
            del project["snapshotPlyIdentity"]
        elif tag == "unknown_version":
            table["version"] = 2
        elif tag == "asset_order":
            entries.reverse()
        elif tag == "wrong_layer_binding":
            entries[1]["layerId"] = objects[0]["id"]
        elif tag == "incomplete_assets":
            entries.pop(0)
        elif tag == "duplicate_layer":
            objects[0]["id"] = layer
        elif tag == "missing_encoding":
            del objects[1]["textCloud"]["rgbMaximum"]
        elif tag == "missing_mapping":
            del objects[1]["textCloud"]["columnsZeroBased"]
        elif tag == "missing_edit_key":
            del objects[1]["pointEditKey"]
        else:
            entries[1]["sha256"] = sha(wrong)
        incomplete = root / (tag + ".snapshot.json")
        incomplete.write_text(json.dumps(history), encoding="utf-8")
        refuse(tag, code, incomplete, wrong if tag == "other_bound_source" else working, edit if is_edit else None)
    run(NEW + [old, "--layer-id", layer, "--working-ply", working, "--output", out])
    assert sha(out) == files["history"]["csv_sha256"]
    assert all(sha(p) == expected for p, expected in inputs.items())
    return {"matched_rc78_package": files, "no_publication": checked,
            "same_name_bytes": working.stat().st_size, "input_bytes_unchanged": True, "retry": True}


def stream(root):
    state = prepare(root, 32768)
    target = root / "capture.csv"
    marker = root / "stop"
    cmd = NEW + [root / "edited.snapshot.json", "--layer-id", state["layer"],
                 "--working-ply", root / "second/points.ply", "--point-edits", root / "selected.bin",
                 "--output", target]
    initial = {p: sha(p) for p in root.rglob("*") if p.is_file()}
    with subprocess.Popen(cmd + ["--cancel-file", marker], stdout=subprocess.PIPE, stderr=subprocess.PIPE) as p:
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline and p.poll() is None:
            if any(part.stat().st_size for part in root.glob(".gsw-attrs-*/rows.part")):
                marker.touch()
                break
            time.sleep(.001)
        stdout, stderr = p.communicate(timeout=30)
        assert not stdout and p.returncode == 130 and json.loads(stderr)["error"] == "cancelled"
    assert not target.exists() and not list(root.glob(".gsw-attrs-*"))
    result = run(cmd)
    assert result["exported_points"] == 32766
    assert all(sha(p) == expected for p, expected in initial.items())
    return {"input_points": 32768, "cancelled_while_writing": True, "retry_points": 32766}


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        small_dir, large_dir = root / "small", root / "stream"
        small_dir.mkdir()
        large_dir.mkdir()
        print(json.dumps({"native": small(small_dir), "stream": stream(large_dir)}, indent=2))
