"""Independent synthetic LAS/LAZ acceptance. No real surveys or display required."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import uuid
import zipfile

import laspy
import numpy as np

NAMES = ["zero.las", "legacy.laz", "測量 属性.laz"]
SCALES = [0.001, 0.002, 0.00025]
OFFSETS = [650000.125, 4500000.25, -120.5]
WKT = 'LOCAL_CS["Survey grid",UNIT["metre",1]]'
XYZ = np.array([[650000.125000001, 4500000.25, -123.456789012],
                [650888.875000017, 4510500.256879311, -120.499999997],
                [649555.121314159, 4499999.691872519, 0.0]])


def sha(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def fixtures(root):
    src = root / "external"
    src.mkdir()
    (root / "rc101.synthetic").touch()
    for name, version, fmt in zip(NAMES, ("1.2", "1.4", "1.4"), (0, 3, 8)):
        h = laspy.LasHeader(version=version, point_format=fmt)
        h.scales = np.array(SCALES)
        h.offsets = np.array(OFFSETS)
        h.uuid = uuid.UUID(int=101 + fmt)
        h.file_source_id = 2731
        if fmt == 3:
            keys = struct.pack("<12H", 1, 1, 0, 2, 1024, 0, 1, 1, 3072, 0, 1, 32654)
            h.vlrs.append(laspy.VLR(user_id="LASF_Projection", record_id=34735, record_data=keys))
        if fmt == 8:
            h.global_encoding.wkt = True
            h.vlrs.append(laspy.VLR(user_id="LASF_Projection", record_id=2112,
                                   description="Synthetic grid", record_data=WKT.encode() + b"\0"))
        a = laspy.LasData(h)
        a.X = np.array([-1000, 0, 100, 1500, 8500])
        a.Y = np.array([5, 0, -408, 19, 19999])
        a.Z = np.array([129, -3, 497, 8000, -1201])
        a.intensity = [0, 1, 257, 32768, 65535] if fmt else [0] * 5
        a.classification = [0, 2, 6, 17, 205 if fmt == 8 else 31]
        a.return_number = [1, 2, 1, 3, 10 if fmt == 8 else 5]
        a.number_of_returns = [1, 2, 2, 4, 12 if fmt == 8 else 5]
        a.synthetic = [0, 0, 1, 1, 0]
        a.key_point = [0, 1, 0, 1, 1]
        a.withheld = [1, 0, 0, 1, 0]
        a.scan_direction_flag = [1, 0, 1, 1, 0]
        a.edge_of_flight_line = [0, 1, 0, 1, 0]
        a.point_source_id = [0, 10, 20, 30, 65535]
        a.user_data = [0, 9, 100, 123, 255]
        if fmt:
            a.gps_time = [0.0, 14301.125, 0.5, 10.25, 567890.125]
            a.red = [0, 17, 2048, 63001, 65535]
            a.green = [0, 65535, 32768, 242, 9001]
            a.blue = [0, 65534, 0, 301, 9876]
        if fmt == 8:
            a.nir = [0, 257, 12345, 65534, 65535]
            a.overlap = [0, 1, 0, 1, 1]
            a.scanner_channel = [0, 1, 2, 3, 0]
            a.scan_angle = [-100, 40, 200, 300, -2000]
        else:
            a.scan_angle_rank = [-30, 0, 4, 11, 21]
        a.write(src / name, laz_backend=laspy.LazBackend.Lazrs)
    (src / "short.las").write_bytes((src / NAMES[0]).read_bytes()[:-1])
    return src


def scalar_fixtures(root):
    for name in ["byte", "word", "plain", "missing", "extra"]:
        fields = ["double x", "double y", "double z"]
        extras = [""] * 3
        if name != "plain":
            typ = "ushort" if name == "word" else "uchar"
            fields += [typ + " " + c for c in ("red", "green", "blue")]
            fields += ["ushort intensity", "uchar classification", "uchar intensity_valid"]
            extras = [" 0 0 0 0 0 1", " 17 127 255 255 2 1", " 255 0 1 65535 205 1"]
            if name == "word":
                fields += ["ushort nir"]
                extras = [" 0 0 0 0 0 1 0", " 1234 65535 257 255 2 1 12345", " 65535 0 1 65535 205 1 65535"]
            if name == "missing":
                extras[0] = " 0 0 0 0 0 0"
            if name == "extra":
                fields += ["float confidence"]
                extras = [x + " 0.5" for x in extras]
        rows = ["ply", "format ascii 1.0", "element vertex 3"] + ["property " + f for f in fields] + ["end_header"]
        rows.extend(" ".join(format(x, ".17g") for x in row) + extra for row, extra in zip(XYZ, extras))
        (root / (name + ".ply")).write_text("\n".join(rows) + "\n", encoding="ascii")


def invoke(cmd, expected=0):
    p = subprocess.run(cmd, capture_output=True, timeout=30)
    assert p.returncode == expected, (cmd[1], p.returncode, p.stdout, p.stderr)
    return json.loads(p.stdout if expected == 0 else p.stderr)


def read_working(file, src, meta, read):
    las = read(src)
    header, raw = file.read_bytes().split(b"end_header\n")
    lines = header.decode("utf-8").splitlines()
    assert lines[:2] == ["ply", "format binary_little_endian 1.0"] and "element vertex 5" in lines
    types = {"double": "<f8", "uchar": "u1", "ushort": "<u2"}
    dtype = [(s.split()[2], types[s.split()[1]]) for s in lines if s.startswith("property ")]
    data = np.frombuffer(raw, dtype=dtype)
    assert len(data) == 5 and meta["pointCount"] == 5
    assert meta["sourceSha256"] == sha(src) and meta["workingSha256"] == sha(file)
    assert meta["name"] == src.name and meta["pointFormat"] == las.point_format.id
    assert meta["minorVersion"] == las.header.version.minor and meta["compressed"] == las.header.are_points_compressed
    assert meta["offset"] == OFFSETS and meta["scale"] == SCALES
    assert np.array_equal(las.xyz, np.column_stack([data[k] for k in "xyz"]))
    for n in ("intensity", "classification", "return_number", "number_of_returns", "point_source_id",
              "gps_time", "nir"):
        assert (n in data.dtype.names) == (n in las.point_format.dimension_names)
        if n in data.dtype.names:
            assert np.array_equal(data[n], las[n])
    full = las.point_format.id != 0
    assert meta["validIntensityCount"] == 5 and meta["hasIntensity"] and meta["hasRgb"] == full
    assert meta["intensityRange"] == [0, 65535 if full else 0]
    codes = np.floor(0.5 + las.intensity.astype("f8") * 254 / 65535) + 1 if full else [128] * 5
    assert np.array_equal(data["gsw_point_intensity_code"], codes)
    for k in ("red", "green", "blue"):
        assert (k in data.dtype.names) == ("las_" + k in data.dtype.names) == full
        if full:
            assert np.array_equal(data["las_" + k], las[k])
            assert np.array_equal(data[k], np.floor(las[k].astype("f8") / 257 + .5))
    crs = {0: ("", ""), 3: ("EPSG:32654", "GeoTIFF"), 8: (WKT, "WKT")}[las.point_format.id]
    assert (meta["crs"], meta["crsEncoding"]) == crs


def crop(root, exe, src, compare):
    out = root / "crop"
    out.mkdir()
    def run(file, target, code=0):
        return invoke([exe, "--crop-point-cloud", file, target, "--bounds",
                       "649999.125,4499990,-122,650002.125,4500042,-118", "--grid", "2,1,1"], code)
    target = out / "2"
    assert not run(src / "short.las", target, 2)["ok"] and not target.exists()
    cases = []
    for i, name in enumerate(NAMES):
        file = src / name
        dest = out / str(i)
        message = run(file, dest)
        result = message["result"]
        assert message["ok"] and result == json.loads((dest / "crop.json").read_bytes())
        assert result["sourceSha256"] == sha(file) and result["sourcePoints"] == 5 and result["keptPoints"] == 4
        assert sorted(t["cell"] for t in result["tiles"]) == [0, 1]
        for tile in result["tiles"]:
            cell = tile["cell"]
            assert cell in (0, 1)
            indices = [[0, 1, 2], [3]][cell]
            assert tile["count"] == tile["validIntensityCount"] == len(indices)
            assert tile["validColorCount"] == (len(indices) if i else 0)
            assert tile["intensityRange"] == ([[0, 257], [32768, 32768]][cell] if i else [0, 0])
            cases.append(dict(source=name, indices=indices, **compare(file, dest / tile["file"], indices)))
    before = {p.name: sha(p) for p in target.iterdir()}
    assert not run(src / NAMES[2], target, 2)["ok"]
    assert before == {p.name: sha(p) for p in target.iterdir()}
    return cases


def transaction(root, src, exe, read, compare):
    # Exercise the exact QCoreApplication worker dispatch outside the GUI.
    def worker(name, request, expected):
        folder = root / name
        folder.mkdir()
        request.update(schema="gsw.las_worker/1", language="en_US")
        (folder / "request.json").write_text(json.dumps(request), encoding="utf-8")
        if name == "las-points-cancel":
            (folder / "cancel").write_bytes(b"1")
        p = subprocess.run([exe, "--internal-las-transaction", folder], capture_output=True, timeout=30)
        assert p.returncode == expected
        result = json.loads((folder / "result.json").read_bytes())
        assert result["method"] == request["method"] and result["ok"] == (expected == 0)
        return result, folder
    file = src / NAMES[2]
    req = {"method": "import", "source": str(file)}
    result, folder = worker("las-points-cancel", dict(req), 2)
    assert not (folder / "points.ply").exists() and not (folder / "source.lasblob").exists()
    result, folder = worker("las-points-success", dict(req), 0)
    meta = result["metadata"]
    work = folder / "points.ply"
    read_working(work, file, meta, read)
    assert (folder / "source.lasblob").read_bytes() == file.read_bytes()
    _, export = worker(".gsw-las-job-full", dict(method="export", source=str(work), metadata=meta,
                                                compressed=False, maskBits=0), 0)
    (export / "encoded").rename(export / "encoded.las")
    return compare(file, export / "encoded.las")


def scalar(root, probe, read):
    scalar_fixtures(root)
    inputs = {f: sha(f) for f in root.glob("*.ply")}
    invoke([probe, "scalar", root])
    assert all(sha(f) == h for f, h in inputs.items())
    for name in ("missing", "extra"):
        assert (root / (name + ".laz")).read_bytes() == b"KEEP"
    results = []
    for name, fmt in (("byte", 7), ("word", 8), ("plain", 6)):
        cloud = read(root / (name + ".laz"))
        assert str(cloud.header.version) == "1.4" and cloud.point_format.id == fmt
        delta = abs(cloud.xyz - XYZ).max(axis=0)
        half = cloud.header.scales / 2
        assert np.all(delta <= half + np.spacing(abs(XYZ).max(axis=0)))
        assert np.all(np.asarray(cloud.return_number) == 1) and np.all(np.asarray(cloud.number_of_returns) == 1)
        if name != "plain":
            colors = np.column_stack((cloud.red, cloud.green, cloud.blue))
            assert np.array_equal(cloud.classification, [0, 2, 205]) and np.array_equal(cloud.intensity, [0, 255, 65535])
            if name == "word":
                assert np.array_equal(colors, [[0, 0, 0], [1234, 65535, 257], [65535, 0, 1]])
                assert np.array_equal(cloud.nir, [0, 12345, 65535])
            else:
                assert np.array_equal(colors, np.array([[0, 0, 0], [17, 127, 255], [255, 0, 1]]) * 257)
        else:
            assert not np.any(cloud.intensity) and not np.any(cloud.classification)
            assert "red" not in cloud.point_format.dimension_names
        results.append(dict(name=name, fmt=fmt, max_error=delta.tolist(), half_step=half.tolist()))
    return results



def inspect_archive(package, src, details, masked):
    with zipfile.ZipFile(package) as z:
        assert z.testzip() is None
        doc = json.loads(z.read("project.json"))
        layers = doc["sceneCollection"]["objects"]
        assert len(layers) == len(details) == 3
        for i, (layer, state) in enumerate(zip(layers, details)):
            assert layer["id"] == state["id"] and layer["lasCloud"] == state["metadata"]
            assert layer["intensityView"] == (i != 1)
            assert bool(layer.get("pointEditKey")) == (masked and i == 2)
            relative = "data/" + layer["path"]
            assert relative.endswith("/points.ply")
            raw = relative.rsplit("/", 1)[0] + "/source.lasblob"
            assert z.read(raw) == (src / NAMES[i]).read_bytes()
            assert hashlib.sha256(z.read(relative)).hexdigest() == layer["lasCloud"]["workingSha256"]
        edits = [n for n in z.namelist() if n.startswith("data/.gsw/point-edits/") and n.endswith(".bin")]
        assert len(edits) == int(masked)
        if masked:
            assert edits[0].endswith("/" + layers[2]["pointEditKey"] + ".bin")
        return doc["packageRevision"]

def execute(root, probe, exe, read, compare):
    src = fixtures(root)
    hashes = {f.name: sha(f) for f in src.iterdir()}
    result = dict(synthetic_source_sha256=hashes)
    result["crop"] = crop(root, exe, src, compare)
    result["worker"] = transaction(root, src, exe, read, compare)
    result["scalar"] = scalar(root, probe, read)
    invoke([probe, "create", root])
    # Remove access via the original paths by moving only our generated inputs.
    travel = root / "travel"
    travel.mkdir()
    project = travel / "full.gsw"
    (root / "full.gsw").rename(project)
    src.rename(root / "away-external")
    src = root / "away-external"
    (root / "project").rename(root / "away-project")
    before = sha(project)
    rounds = []
    for op in ["reopen", "masked"]:
        if op == "masked":
            cut = sha(travel / "cut.gsw")
        details = invoke([probe, op, root])
        assert len(set(d["id"] for d in details)) == 3
        if op == "reopen":
            prior = details
            rev = inspect_archive(project, src, details, False)
        else:
            assert prior == details and sha(travel / "cut.gsw") == cut
            assert rev != inspect_archive(travel / "cut.gsw", src, details, True)
        for i, name in enumerate(NAMES):
            entry = details[i]
            stem = op + str(i)
            read_working(root / (stem + ".ply"), src / name, entry["metadata"], read)
            dest = root / (stem + (".las" if i == 1 else ".laz"))
            indices = [0, 2, 4] if op == "masked" and i == 2 else list(range(5))
            rounds.append(dict(source=name, version=op, indices=indices, declared=entry["declared"],
                               unit_enum=entry["unit"], crs=entry["metadata"]["crs"],
                               working_sha256=entry["metadata"]["workingSha256"],
                               **compare(src / name, dest, indices)))
        assert sha(project) == before
    assert hashes == {f.name: sha(f) for f in src.iterdir()}
    result["packages"] = {"distinct_revisions": 2, "raw_copies": 6, "working_ply": 6, "mask_records": [0, 1]}
    result["reopened"] = rounds
    return result


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Enable Python assertions")
    probe, exe, qa = [Path(p).resolve() for p in sys.argv[1:]]
    sys.path.insert(0, str(qa))
    from check_exchange import compare, read
    with tempfile.TemporaryDirectory(prefix="rc101-") as tmp:
        root = Path(tmp)
        for label, rel in [("HOME", "home"), ("GSW_UNTITLED_ROOT", "sessions"), ("TMPDIR", "scratch"),
                           ("XDG_DATA_HOME", "data"), ("XDG_CACHE_HOME", "cache"), ("XDG_CONFIG_HOME", "settings")]:
            (root / rel).mkdir()
            os.environ[label] = str(root / rel)
        print(json.dumps(execute(root, probe, exe, read, compare), indent=2, ensure_ascii=False))
