# SPDX-License-Identifier: MIT
"""Python 3.11+, assertions on. Supply RC79 history probe, RC91 mixed probe, RC86 writer and CLI."""
import base64
import csv
import hashlib
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import zipfile

if not __debug__ or len(sys.argv) != 5:
    raise SystemExit(__doc__)
writer = Path(sys.argv.pop(3)).resolve()
probe = Path(sys.argv[2]).resolve()
qa = runpy.run_path(str(Path(__file__).with_name("rc79-linked-attribute-export-2026-12-28.py")))
run, sha, cli = (qa[k] for k in ("run", "sha", "NEW"))
with tempfile.TemporaryDirectory() as session:
    root = Path(session).resolve()
    fixture = qa["prepare"](root, 10)
    original = root / "保留 元データ/edited.gsw"
    inputs = root / "inputs"
    inputs.mkdir()
    subprocess.run([writer, "fixtures", inputs], check=True, capture_output=True, timeout=30)
    scan = inputs / "站点 3.e57"
    assert sha(scan) == "bef796008f53ed62ea5d7330286f7a9ea415734523838388a93d5b08363bb69d"
    before = {p: sha(p) for p in root.rglob("*") if p.is_file()}
    new = root / "新工程 複合.gsw"
    keys = run([probe, original, scan, new])
    saved_sha = sha(new)
    moved = root / "移動.gsw"
    shutil.copyfile(new, moved)
    with zipfile.ZipFile(moved) as z:
        assert z.testzip() is None
        rows = json.loads(z.read("project.json"))["sceneCollection"]["objects"]
        assert len(rows) == 5
        station_hashes = []
        for row in rows[2:]:
            raw = z.read("data/" + row["path"])
            station = json.loads(base64.b64decode(raw.split(b"\n", 4)[3].split()[-1], validate=True))
            assert station == row["e57Station"]
            station_hashes.append(hashlib.sha256(raw).hexdigest())
    reports = json.loads(Path(__file__).with_name("rc86-e57-compatibility-2026-12-28.json").read_bytes())
    assert station_hashes == [s["sha256"] for s in reports["result"]["accepted"][1]["stations"]]
    older, newer = keys["old"], keys["new"]
    assert older != newer and older.split(".")[1] == newer.split(".")[1] == fixture["layer"]
    listing = run(cli + [original, "--list"])
    assert len(listing["text_layer_candidates"]) == 2 and run(cli + [moved, "--list"]) == listing
    for path, key in ((moved, older), (original, newer)):
        dest = root / "mismatch.csv"
        run(cli + [path, "--saved-layer", key, "--output", dest], "revision")
        assert not dest.exists()
    csv_sha = []
    for i, (path, key) in enumerate(((original, older), (new, newer), (moved, newer))):
        dest = root / f"export-{i}.csv"
        receipt = run(cli + [path, "--saved-layer", key, "--output", dest])
        assert receipt["package_revision"] + "." + receipt["layer_id"] == key
        assert receipt["source_ply_sha256"] == sha(root / "second/points.ply")
        assert receipt["recorded_text_sha256"] == sha(original.parent / "second.csv")
        assert receipt["exported_points"] == len(list(csv.DictReader(dest.read_text().splitlines()))) == 8
        csv_sha.append(sha(dest))
    assert len(set(csv_sha)) == 1 and sha(moved) == sha(new) == saved_sha
    assert all(sha(path) == value for path, value in before.items())
    print(json.dumps(dict(stations=station_hashes, text_layers=2, kept_per_export=8, csv=csv_sha,
                          stale_refusals=2, no_publication=["missing", "swapped", "cancel"],
                          retry=True, inputs_unchanged=True), indent=2))
