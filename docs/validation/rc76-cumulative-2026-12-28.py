"""Synthetic RC76 cross-version project, crop and export checks. Run from the source root."""
import json
from pathlib import Path
import runpy
import shutil
import sys
import tempfile
from zipfile import ZipFile

from plyfile import PlyData

V = Path("docs/validation")
scan = runpy.run_path(str(V / "rc76-intensity-validity-2026-12-28.py"))
package = runpy.run_path(str(V / "rc75-cumulative-2026-12-28.py"))
sha, compare, invoke = scan["sha"], package["compare"], package["invoke"]


def text_layers(node):
    if isinstance(node, dict):
        if "textCloud" in node:
            yield node
        for child in node.values():
            yield from text_layers(child)
    elif isinstance(node, list):
        for child in node:
            yield from text_layers(child)


def check(root, old, new, save, case, writer, vals, flags, enabled):
    work = root / case
    raw, stats = scan["exercise"](old if writer == 75 else new, new, work, vals, flags, enabled)
    manifest = work / "attributes.gsw"
    frozen = {p: p.read_bytes() for p in work.rglob("*") if p.is_file()}
    layers = list(text_layers(json.loads(frozen[manifest])))
    assert len(layers) == 1
    metadata = layers[0]["textCloud"]
    assert metadata["sourceSha256"] == sha(frozen[work / "source.csv"])
    assert metadata["columnsZeroBased"] == list(range(7))
    for key, value in (("intensityValidityColumnZeroBased", 7), ("intensityValidValue", 1)):
        if enabled:
            assert metadata[key] == value
        else:
            assert key not in metadata
    assert metadata["validIntensityCount"] == stats["valid"]
    assert metadata.get("intensityRange") == stats["range"]
    model = next(p for p, blob in frozen.items() if p.suffix == ".ply" and blob == raw)
    first = root / (case + ".gsw")
    snapshot = invoke([save, "save-as", manifest, first], root)
    assert snapshot["metadata"] == metadata and snapshot["model_sha256"] == sha(raw)
    assert snapshot["points"] == 3 and snapshot["available"] and snapshot["view"]
    frozen[first] = first.read_bytes()
    moved = root / "搬移 副本" / first.name
    shutil.copyfile(first, moved)
    frozen[moved] = frozen[first]
    version = root / "別名 保存" / first.name
    assert invoke([save, "save-as", moved, version], root) == snapshot
    frozen[version] = version.read_bytes()
    for index, path in enumerate((moved, version)):
        with ZipFile(path) as z:
            assert [z.read(k) for k in z.namelist() if k.endswith(".ply")] == [raw]
        output = work / f"coordinates-{index}.ply"
        assert invoke([save, "reopen", path, output], root) == snapshot
        assert compare(model, output, 1) == 10
    cut = work / "out/crop.ply"
    metric = work / "crop-metric.ply"
    assert invoke([save, "millimetres-to-metres", cut, metric], root)["model_sha256"] == sha(frozen[cut])
    assert compare(cut, metric, 1000) == 10
    if enabled and case == "masked":
        receipt = scan["export"](Path("native/worker/scale_constraints.py").resolve(),
                                 work / "metric-version", model, PlyData.read(model, mmap=False), 0)
        assert receipt["points"] == 3 and receipt["other_fields_byte_equal"] == 10
    assert all(p.read_bytes() == b for p, b in frozen.items())
    return dict(case=case, writer=writer, enabled=enabled, **stats, source_sha256=metadata["sourceSha256"],
                working_sha256=sha(raw), crop_sha256=sha(frozen[cut]), metric_crop_sha256=sha(metric.read_bytes()))


def run(old, new, save):
    flags, numeric = [1, 0, 1], [0, 73, 42]
    cases = [("legacy", 75, numeric, flags, False), ("off", 76, numeric, flags, False),
             ("masked", 76, numeric, flags, True), ("missing", 76, [0, "NA", 42], flags, True),
             ("none", 76, [0, -9999, "NA"], [0, 0, 0], True)]
    with tempfile.TemporaryDirectory(prefix="rc76-") as tmp:
        root = Path(tmp).resolve()
        for name in ("work", "搬移 副本", "別名 保存"):
            (root / name).mkdir()
        rows = [check(root, old, new, save, *case) for case in cases]
        for key in ("working_sha256", "crop_sha256", "metric_crop_sha256"):
            assert rows[0][key] == rows[1][key] != rows[2][key]
        assert len({r["source_sha256"] for r in rows[:3]}) == 1
        assert [r["valid"] for r in rows] == [3, 3, 2, 2, 0]
        assert [r["crop_valid"] for r in rows] == [2, 2, 1, 1, 0]
        return rows


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 4:
        raise SystemExit("Pass RC75, RC76 intensity probes and the RC75 save-as probe. Enable assertions.")
    print(json.dumps(run(*(Path(arg).resolve() for arg in sys.argv[1:])), indent=2))
