# SPDX-License-Identifier: MIT
"""RC79 cumulative check. Only generated inputs and a fresh scratch directory."""
import csv
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import time

if not __debug__ or len(sys.argv) != 4:
    sys.exit("Use Python without -O: script.py HISTORY_PROBE RC78_CLI RC79_CLI")
qa = runpy.run_path(str(Path(__file__).with_name("rc79-linked-attribute-export-2026-12-28.py")))
new, old, run, sha = (qa[k] for k in ("NEW", "OLD", "run", "sha"))


def check(root):
    state = qa["prepare"](root, 32768)
    # Only copies of explicitly named files enter this folder. The native fixture
    # already moved the original workspace and its portable extraction sessions.
    folder = root / "単独 核对"
    folder.mkdir()
    snap, edits = folder / "历史 履歴.snapshot.json", folder / "削除 记录.bin"
    shutil.copyfile(root / "edited.snapshot.json", snap)
    shutil.copyfile(root / "selected.bin", edits)
    layers = [folder / "左.ply", folder / "右.ply"]
    for name, layer in zip(("first", "second"), layers):
        shutil.copyfile(root / name / "points.ply", layer)
    before = {p: sha(p) for p in root.rglob("*") if p.is_file()}
    data = json.loads(snap.read_bytes())
    listing = run(new + [snap, "--list"])
    left, right = listing["text_layer_candidates"]
    assert listing["snapshot_id"] == data["snapshotId"] == state["edited"]
    assert listing["snapshot_created_utc"] == data["createdUtc"]
    assert listing["snapshot_sha256"] == sha(snap)
    assert left["point_edit_key"] is None and right["point_edit_key"] == state["key"] == sha(edits)
    assert left["layer_id"] != right["layer_id"] == state["layer"]
    assert [left["source_ply_sha256"], right["source_ply_sha256"]] == list(map(sha, layers))
    assert layers[0].stat().st_size == layers[1].stat().st_size and sha(layers[0]) != sha(layers[1])
    selected = new + [snap, "--layer-id", right["layer_id"], "--working-ply", layers[1], "--point-edits", edits]
    same = folder / "same.csv"
    with subprocess.Popen(selected + ["--output", same], stdout=subprocess.PIPE, stderr=subprocess.PIPE) as job:
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline and job.poll() is None:
            if any(p.stat().st_size > 0 for p in folder.glob(".gsw-attrs-*/rows.part")):
                with same.open("xb") as out:
                    out.write(b"other export\n")
                break
            time.sleep(.001)
        stdout, stderr = job.communicate(timeout=35)
    assert job.returncode == 1 and not stdout and json.loads(stderr)["error"] == "output"
    assert same.read_bytes() == b"other export\n" and not list(folder.glob(".gsw-attrs-*"))
    portable = root / "保留 元データ" / "edited.gsw"
    results = []
    for i, (candidate, ply) in enumerate(zip((left, right), layers)):
        out = folder / f"new-{i}.csv"
        cmd = new + [snap, "--layer-id", candidate["layer_id"], "--working-ply", ply, "--output", out]
        # A mask for another layer is never inferred or accepted.
        run(cmd if i else cmd + ["--point-edits", edits], "mask")
        assert not out.exists()
        receipt = run(cmd + (["--point-edits", edits] if i else []))
        baseline = folder / f"prior-{i}.csv"
        previous = run(old + [portable, "--layer-id", candidate["layer_id"], "--output", baseline])
        assert receipt["source_scope"] == "saved_snapshot"
        for field in ("snapshot_id", "snapshot_created_utc", "snapshot_sha256"):
            assert receipt[field] == listing[field]
        assert receipt["point_edit_key"] == candidate["point_edit_key"]
        assert receipt["source_ply_sha256"] == sha(ply)
        assert {k: receipt[k] for k in previous} == previous
        assert out.read_bytes() == baseline.read_bytes()
        count = 0
        with out.open(encoding="ascii", newline="") as stream:
            for row in csv.DictReader(stream):
                expected = count + (int(count >= 1) + int(count >= 7) if i else 0)
                assert int(row["ply_index_0"]) == expected
                count += 1
        assert count == receipt["exported_points"] == (32766 if i else 32768)
        results.append({"kept": count, "matches_rc78": True, "csv_sha256": sha(out)})
    assert same.read_bytes() == b"other export\n" and not list(folder.glob(".gsw-attrs-*"))
    assert all(sha(p) == h for p, h in before.items())
    return dict(layers=results, layer_specific_mask_refusals=2, competing_file_preserved=True,
                original_input_bytes_unchanged=True, fresh_target_retry=True)


with tempfile.TemporaryDirectory() as work:
    print(json.dumps(check(Path(work).resolve()), indent=2))
