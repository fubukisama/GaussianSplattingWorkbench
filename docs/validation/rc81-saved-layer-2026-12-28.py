"""RC79 native fixture probe, RC79 CLI, candidate CLI, then RC81 native reference probe."""
import csv
import json
from pathlib import Path
import runpy
import sys
import tempfile
import zipfile


def check(root, native, qa):
    state = qa["prepare"](root, 10)
    source = root / "保留 元データ"
    layer = state["layer"]
    run, old, new, sha = (qa[k] for k in ("run", "OLD", "NEW", "sha"))
    inputs = {p: sha(p) for p in root.rglob("*") if p.is_file()}
    reports, listings, keys = [], [], []
    for name, keep in (("copy", list(range(10))), ("edited", [0, 2, 3, 4, 5, 6, 7, 9])):
        project = source / (name + ".gsw")
        listing = run(old + [project, "--list"])
        assert listing == run(new + [project, "--list"])
        listings.append(listing)
        selected = run([native, project, layer])
        with zipfile.ZipFile(project) as z:
            version = json.loads(z.read("project.json"))["packageRevision"]
        key = selected["reference"]
        assert key == version + "." + layer and selected["deleted"] == 10 - len(keep)
        keys.append(key)
        prior = root / (name + "-prior.csv")
        out = root / (name + "-已保存 属性.csv")
        receipt = run(old + [project, "--layer-id", layer, "--output", prior])
        cmd = new + [project, "--saved-layer", key, "--output", out]
        actual = run(cmd)
        assert actual == dict(receipt, package_revision=version)
        assert out.read_bytes() == prior.read_bytes()
        rows = list(csv.DictReader(out.read_text(encoding="utf-8").splitlines()))
        assert [int(row["ply_index_0"]) for row in rows] == keep
        run(cmd, "output")
        assert out.read_bytes() == prior.read_bytes()
        reports.append({"rows": len(rows), "csv_sha256": sha(out)})
    assert listings[0] == listings[1] and keys[0] != keys[1]
    target = root / "重试 再試行.csv"
    for wrong, key in (("copy.gsw", keys[1]), ("edited.gsw", keys[0])):
        run(new + [source / wrong, "--saved-layer", key, "--output", target], "revision")
        assert not target.exists()
    run(new + [root / "edited.snapshot.json", "--saved-layer", keys[1],
               "--working-ply", root / "second/points.ply", "--point-edits", root / "selected.bin",
               "--output", target], "revision")
    assert not target.exists()
    run(new + [source / "edited.gsw", "--saved-layer", layer, "--output", target], "revision")
    assert not target.exists()
    marker = root / "stop.flag"
    marker.touch()
    retry = new + [source / "edited.gsw", "--saved-layer", keys[1], "--output", target]
    run(retry + ["--cancel-file", marker], "cancelled")
    assert not target.exists() and not list(root.glob(".gsw-attrs-*"))
    assert run(retry)["exported_points"] == 8 and sha(target) == reports[1]["csv_sha256"]
    assert all(sha(p) == value for p, value in inputs.items())
    return {"same_layer_and_listing": True, "matched": reports, "wrong_versions_refused": 2,
            "snapshot_and_incomplete_key_refused": True, "existing_targets_preserved": 2,
            "cancelled_then_retried": True, "inputs_unchanged": True}


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 5:
        raise SystemExit(__doc__)
    native = Path(sys.argv.pop()).resolve()
    qa = runpy.run_path(str(Path(__file__).with_name("rc79-linked-attribute-export-2026-12-28.py")))
    with tempfile.TemporaryDirectory() as folder:
        print(json.dumps(check(Path(folder).resolve(), native, qa), indent=2))
