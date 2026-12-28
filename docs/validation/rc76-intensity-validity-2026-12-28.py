"""Exercise the opt-in 1-valid/0-invalid mapping with synthetic scanner files."""
import json
from pathlib import Path
import runpy
import sys
import tempfile

import numpy as np
from plyfile import PlyData

HERE = Path(__file__).resolve().parent
prior = runpy.run_path(str(HERE / "rc75-scan-attributes-2026-12-28.py"))
export = runpy.run_path(str(HERE / "rc74-scan-2026-12-28.py"))["export"]
launch, sha = prior["launch"], prior["sha"]


def exercise(writer, reader, folder, values, flags, enabled):
    folder.mkdir()
    header = "X[mm],Y[mm],Z[mm],R,G,B,intensity,intensity_valid"
    rows = [f"{xyz},{value},{flag}" for xyz, value, flag in zip(prior["BASE"], values, flags)]
    data = ("\r\n".join([header] + rows) + "\r\n").encode("ascii")
    for name in ("source.csv", "retry.csv"):
        (folder / name).write_bytes(data)
    written = launch(writer, "masked" if enabled else "manual", folder)
    saved = {p: p.read_bytes() for p in folder.rglob("*") if p.is_file()}
    reopened = launch(reader, "read", folder)
    crop = reopened.pop("crop")
    assert reopened == written and all(p.read_bytes() == b for p, b in saved.items())
    assert all((folder / n).read_bytes() == data for n in ("source.csv", "retry.csv"))
    meta = written["metadata"]
    assert written["available"] and written["view"] and meta["sourceSha256"] == sha(data)
    assert meta["columnsZeroBased"] == list(range(7))
    if enabled:
        assert meta["intensityValidityColumnZeroBased"] == 7 and meta["intensityValidValue"] == 1
    else:
        assert "intensityValidityColumnZeroBased" not in meta and "intensityValidValue" not in meta
    model = Path(written["path"])
    original = model.read_bytes()
    assert sha(original) == crop["hash"]
    a, b = [PlyData.read(str(p), mmap=False) for p in (model, folder / "out/crop.ply")]
    assert a.comments == b.comments == ["unit mm"]
    full, cut = a["vertex"].data, b["vertex"].data
    assert full.dtype == cut.dtype and full[:2].tobytes() == cut.tobytes()
    eq = np.testing.assert_array_equal
    eq(np.column_stack([full[n] for n in ("x", "y", "z")]), [[0, 0, 0], [1000, 2000, 3000], [2000, 0, 0]])
    eq(full["text_color_valid"], [1, 0, 1])
    eq(np.column_stack([full[n] for n in ("text_red", "text_green", "text_blue")]),
       [[0, 0, 0], [1, np.nan, 3], [100, 200, 255]])
    eq(np.column_stack([full[n] for n in ("red", "green", "blue")]),
       [[0, 0, 0], [160, 160, 160], [100, 200, 255]])
    assert crop["validColor"] == 1
    raw = [np.nan if x == "NA" else x for x in values]
    valid = flags if enabled else [1, 1, 1]
    kept = [v for i, v in enumerate(raw) if valid[i]]
    eq(full["intensity"], raw)
    eq(full["intensity_valid"], valid)
    if enabled:
        eq(full["gsw_point_intensity_code"], [1, 0, 255] if kept else [0, 0, 0])
    assert meta["validIntensityCount"] == len(kept)
    if kept:
        assert meta["intensityRange"] == [min(kept), max(kept)]
    else:
        assert "intensityRange" not in meta
    assert crop["validIntensity"] == sum(valid[:2])
    if enabled and kept:
        assert crop["min"] == crop["max"] == 0
    return original, {"valid": len(kept), "range": meta.get("intensityRange"), "crop_valid": sum(valid[:2])}


def run(old, new, worker):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        control = {}
        for case in ("raw_mask", "manual", "normal", "rgb"):
            cols = prior["CASES"][case]
            a = prior["check"](old, new, root / "old", case, cols, True)
            b = prior["check"](new, new, root / "new", case, cols, True)
            assert a == b
            control[case] = a[1]
        raw, flags = [0, -9999, 42], [1, 0, 1]
        before = exercise(old, new, root / "baseline", raw, flags, False)
        off = exercise(new, new, root / "off", raw, flags, False)
        assert before == off
        on = exercise(new, new, root / "on", raw, flags, True)
        assert on == exercise(new, old, root / "older-reader", raw, flags, True)
        natural = exercise(new, new, root / "missing", [0, "NA", 42], flags, True)
        assert natural[0] == control["manual"]
        none = exercise(new, new, root / "invalid", [0, -9999, "NA"], [0, 0, 0], True)
        tile = root / "on/out/crop.ply"
        source = tile.read_bytes()
        receipt = export(worker, root / "export", tile, PlyData.read(str(tile), mmap=False), 0)
        assert source == tile.read_bytes()
        return {"unchanged_prior_cases": list(control), "rc75_raw_only": before[1], "rc76_disabled": off[1],
                "rc76_enabled": on[1], "missing_marker": natural[1], "all_invalid": none[1],
                "legacy_json_sessions": 2 * len(control) + 6, "older_reader_opened_masked": True,
                "masked_crop_metric_export": receipt}


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 4:
        raise SystemExit("pass RC75 probe, RC76 probe and scale_constraints.py with assertions enabled")
    print(json.dumps(run(*(Path(n).resolve() for n in sys.argv[1:])), indent=2))
