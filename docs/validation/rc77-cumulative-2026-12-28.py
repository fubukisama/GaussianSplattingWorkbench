"""Compare four explicit flag choices on identical synthetic bytes and keep old project data."""
import json
from pathlib import Path
import runpy
import shutil
import sys
import tempfile
from zipfile import ZipFile

import numpy as np
from plyfile import PlyData

V = Path("docs/validation")
scan = runpy.run_path(str(V / "rc77-color-validity-2026-12-28.py"))
prior = runpy.run_path(str(V / "rc76-cumulative-2026-12-28.py"))
sha, launch = scan["sha"], scan["launch"]
compare, invoke = prior["compare"], prior["invoke"]
DATA = (b"X[mm],Y[mm],Z[mm],R,G,B,intensity,intensity_valid,text_color_valid\r\n"
        b"0,0,0,0,0,0,0,1,1\r\n"
        b"1000,2000,3000,0,0,0,-9999,0,0\r\n"
        b"2000,0,0,5,42,123,-73,0,1\r\n"
        b"3000,0,0,17,89,203,17,1,0\r\n")
RGB = [[0, 0, 0], [0, 0, 0], [5, 42, 123], [17, 89, 203]]


def check(root, old, reader, mapper, save, case):
    work = root / case
    work.mkdir()
    old_case = case.startswith("rc76-")
    mode = case.removeprefix("rc76-")
    color, intensity = mode in ("color", "both"), mode in ("intensity", "both")
    (work / "source.csv").write_bytes(DATA)
    if old_case:
        (work / "retry.csv").write_bytes(DATA)
        created = launch(old, "masked" if intensity else "manual", work)
    else:
        created = launch(mapper, mode, work)
    frozen = {p: p.read_bytes() for p in work.rglob("*") if p.is_file()}
    opened = launch(reader, "read", work)
    crop = opened.pop("crop")
    assert opened == created and all(p.read_bytes() == b for p, b in frozen.items())
    assert all(p.read_bytes() == DATA for p in work.glob("*.csv"))
    manifest = work / "attributes.gsw"
    layers = list(prior["text_layers"](json.loads(frozen[manifest])))
    assert len(layers) == 1 and layers[0]["textCloud"] == opened["metadata"]
    metadata = opened["metadata"]
    assert metadata["sourceSha256"] == sha(DATA) and metadata["columnsZeroBased"] == list(range(7))
    for prefix, enabled, index in (("intensity", intensity, 7), ("color", color, 8)):
        for key, value in (("ValidityColumnZeroBased", index), ("ValidValue", 1)):
            if enabled:
                assert metadata[prefix + key] == value
            else:
                assert prefix + key not in metadata
    model = Path(opened["path"])
    raw = frozen[model]
    cut = work / "out/crop.ply"
    frozen[cut] = cut.read_bytes()
    source, tile = (PlyData.read(p, mmap=False) for p in (model, cut))
    a, b = source["vertex"].data, tile["vertex"].data
    assert crop["hash"] == sha(raw) and source.comments == tile.comments == ["unit mm"]
    assert len(a) == 4 and len(b) == 2 and a.dtype == b.dtype and a[:2].tobytes() == b.tobytes()
    eq = np.testing.assert_array_equal
    eq(np.column_stack([a[k] for k in ("x", "y", "z")]),
       [[0, 0, 0], [1000, 2000, 3000], [2000, 0, 0], [3000, 0, 0]])
    rgb_valid = [1, 0, 1, 0] if color else [1] * 4
    intensity_valid = [1, 0, 0, 1] if intensity else [1] * 4
    eq(a["text_color_valid"], rgb_valid)
    eq(np.column_stack([a[k] for k in ("text_red", "text_green", "text_blue")]), RGB)
    eq(np.column_stack([a[k] for k in ("red", "green", "blue")]),
       [rgb if ok else [160] * 3 for rgb, ok in zip(RGB, rgb_valid)])
    eq(a["intensity"], [0, -9999, -73, 17])
    eq(a["intensity_valid"], intensity_valid)
    if intensity:
        eq(a["gsw_point_intensity_code"], [1, 0, 0, 255])
    assert metadata["validColorCount"] == sum(rgb_valid) and crop["validColor"] == sum(rgb_valid[:2])
    assert metadata["validIntensityCount"] == sum(intensity_valid)
    assert crop["validIntensity"] == sum(intensity_valid[:2])
    assert metadata["intensityRange"] == ([0, 17] if intensity else [-9999, 17])
    assert [crop["min"], crop["max"]] == ([0, 0] if intensity else [-9999, 0])
    first = root / (case + ".gsw")
    snapshot = invoke([save, "save-as", manifest, first], root)
    assert snapshot["metadata"] == metadata and snapshot["model_sha256"] == sha(raw)
    assert snapshot["points"] == 4 and snapshot["available"] and snapshot["view"]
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
    metric = work / "crop-metric.ply"
    assert invoke([save, "millimetres-to-metres", cut, metric], root)["model_sha256"] == sha(frozen[cut])
    assert compare(cut, metric, 1000) == 10
    if case == "both":
        receipt = scan["export"](Path("native/worker/scale_constraints.py").resolve(),
                                 work / "metric-version", model, source, 0)
        assert receipt["points"] == 4 and receipt["other_fields_byte_equal"] == 10
    assert all(p.read_bytes() == data for p, data in frozen.items())
    return (a, dict(case=case, rgb_valid=rgb_valid, intensity_valid=intensity_valid,
                    intensity_range=metadata["intensityRange"], crop_color=crop["validColor"],
                    crop_intensity=crop["validIntensity"], working_sha256=sha(raw),
                    crop_sha256=sha(frozen[cut]), crop_metric_sha256=sha(metric.read_bytes())))


def run(old, reader, mapper, save):
    with tempfile.TemporaryDirectory(prefix="rc77-") as tmp:
        root = Path(tmp).resolve()
        for name in ("work", "搬移 副本", "別名 保存"):
            (root / name).mkdir()
        outputs = {name: check(root, old, reader, mapper, save, name)
                   for name in ("rc76-off", "rc76-intensity", "off", "color", "intensity", "both")}
        for name in ("off", "intensity"):
            assert dict(outputs["rc76-" + name][1], case=name) == outputs[name][1]
        for left, right, change in (("off", "intensity", "i"), ("color", "both", "i"),
                                    ("off", "color", "c"), ("intensity", "both", "c")):
            a, b = outputs[left][0], outputs[right][0]
            allowed = ({"intensity_valid", "gsw_point_intensity_code"} if change == "i"
                       else {"red", "green", "blue", "text_color_valid"})
            assert a.dtype == b.dtype
            assert {k for k in a.dtype.names if a[k].tobytes() != b[k].tobytes()} == allowed
        return {"source_sha256": sha(DATA), "cases": [row for a, row in outputs.values()]}


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 5:
        raise SystemExit("Pass RC76 and RC77 scan probes, RC77 mapping probe and save-as probe with assertions enabled")
    print(json.dumps(run(*(Path(arg).resolve() for arg in sys.argv[1:])), indent=2))
