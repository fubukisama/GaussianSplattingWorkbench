"""Run from the RC74 source root. Synthetic files only, two prebuilt CPU probes."""
import hashlib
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

scan = runpy.run_path("docs/validation/rc74-scan-2026-12-28.py")
data = {"cloud.csv": scan["CSV"], "station.ptx": scan["PTX"],
        "points.xyz": b"0 0 0 0 0 0\n2.5 -1 1 255 128 0\n",
        "axes.csv": b"Z[cm],X[cm],Y[cm],Intensity\n300,100,-200,0\n0,0,0,NA\n-50,-150,200,0.5\n"}
samples = [("xyz", b"NaN NaN NaN\n0 0 0\n1 2 3\n"),
           ("csv", b",,,\n0,0,0,0\n1,2,3,1\n"),
           ("csv", b"NaN,NaN,NaN,NaN,NaN,NaN,NaN\n0,0,0,0,0,0,0\n1,2,3,255,2,0,1\n"),
           ("xyz", b"NaN\tNA\t-\tN/A\n0\t0\t0\t0\n1\t2\t3\t1\n"),
           ("xyz", b"inf -inf +inf\n0 0 0\n1 2 3\n")]
digest = scan["digest"]


def run(old, new, root):
    worker = Path("native/worker/scale_constraints.py").resolve()
    env = dict(os.environ, GSW_UNTITLED_ROOT=str(root / "workspaces"))
    (root / "workspaces").mkdir()

    def invoke(binary, mode, path, dest):
        result = subprocess.run([binary, mode, path, dest], cwd=root, env=env,
                                input=b"", capture_output=True, timeout=30)
        if result.returncode:
            raise RuntimeError((mode, result.returncode, result.stderr[-500:]))
        return json.loads(result.stdout)

    trials = []
    for i, (suffix, content) in enumerate(samples):
        case = root / str(i)
        case.mkdir()
        source = case / ("original." + suffix)
        source.write_bytes(content)
        before = invoke(old, "inspect", source, case)
        after = invoke(new, "inspect", source, case)
        assert before["header"] == 1 and before["first"] == 2 and before["published"] and before["count"] == 2
        assert after == dict(header=0, first=1, line_one=True, cancelled=False,
                             mapping_ok=False, published=False, count=0)
        assert list(case.iterdir()) == [source]
        retry = case / ("corrected." + suffix)
        retry.write_bytes(content.split(b"\n", 1)[1])  # Separate known-good synthetic control.
        check = invoke(new, "inspect", retry, case)
        assert check["header"] == 0 and check["first"] == 1 and check["published"] and check["count"] == 2
        assert source.read_bytes() == content
        trials.append([suffix, digest(content), before["count"], after["count"], check["count"]])

    for name, content in data.items():
        (root / name).write_bytes(content)
    moved = root / "移動 副本"
    moved.mkdir()
    records = []
    for variant, binary in (("baseline", old), ("candidate", new)):
        archive = root / (variant + ".gsw")
        created = invoke(binary, "write", root, archive)
        frozen = archive.read_bytes()
        copy = moved / archive.name
        shutil.copyfile(archive, copy)
        loaded = invoke(new, "read", moved, copy)
        assert len(loaded) == 4 and created == loaded
        assert copy.read_bytes() == archive.read_bytes() == frozen
        with ZipFile(copy) as z:
            plys = [z.read(k) for k in z.namelist() if k.endswith(".ply")]
            blobs = {digest(buf): buf for buf in plys}
        assert len(plys) == len(blobs) == 4
        for layer, content in zip(loaded, data.values()):
            assert layer["text"]["sourceSha256"] == digest(content)
            assert layer["sha256"] in blobs
        records.append(loaded)
    for a, b in zip(*records):
        assert {k:v for k,v in a.items() if k != "id"} == {k:v for k,v in b.items() if k != "id"}

    exports = []
    for i, (layer, name, span) in enumerate(zip(records[1], data, (1000, 1, 2, 100))):
        path = root / (name + ".ply")
        path.write_bytes(blobs[layer["sha256"]])
        raw = PlyData.read(path, mmap=False)
        a, meta = raw["vertex"].data, layer["text"]
        assert len(a) == layer["points"] == meta["pointCount"]
        eq = np.testing.assert_array_equal
        if i < 2:
            scan["check_cloud"](path, layer, i)
        elif i == 2:
            assert meta["headerLine"] == 0 and not any(c.startswith("unit ") for c in raw.comments)
            eq(np.column_stack([a[k] for k in "xyz"]), [[0,0,0],[2.5,-1,1]])
            eq(np.column_stack([a[k] for k in ("red","green","blue")]), [[0,0,0],[255,128,0]])
            eq(a["text_color_valid"], [1,1])
        else:
            assert meta["headerLine"] == 1 and "unit cm" in raw.comments and layer["intensityView"]
            eq(np.column_stack([a[k] for k in "xyz"]), [[100,-200,300],[0,0,0],[-150,200,-50]])
            eq(a["intensity"], [0,np.nan,.5])
            eq(a["intensity_valid"], [1,0,1])
        assert all(a[k].dtype.itemsize == 8 for k in "xyz")
        folder = root / ("scale-" + str(i))
        folder.mkdir()
        cmd = [sys.executable, "-B", worker, "--model", path]
        call = scan["call"]
        info = call(cmd + ["--operation", "inspect", "--report", folder / "input.json"], folder)
        identity = info["inputDataIdentity"]
        req = folder / "span.json"
        req.write_text(json.dumps(dict(schema="gsw.scale_constraints/1",input_data_identity=identity,
            input_frame="source", mode="scale_only", fit_tolerance_m=1e-8, constraints=[
                dict(id="length",kind="distance",role="fit",source_a=[0,0,0],source_b=[span,0,0],
                     reference_distance=1,reference_unit="m",reference_id="ruler",provenance={"source":"synthetic"})])))
        dest = folder / "version"
        result = call(cmd + ["--operation","create-version","--request",req,"--expected-identity",identity,
                      "--output-directory",dest,"--report",folder / "report.json"], folder)
        assert result["success"] and path.read_bytes() == (dest/"source/original.ply").read_bytes() == blobs[layer["sha256"]]
        out = PlyData.read(result["modelPath"], mmap=False)
        b = out["vertex"].data
        assert out.comments[-2:] == ["units m","gsw_coordinate_frame metric"] and a.dtype == b.dtype
        if i == 1:
            assert next(c for c in raw.comments if c.startswith("gsw_ptx_source ")) in out.comments
        for field in a.dtype.names:
            if field in ("x","y","z"):
                eq(b[field], a[field] / span)
            else:
                assert b[field].tobytes() == a[field].tobytes()
        exports.append(dict(name=name, points=len(a), units_per_metre=span,
                            other_fields_byte_equal=len(a.dtype.names)-3, source_sha256=digest(data[name])))
    assert all((root / name).read_bytes() == buf for name, buf in data.items())
    return dict(first_row_columns=["extension","source_sha256","before_count","after_count","retry_count"],
                first_rows=trials, moved_archives_reopened=2, equal_working_plys=4, exports=exports)


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 3:
        raise SystemExit("Pass RC73 and RC74 probe paths with assertions enabled")
    with tempfile.TemporaryDirectory(prefix="scan-74-") as tmp:
        print(json.dumps(run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), Path(tmp)), indent=2))
