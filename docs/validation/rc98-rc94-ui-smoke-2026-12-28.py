"""RC98 synthetic offscreen widget probe. Never pass an existing workspace."""
import csv
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import zipfile


def exercise(root, qa, probe, evidence):
    layer = qa["prepare"](root, 10)["layer"]
    source = root / "保留 元データ"
    read, sha, cli = qa["run"], qa["sha"], qa["NEW"]
    immutable = {p: sha(p) for p in root.rglob("*") if p.is_file()}
    result, keys, images = [], {}, []
    for name, expected in [("copy", list(range(10))), ("edited", [0, 2, 3, 4, 5, 6, 7, 9])]:
        project = source / (name + ".gsw")
        with zipfile.ZipFile(project) as z:
            revision = json.loads(z.read("project.json"))["packageRevision"]
        key = revision + "." + layer
        keys[name] = key
        for locale in ("zh_CN", "en_US", "ja_JP"):
            shot = evidence / (locale + ".png") if name == "edited" else None
            p = subprocess.run([probe, locale, project, key, shot or "-"],
                               capture_output=True, timeout=20)
            assert p.returncode == 0, (name, locale, p.returncode, p.stderr)
            info = json.loads(p.stdout)
            assert info["copied"] == key and info["language"] == locale
            assert info["deleted"] == 10 - len(expected) and info["submitClicks"] == 0
            if shot:
                images.append({"name": shot.name, "sha256": sha(shot)})
            result.append(dict(info, package=name, stderr_bytes=len(p.stderr)))
        out = root / (name + ".csv")
        receipt = read(cli + [project, "--saved-layer", info["copied"], "--output", out])
        assert receipt["package_revision"] == revision
        rows = list(csv.DictReader(out.read_text(encoding="utf-8").splitlines()))
        assert [int(row["ply_index_0"]) for row in rows] == expected
        print(json.dumps({"package": name, "rows": expected, "csv_sha256": sha(out)}), flush=True)
    for field in ("title", "copy", "label"):
        assert len({r[field] for r in result}) == 3
    assert keys["copy"] != keys["edited"]
    target = root / "mismatched.csv"
    for name, other in (("copy", "edited"), ("edited", "copy")):
        read(cli + [source / (name + ".gsw"), "--saved-layer", keys[other], "--output", target], "revision")
        assert not target.exists()
    assert all(p.is_file() and sha(p) == h for p, h in immutable.items())
    print(json.dumps({"cases": result, "rejected_cross_version": 2, "unchanged_inputs": len(immutable),
                      "images": images}, ensure_ascii=False))


if __name__ == "__main__":
    if not __debug__ or os.environ.get("QT_QPA_PLATFORM") != "offscreen" or any(
            os.environ.get(k) for k in ("DISPLAY", "WAYLAND_DISPLAY")):
        raise SystemExit("Use an isolated offscreen test environment with assertions enabled.")
    history, fixture, tool, widget, destination = map(lambda p: Path(p).resolve(), sys.argv[1:])
    destination.mkdir()
    sys.argv = [str(fixture), str(history), str(tool), str(tool)]
    module = runpy.run_path(str(fixture))
    with tempfile.TemporaryDirectory(prefix="rc98-") as tmp:
        exercise(Path(tmp), module, widget, destination)
