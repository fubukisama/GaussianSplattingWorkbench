# SPDX-License-Identifier: MIT
"""Build tiny recorded exports with different camera IDs using the original RC166 sources."""
import json
from pathlib import Path
import runpy
import subprocess
import sys
from tempfile import TemporaryDirectory

HELPERS = runpy.run_path(str(Path(__file__).with_name("rc166-recorded-roundtrip-2026-12-29.py")))
sha = HELPERS["sha"]
export = HELPERS["export"]


def fixtures(root):
    sources = {k: HELPERS["fixture"](root, "2dgs" if k == "D" else "3dgs", k) for k in "BCD"}
    versions = {2: sources, 3: {}}
    for label, src in sources.items():
        target = root / "edited" / label / src.name
        target.parent.mkdir(parents=True)
        record = json.loads(src.with_suffix(".camera-scale.json").read_bytes())
        edit = dict(schema="gsw.scene_transform/1", frame=record["current_frame"],
                    unit=record["current_unit"], transform=dict(s=1., R=[[1,0,0],[0,1,0],[0,0,1]], t=[1.,0.,0.]))
        export.export_recorded_ply(src, target, mode="training", representation="gaussian", scene_transform=edit)
        versions[3][label] = target

    for version, models in versions.items():
        for label, path in models.items():
            record = json.loads(path.with_suffix(".camera-scale.json").read_bytes())
            camera = path.with_suffix(".cameras.json")
            assert record["export_version"] == version and record["ply_sha256"] == sha(path)
            assert record["camera_reference"]["sha256"] == sha(camera)
            assert json.loads(camera.read_bytes())["views"][0]["view_id"] == "view-" + label
            assert export.inspect_coordinate_metadata(path)["current_frame"] == "training"
        assert sha(models["B"]) == sha(models["C"]) != sha(models["D"])
        for suffix in (".camera-scale.json", ".cameras.json"):
            x, y = (models[k].with_suffix(suffix).read_bytes() for k in "BC")
            assert x != y and len(x) == len(y)
    return versions


def run(probe):
    with TemporaryDirectory(prefix="gsw-rc171-") as folder:
        root = Path(folder).resolve()
        versions = fixtures(root)
        before = {p: sha(p) for p in root.rglob("*") if p.is_file()}
        results = {}
        for version, models in versions.items():
            child = subprocess.run([probe, *models.values()], cwd=root, capture_output=True,
                                   text=True, encoding="utf-8", timeout=60)
            if child.stderr:
                print(child.stderr, file=sys.stderr)
            rows = [json.loads(line) for line in child.stdout.splitlines()]
            results[version] = dict(exit=child.returncode, rows=rows)
            assert {p: sha(p) for p in root.rglob("*") if p.is_file()} == before
        print(json.dumps(dict(inputs={p.relative_to(root).as_posix(): h for p, h in before.items()},
                              results=results), sort_keys=True, indent=2))
        assert all(v["exit"] == 0 and len(v["rows"]) == 22 for v in results.values())


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit("Use Python with assertions enabled and supply the RC171 companion probe")
    run(Path(sys.argv[1]).resolve(strict=True))
