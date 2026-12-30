"""Synthetic regression for model save-as, PLY export and raw intensity handling."""
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile

import numpy as np
from plyfile import PlyData

V = Path("docs/validation")
fields = runpy.run_path(str(V / "rc75-scan-attributes-2026-12-28.py"))
base, digest = fields["BASE"], fields["sha"]
raw = ["0","NA","42"]
numeric = ["0","73","42"]
flag = ["1","0","1"]
code = ["34","0","152"]  # Distinct from the codes generated from these measurements.
labels = {"Intensity":raw, "intensity_valid":flag, "gsw_point_intensity_code":code}


def invoke(args, root):
    proc = subprocess.run(args, cwd=root, env=dict(os.environ, GSW_UNTITLED_ROOT=str(root/"work")),
                          input=b"", capture_output=True, timeout=30)
    if proc.returncode:
        raise RuntimeError((args[1], proc.returncode, proc.stderr[-300:]))
    return json.loads(proc.stdout)


def compare(source, result, scale):
    a = PlyData.read(source, mmap=False)["vertex"].data
    b = PlyData.read(result, mmap=False)["vertex"].data
    assert a.dtype == b.dtype
    for field in a.dtype.names:
        if field in ("x", "y", "z"):
            np.testing.assert_array_equal(b[field], a[field] / scale)
        else:
            assert a[field].tobytes() == b[field].tobytes(), field
    return len(a.dtype.names) - 3


def check(root, old, new, probe, case, writer, columns, manual, readings, expected):
    here = root / case
    here.mkdir()
    parts = [readings if label == "Intensity" else labels[label] for label in columns]
    rows = ["X[mm],Y[mm],Z[mm],R,G,B," + ",".join(columns)]
    rows += [line + "," + ",".join(c[i] for c in parts) for i,line in enumerate(base)]
    blob = ("\n".join(rows)+"\n").encode("utf-8")
    for name in ("source.csv", "retry.csv"):
        (here/name).write_bytes(blob)
    record = invoke([old if writer == 74 else new, "manual" if manual else "write", here], root)
    legacy = here / "attributes.gsw"
    model = Path(record["path"])
    frozen = {p:p.read_bytes() for p in here.rglob("*") if p.is_file()}
    reopened = invoke([new, "read", here], root)
    cut = here / "out/crop.ply"
    crop = reopened.pop("crop")
    assert record == reopened
    a, b = (PlyData.read(p, mmap=False)["vertex"].data for p in (model, cut))
    assert a[:2].tobytes() == b.tobytes() and len(a) == 3 and len(b) == 2
    assert record["metadata"]["sourceSha256"] == digest(blob)
    assert record["available"] == record["view"] == (expected is not None)
    if expected is None:
        assert "intensity" not in a.dtype.names and crop["validIntensity"] == 0
    else:
        values = [np.nan if s == "NA" else float(s) for s in expected]
        valid = [int(np.isfinite(v)) for v in values]
        np.testing.assert_array_equal(a["intensity"], values)
        np.testing.assert_array_equal(a["intensity_valid"], valid)
        assert record["metadata"]["validIntensityCount"] == sum(valid)
        assert crop["validIntensity"] == sum(valid[:2])
        if expected == raw:
            np.testing.assert_array_equal(a["gsw_point_intensity_code"], [1,0,255])
            assert crop["min"] == crop["max"] == 0
    package = here / "new.gsw"
    snapshot = invoke([probe, "save-as", legacy, package], root)
    assert snapshot["points"] == 3 and snapshot["model_sha256"] == digest(frozen[model])
    for key in ("id","metadata","view","available"):
        assert snapshot[key] == record[key]
    saved = package.read_bytes()
    relocated = root / "別名 副本" / (case+".gsw")
    shutil.copyfile(package, relocated)
    with ZipFile(relocated) as archive:
        assert [archive.read(k) for k in archive.namelist() if k.endswith(".ply")] == [frozen[model]]
    whole = here / "source-coordinates.ply"
    assert invoke([probe, "reopen", relocated, whole], root) == snapshot
    assert relocated.read_bytes() == package.read_bytes() == saved
    n = compare(model, whole, 1)
    before = cut.read_bytes()
    metric = here / "metric.ply"
    result = invoke([probe, "millimetres-to-metres", cut, metric], root)
    assert digest(before) == result["model_sha256"] and before == cut.read_bytes()
    assert compare(cut, metric, 1000) == n
    assert all(p.read_bytes() == data for p,data in frozen.items())
    assert all((here / name).read_bytes() == blob for name in ("source.csv","retry.csv"))
    return {"case":case, "writer":writer, "source_sha256":digest(blob),
            "intensity_column":record["metadata"]["columnsZeroBased"][6],
            "valid_full":record["metadata"]["validIntensityCount"],
            "valid_crop":crop["validIntensity"], "unchanged_non_xyz_fields_per_export":n}


def run(old, new, probe):
    aux = ["intensity_valid"]
    pair = ["Intensity","gsw_point_intensity_code"]
    masked = ["Intensity","intensity_valid"]
    cases = [("old_aux",74,aux,False,raw,flag), ("new_aux",75,aux,False,raw,None),
             ("old_pair",74,pair,False,raw,None), ("new_pair",75,pair,False,raw,raw),
             ("new_reversed",75,pair[::-1],False,raw,raw),
             ("flag_unselected",75,masked,False,numeric,None),
             ("manual_unmasked",75,masked,True,numeric,numeric),
             ("manual_reviewed",75,masked,True,raw,raw)]
    with tempfile.TemporaryDirectory(prefix="attributes-75-") as temp:
        root = Path(temp).resolve()
        (root / "別名 副本").mkdir()
        (root / "work").mkdir()
        return [check(root,old,new,probe,*case) for case in cases]


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 4:
        raise SystemExit("Pass RC74 and RC75 attribute probes and the save-as probe with assertions enabled")
    print(json.dumps(run(*(Path(a).resolve() for a in sys.argv[1:])), indent=2))
