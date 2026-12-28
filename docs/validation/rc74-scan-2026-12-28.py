"""Reopen synthetic legacy scan projects with the candidate, then run model scaling."""
import base64
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np
from plyfile import PlyData

CSV = (b"X[mm],Y[mm],Z[mm],R,G,B,Intensity\r\n"
       b"0,0,0,0,0,0,0\r\n1000,2000,3000,1,,3,NA\r\n-125,0,250,1,2,3,0.25\r\n")
PTX = (b"3\n1\n7 8 9\n1 0 0\n0 1 0\n0 0 1\n"
       b"0 1 0 0\n-1 0 0 0\n0 0 1 0\n10 -2 .5 1\n"
       b"0 0 0 0 0 0 0\n2 10 -.5 0 0 0 0\n1 2 3 .75 10 20 30\n")
XYZ = ("x", "y", "z")


def digest(buf):
    return hashlib.sha256(buf).hexdigest()


def call(args, cwd):
    proc = subprocess.run(args, input=b"", capture_output=True, cwd=cwd, timeout=30)
    if proc.returncode:
        raise RuntimeError((proc.stdout[-600:], proc.stderr[-600:]))
    return json.loads(proc.stdout.splitlines()[-1])


def check_cloud(model, layer, i):
    raw = PlyData.read(str(model), mmap=False)
    table = raw["vertex"].data
    meta = layer["text"]
    assert meta["sourceSha256"] == digest((CSV, PTX)[i])
    assert (layer["points"], meta["pointCount"]) == ((3, 3), (2, 2))[i]
    assert (meta["validIntensityCount"], meta["validColorCount"]) == ((2, 2), (2, 1))[i]
    assert ("unit mm", "unit m")[i] in raw.comments
    assert all(table.dtype[n].itemsize == 8 for n in XYZ)
    eq = np.testing.assert_array_equal
    eq(np.column_stack([table[n] for n in XYZ]),
       ([[0, 0, 0], [1000, 2000, 3000], [-125, 0, 250]], [[0, 0, 0], [8, -1, 3.5]])[i])
    eq(table["intensity"], ([0, np.nan, .25], [0, .75])[i])
    eq(table["intensity_valid"], ([1, 0, 1], [1, 1])[i])
    eq(table["text_color_valid"], ([1, 0, 1], [0, 1])[i])
    eq(np.column_stack([table[n] for n in ("text_red", "text_green", "text_blue")]),
       ([[0, 0, 0], [1, np.nan, 3], [1, 2, 3]], [[0, 0, 0], [10, 20, 30]])[i])
    eq(np.column_stack([table[n] for n in ("red", "green", "blue")]),
       ([[0, 0, 0], [160, 160, 160], [1, 2, 3]], [[160, 160, 160], [10, 20, 30]])[i])
    if i:
        origin = meta["ptxSource"]
        encoded = next(c.split()[1] for c in raw.comments if c.startswith("gsw_ptx_source "))
        assert json.loads(base64.b64decode(encoded)) == origin
        assert origin["scannerPosition"] == [7, 8, 9] and origin["missingCells"] == 1
        assert origin["sourceUnit"] == "m" and origin["sourceSha256"] == digest(PTX)
        assert origin["pointMatrixRows"] == [[0, 1, 0, 0], [-1, 0, 0, 0], [0, 0, 1, 0], [10, -2, .5, 1]]
        eq(table["ptx_cell"], [1, 2])
        eq(np.column_stack([table["ptx_local_" + n] for n in XYZ]), [[2, 10, -.5], [1, 2, 3]])
    else:
        assert meta["columnsZeroBased"] == list(range(7)) and meta["headerLine"] == 1
    return raw


def export(worker, folder, model, raw, i):
    folder.mkdir()
    cmd = [sys.executable, "-B", worker, "--model", model]
    info = call(cmd + ["--operation", "inspect", "--report", folder / "input.json"], folder)
    identity = info["inputDataIdentity"]
    span = (1000, 1)[i]
    request = {"schema": "gsw.scale_constraints/1", "input_data_identity": identity,
               "input_frame": "source", "mode": "scale_only", "fit_tolerance_m": 1e-8,
               "constraints": [{"id": "length", "kind": "distance", "role": "fit",
                                "source_a": [0, 0, 0], "source_b": [span, 0, 0], "reference_distance": 1,
                                "reference_unit": "m", "reference_id": "ruler", "provenance": {"source": "generated"}}]}
    req = folder / "request.json"
    req.write_text(json.dumps(request), encoding="utf-8")
    dest = folder / "version"
    receipt = call(cmd + ["--operation", "create-version", "--request", req, "--expected-identity", identity,
                          "--output-directory", dest, "--report", folder / "report.json"], folder)
    assert receipt["success"] and (dest / "source/original.ply").read_bytes() == model.read_bytes()
    baked = PlyData.read(receipt["modelPath"], mmap=False)
    assert baked.comments[-2:] == ["units m", "gsw_coordinate_frame metric"]
    assert "unit mm" not in baked.comments and "unit m" not in baked.comments
    if i:
        assert next(c for c in raw.comments if c.startswith("gsw_ptx_source ")) in baked.comments
    a, b = raw["vertex"].data, baked["vertex"].data
    assert a.dtype == b.dtype
    for n in a.dtype.names:
        if n in XYZ:
            np.testing.assert_array_equal(b[n], a[n] / span)
        else:
            assert b[n].tobytes() == a[n].tobytes(), n
    return {"points": len(a), "other_fields_byte_equal": len(a.dtype.names) - 3,
            "source_archive_equal": True, "input_unit": ("mm", "m")[i], "checked_output_unit": "m"}


def run(old, new, worker):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        (root / "cloud.csv").write_bytes(CSV)
        (root / "station.ptx").write_bytes(PTX)
        sources = {}
        for tag, binary in (("old", old), ("new", new)):
            folder = root / tag
            folder.mkdir()
            original = call([binary, "write", root, tag], root)
            saved = {p: p.read_bytes() for p in folder.rglob("*") if p.is_file()}
            reopened = call([new, "read", root, tag], root)
            assert original == reopened
            assert len(reopened) == 2
            for i, layer in enumerate(reopened):
                model = Path(layer["path"])
                raw = check_cloud(model, layer, i)
                if tag == "old":
                    sources[i] = model.read_bytes()
                else:
                    assert sources[i] == model.read_bytes()
            assert all(p.read_bytes() == buf for p, buf in saved.items())
        results = []
        for i, layer in enumerate(reopened):
            model = Path(layer["path"])
            results.append(export(worker, root / str(i), model, check_cloud(model, layer, i), i))
            assert model.read_bytes() == sources[i]
        assert all(p.read_bytes() == buf for p, buf in saved.items())
        assert (root / "cloud.csv").read_bytes() == CSV and (root / "station.ptx").read_bytes() == PTX
        return {"csv_sha256": digest(CSV), "ptx_sha256": digest(PTX), "legacy_manifests_reopened": 2,
                "equal_working_plys": 2, "exports": results, "inputs_unchanged": True}


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 4:
        raise SystemExit("pass RC73 probe, RC74 probe and scale_constraints.py with assertions enabled")
    print(json.dumps(run(*(Path(a).resolve() for a in sys.argv[1:])), indent=2))
