"""Compare RC74 and candidate imports. Only synthetic CSV and temporary project files."""
import hashlib
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

import numpy as np
from plyfile import PlyData

BASE = ["0,0,0,0,0,0", "1000,2000,3000,1,,3", "2000,0,0,100,200,255"]
RAW, CODE, MASK = ["0", "NA", "42"], ["1", "0", "255"], ["1", "0", "1"]
DATA = {"intensity": RAW, "intensity_valid": MASK, "e57_intensity_valid": MASK,
        "gsw_point_intensity_code": CODE, "gsw_e57_intensity_code": CODE}
CASES = {
    "validity": ["intensity_valid"], "station_validity": ["e57_intensity_valid"],
    "display": ["gsw_point_intensity_code"], "station_display": ["gsw_e57_intensity_code"],
    "raw_display": ["intensity", "gsw_point_intensity_code"],
    "display_raw": ["gsw_e57_intensity_code", "intensity"],
    "raw_mask": ["intensity", "intensity_valid"],
    "manual": ["intensity", "intensity_valid"], "normal": ["intensity"], "rgb": [],
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def launch(probe, mode, folder):
    p = subprocess.run([probe, mode, folder], capture_output=True, input=b"", timeout=20, cwd=folder)
    if p.returncode:
        raise RuntimeError((mode, p.returncode, p.stderr[-400:]))
    return json.loads(p.stdout)


def check(writer, reader, root, case, cols, candidate):
    folder = root / case
    folder.mkdir(parents=True)
    rows = [",".join(["X[mm],Y[mm],Z[mm],R,G,B"] + cols)]
    rows += [",".join([line] + [DATA[c][i] for c in cols]) for i, line in enumerate(BASE)]
    data = ("\r\n".join(rows) + "\r\n").encode("ascii")
    for name in ("source.csv", "retry.csv"):
        (folder / name).write_bytes(data)
    saved = launch(writer, "manual" if case == "manual" else "write", folder)
    original = {p: p.read_bytes() for p in folder.rglob("*") if p.is_file()}
    reopened = launch(reader, "read", folder)
    crop = reopened.pop("crop")
    assert reopened == saved and all(p.read_bytes() == b for p, b in original.items())
    assert all((folder / name).read_bytes() == data for name in ("source.csv", "retry.csv"))
    meta = saved["metadata"]
    assert meta["sourceSha256"] == sha(data) and meta["validColorCount"] == 2
    model = Path(saved["path"])
    assert sha(model.read_bytes()) == crop["hash"]
    a, b = [PlyData.read(str(p), mmap=False) for p in (model, folder / "out/crop.ply")]
    assert a.comments == b.comments == ["unit mm"]
    full, cut = a["vertex"].data, b["vertex"].data
    assert full.dtype == cut.dtype and full[:2].tobytes() == cut.tobytes()
    eq = np.testing.assert_array_equal
    eq(np.column_stack([full[n] for n in ("x", "y", "z")]), [[0, 0, 0], [1000, 2000, 3000], [2000, 0, 0]])
    eq(full["text_color_valid"], [1, 0, 1])
    eq(np.column_stack([full[n] for n in ("red", "green", "blue")]), [[0, 0, 0], [160, 160, 160], [100, 200, 255]])
    eq(np.column_stack([full[n] for n in ("text_red", "text_green", "text_blue")]),
       [[0, 0, 0], [1, np.nan, 3], [100, 200, 255]])
    assert crop["validColor"] == 1
    if case in ("manual", "normal") or (candidate and case in ("raw_display", "display_raw")):
        chosen = cols.index("intensity")
    elif not candidate and len(cols) == 1:
        chosen = 0
    else:
        chosen = -1
    assert meta["columnsZeroBased"] == [0, 1, 2, 3, 4, 5, 6 + chosen if chosen >= 0 else -1]
    assert meta["hasIntensity"] == saved["available"] == saved["view"] == (chosen >= 0)
    if chosen < 0:
        assert not {"intensity", "intensity_valid", "gsw_point_intensity_code"}.intersection(full.dtype.names)
        assert meta["validIntensityCount"] == crop["validIntensity"] == 0
    elif cols[chosen] == "intensity":
        eq(full["intensity"], [0, np.nan, 42])
        eq(full["intensity_valid"], [1, 0, 1])
        eq(full["gsw_point_intensity_code"], [1, 0, 255])
        assert meta["validIntensityCount"] == 2 and meta["intensityRange"] == [0, 42]
        assert crop["validIntensity"] == 1 and crop["min"] == crop["max"] == 0
    else:
        eq(full["intensity"], list(map(int, DATA[cols[chosen]])))
        eq(full["intensity_valid"], [1, 1, 1])
        assert meta["validIntensityCount"] == 3 and crop["validIntensity"] == 2
    return [meta["validIntensityCount"], crop["validIntensity"]], model.read_bytes()


def run(old, new, worker):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        reports, equal = {}, []
        for case, cols in CASES.items():
            a, before = check(old, new, root / "old", case, cols, False)
            b, after = check(new, new, root / "new", case, cols, True)
            reports[case] = {"rc74": a, "candidate": b}
            if before == after:
                equal.append(case)
        assert equal == ["raw_mask", "manual", "normal", "rgb"]
        # Reuse the RC74 CLI control on a newly imported and cropped cloud.
        source = root / "new/raw_display/out/crop.ply"
        before = source.read_bytes()
        export = runpy.run_path(str(Path(__file__).with_name("rc74-scan-2026-12-28.py")))["export"]
        receipt = export(worker, root / "export", source, PlyData.read(str(source), mmap=False), 0)
        assert source.read_bytes() == before
        return {"metric_export_after_crop": receipt, "valid_counts": "full 3 rows, then crop 2 rows", "cases": reports,
                "unchanged_working_ply": equal, "legacy_reopens": 2 * len(reports),
                "checked_crops": 2 * len(reports), "duplicate_column_rejections": 2 * len(reports),
                "cancelled_without_work_files": 2 * len(reports), "retry_success": 2 * len(reports)}


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 4:
        raise SystemExit("pass RC74 probe, candidate probe and scale_constraints.py with assertions enabled")
    print(json.dumps(run(*(Path(n).resolve() for n in sys.argv[1:])), indent=2))
