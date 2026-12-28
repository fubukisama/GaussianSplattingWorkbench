"""Compare raw colors, validity, display bytes and independent intensity after project reload."""
from pathlib import Path
import json
import runpy
import sys
import tempfile

import numpy as np
from plyfile import PlyData

HERE = Path(__file__).resolve().parent
prior = runpy.run_path(str(HERE / "rc75-scan-attributes-2026-12-28.py"))
export = runpy.run_path(str(HERE / "rc74-scan-2026-12-28.py"))["export"]
launch, sha = prior["launch"], prior["sha"]
XYZ = [[0, 0, 0], [1000, 2000, 3000], [2000, 0, 0]]
RGB = [[0, 0, 0], [0, 0, 0], [5, 42, 123]]


def exercise(folder, writer, reader, mode, flags, missing=False):
    folder.mkdir()
    intensity = mode in ("masked", "both")
    enabled = mode in ("color", "both")
    channels = [list(row) for row in RGB]
    if missing:
        channels[1][1] = "NA"
    rows = ["X[mm],Y[mm],Z[mm],R,G,B," + ("intensity,intensity_valid," if intensity else "") + "text_color_valid"]
    for i in range(3):
        raw_i = [[0, 1], [17, 1], [-9999, 0]][i] if intensity else []
        rows.append(",".join(map(str, XYZ[i] + channels[i] + raw_i + [flags[i]])))
    data = ("\r\n".join(rows) + "\r\n").encode("ascii")
    for name in ("source.csv", "retry.csv"):
        (folder / name).write_bytes(data)
    written = launch(writer, mode, folder)
    archived = {p: p.read_bytes() for p in folder.rglob("*") if p.is_file()}
    opened = launch(reader, "read", folder)
    crop = opened.pop("crop")
    assert opened == written and all(p.read_bytes() == b for p, b in archived.items())
    assert all((folder / n).read_bytes() == data for n in ("source.csv", "retry.csv"))
    meta = opened["metadata"]
    assert meta["sourceSha256"] == sha(data) and meta["hasRgb"] and meta["pointCount"] == 3
    assert meta["columnsZeroBased"] == list(range(6)) + [6 if intensity else -1]
    assert opened["available"] == opened["view"] == intensity
    if enabled:
        assert meta["colorValidityColumnZeroBased"] == (8 if intensity else 6)
        assert meta["colorValidValue"] == 1
    else:
        assert "colorValidityColumnZeroBased" not in meta and "colorValidValue" not in meta
    model = Path(opened["path"])
    payload = model.read_bytes()
    assert crop["hash"] == sha(payload)
    source, tile = [PlyData.read(str(p), mmap=False) for p in (model, folder / "out/crop.ply")]
    assert source.comments == tile.comments == ["unit mm"]
    a, b = source["vertex"].data, tile["vertex"].data
    assert a.dtype == b.dtype and a[:2].tobytes() == b.tobytes()
    eq = np.testing.assert_array_equal
    eq(np.column_stack([a[n] for n in ("x", "y", "z")]), XYZ)
    valid = flags if enabled else [1, int(not missing), 1]
    assert meta["validColorCount"] == sum(valid) and crop["validColor"] == sum(valid[:2])
    eq(a["text_color_valid"], valid)
    if missing:
        channels[1][1] = np.nan
    eq(np.column_stack([a[n] for n in ("text_red", "text_green", "text_blue")]), channels)
    eq(np.column_stack([a[n] for n in ("red", "green", "blue")]),
       [rgb if flag else [160, 160, 160] for rgb, flag in zip(RGB, valid)])
    if intensity:
        assert meta["intensityValidityColumnZeroBased"] == 7 and meta["intensityValidValue"] == 1
        assert meta["validIntensityCount"] == crop["validIntensity"] == 2
        assert meta["intensityRange"] == [0, 17] and [crop["min"], crop["max"]] == [0, 17]
        eq(a["intensity"], [0, 17, -9999])
        eq(a["intensity_valid"], [1, 1, 0])
        eq(a["gsw_point_intensity_code"], [1, 255, 0])
    else:
        assert "intensity" not in a.dtype.names and crop["validIntensity"] == 0
    return payload, [sum(valid), sum(valid[:2])]


def run(old, new, worker):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        counts = {}

        def test(name, writer, reader, mode, flags=(1, 0, 1), missing=False):
            payload, counts[name] = exercise(root / name, writer, reader, mode, list(flags), missing)
            return payload

        assert test("rc76_rgb", old, new, "write") == test("default_rgb", new, new, "write")
        assert test("rc76_intensity", old, new, "masked") == test("default_with_intensity", new, new, "masked")
        test("explicit_color", new, new, "color")
        assert test("both", new, new, "both") == test("older_reader", new, old, "both")
        test("no_valid_colors", new, new, "color", (0, 0, 0))
        assert test("rc76_missing", old, new, "masked", missing=True) == test("both_missing", new, new, "both", missing=True)
        crop = root / "both/out/crop.ply"
        original = crop.read_bytes()
        receipt = export(worker, root / "export", crop, PlyData.read(str(crop), mmap=False), 0)
        assert original == crop.read_bytes()
        return {"valid_rgb_counts": "full three points, then first two retained",
                "cases": counts, "checked_sessions": len(counts), "older_reader_reopened_both_flags": True,
                "conflict_cancel_and_retry_per_session": True, "metric_export_after_crop": receipt}


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 4:
        raise SystemExit("pass RC76 probe, RC77 probe and scale_constraints.py with assertions enabled")
    print(json.dumps(run(*(Path(n).resolve() for n in sys.argv[1:])), indent=2))
