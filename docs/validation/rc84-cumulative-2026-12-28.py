"""Run with RC79 history probe, RC84 layer-switch probe and the attribute CLI."""
import csv
import json
from pathlib import Path
import runpy
import shutil
import sys
import tempfile

if not __debug__ or len(sys.argv) != 4:
    raise SystemExit(__doc__)
probe = Path(sys.argv[2]).resolve()
qa = runpy.run_path(str(Path(__file__).with_name("rc79-linked-attribute-export-2026-12-28.py")))
run, sha, cli = (qa[k] for k in ("run", "sha", "NEW"))
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    state = qa["prepare"](root, 10)
    old = root / "保留 元データ/edited.gsw"
    originals = {p: sha(p) for p in root.rglob("*") if p.is_file()}
    new = root / "另存 別名.gsw"
    keys = run([probe, old, new])
    moved = root / "移動 コピー.gsw"
    shutil.copyfile(new, moved)
    fresh_sha = sha(new)
    prior, current = (keys[k].split(".") for k in ("before", "after"))
    assert prior[0] != current[0] and prior[1] == state["layer"] != current[1]
    assert run(cli + [old, "--list"]) == run(cli + [new, "--list"])
    for src, key in ((old, keys["after"]), (new, keys["before"])):
        target = root / "mixed.csv"
        run(cli + [src, "--saved-layer", key, "--output", target], "revision")
        assert not target.exists()
    result = []
    for name, project, label, stem, count in (("original", old, "before", "second", 8),
                                              ("switched", new, "after", "first", 10),
                                              ("moved", moved, "after", "first", 10)):
        dest = root / (name + ".csv")
        cmd = cli + [project, "--saved-layer", keys[label], "--output", dest]
        rec = run(cmd)
        assert rec["package_revision"] + "." + rec["layer_id"] == keys[label]
        assert rec["source_ply_sha256"] == sha(root / stem / "points.ply")
        assert rec["recorded_text_sha256"] == sha(old.parent / (stem + ".csv"))
        assert rec["exported_points"] == count == len(list(csv.DictReader(dest.read_text().splitlines())))
        blob = sha(dest)
        run(cmd, "output")
        assert sha(dest) == blob
        result.append({"case": name, "points": count, "csv_sha256": blob})
    assert result[1]["csv_sha256"] == result[2]["csv_sha256"] != result[0]["csv_sha256"]
    assert all(sha(p) == value for p, value in originals.items())
    assert sha(new) == sha(moved) == fresh_sha
    print(json.dumps(result, indent=2))
