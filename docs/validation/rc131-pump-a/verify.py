"""Pump A representation check, Linux CPU only. No file discovery or network.
© Copyright 2008, Carnahan-Proctor and Cross, Inc. No data included.
https://e57-3d-imgfmt.sourceforge.net/data.html sections 2–4, 17.
"""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import resource
import struct
import subprocess
import tempfile
import xml.etree.ElementTree as ET

import numpy as np

FILES = (
    ("pumpACartesian.e57", 5261312, "cb062c6630033a654745c52ef32a1981405be6e41b15c28b5482dc85a2bb1af6"),
    ("pumpASpherical.e57", 5168128, "268b42e69bbbad85703933f24626b97736ec703b0a7c34550dcb6ed0830317e3"),
    ("pumpARowColumnIndex.e57", 6192128, "6779a214e1a642a14aa449aaeb3348cc747d32bf7a1f43be96c161bf355e5334"),
    ("pumpARowColumnIndexNoInvalidPoints.e57", 2596864, "a3cb24cfbfa62bea2f6d27831f3ea4e5b3fcb065ae2b364595a4eb6e6c7f1783"),
)
BLOCK = 16384
XYZ = ["cartesianX", "cartesianY", "cartesianZ"]
RAE = ["sphericalRange", "sphericalAzimuth", "sphericalElevation"]


def digest(p):
    with p.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def identity(p):
    s = p.stat()
    return s.st_size, digest(p), s.st_mtime_ns


def blocks(n):
    for start in range(0, n, BLOCK):
        yield start, min(BLOCK, n - start)


def maxabs(a):
    return float(np.abs(a).max(initial=0))


def vec(node, prefix, keys):
    return np.array([float(node.find(prefix + "/" + k).text or 0) for k in keys])


def schema(path, polar, indexed):
    # Physical page offsets include the last four checksum bytes per page.
    # The separate native raw integer reader uses the codec's normal CRC checks.
    with path.open("rb") as f:
        sig, major, minor, n, off, length, page = struct.unpack("<8sIIQQQQ", f.read(48))
        assert (sig, major, minor, n, page) == (b"ASTM-E57", 1, 0, path.stat().st_size, 1024)
        xml = bytearray()
        while len(xml) < length:
            f.seek(off)
            size = min(length - len(xml), page - 4 - off % page)
            assert size > 0
            xml.extend(f.read(size))
            off += size + 4
    tree = ET.fromstring(xml)
    for tag in tree.iter():
        tag.tag = tag.tag.split("}")[-1]
    s, = list(tree.find("data3D"))
    fields = s.find("points/prototype")
    axes = RAE if polar else XYZ
    flag = "sphericalInvalidState" if polar else "cartesianInvalidState"
    expected = axes + ["intensity", "colorRed", "colorGreen", "colorBlue", flag]
    if indexed:
        expected += ["rowIndex", "columnIndex"]
    assert sorted(x.tag for x in fields) == sorted(expected)
    nums = [fields.find(k) for k in axes + ["intensity"]]
    assert all(x.get("type") == "ScaledInteger" and float(x.get("offset", 0)) == 0 for x in nums)
    scale = np.array([float(x.get("scale")) for x in nums])
    assert np.array_equal(scale, [1e-6]*3 + [1/32767])
    assert list(vec(s, "indexBounds", ("columnMinimum", "rowMinimum"))) == [0, 0]
    assert list(vec(s, "indexBounds", ("columnMaximum", "rowMaximum"))) == [344, 1073]
    for ch in ["Red", "Green", "Blue"]:
        assert list(vec(s, "colorLimits", ("color"+ch+"Minimum", "color"+ch+"Maximum"))) == [0, 255]
    assert s.find("pose") is None and not tree.findtext("coordinateMetadata")
    assert s.findtext("guid") and tree.findtext("guid")
    return int(s.find("points").get("recordCount")), scale, s.findtext("guid"), tree.findtext("guid")


def header(f):
    assert f.readline() == b"ply\n" and f.readline() == b"format binary_little_endian 1.0\n"
    assert f.readline() == b"comment unit m\n"
    prefix = b"comment gsw_e57_station "
    line = f.readline().strip()
    assert line.startswith(prefix)
    meta = json.loads(base64.b64decode(line[len(prefix):], validate=True))
    assert meta["schema"] == "gsw.e57_station/1" and meta["index"] == 1
    n = f.readline().split()
    assert n[:2] == [b"element", b"vertex"]
    names = "x y z red green blue e57_color_red e57_color_green e57_color_blue e57_color_valid intensity e57_intensity_valid gsw_e57_intensity_code"
    types = ["double"]*3 + ["uchar"]*3 + ["double"]*3 + ["uchar", "double", "uchar", "uchar"]
    for field, typ in zip(names.split(), types, strict=True):
        assert f.readline().decode().split() == ["property", typ, field]
    assert f.readline() == b"end_header\n"
    return meta, int(n[2])


def read_rows(f, k):
    dt = np.dtype([("xyz", "<3f8"), ("display", "3u1"), ("rgb", "<3f8"), ("cv", "u1"),
                   ("amp", "<f8"), ("iv", "u1"), ("code", "u1")])
    return np.frombuffer(f.read(dt.itemsize*k), dtype=dt, count=k)


def sphere(rae):
    # Compose two complex rotations independently of cc_e57::cartesian.
    r, a, e = rae.T
    vertical = r * np.exp(1j*e)
    horizontal = vertical.real * np.exp(1j*a)
    return np.column_stack((horizontal.real, horizontal.imag, vertical.imag))


def validate(path, index, probe, root):
    polar, indexed = index == 1, index >= 2
    n, scale, guid, file_guid = schema(path, polar, indexed)
    stage = root/f"s{index}"
    subprocess.run([probe, "import", path, stage], check=True, timeout=60)
    raw = np.empty((n, 10), dtype="<i8")
    with subprocess.Popen([probe, "records", path], stdout=subprocess.PIPE) as proc:
        for start, k in blocks(n):
            raw[start:start+k] = np.frombuffer(proc.stdout.read(k*80), "<i8", count=k*10).reshape(k, 10)
        assert proc.stdout.read(1) == b"" and proc.wait(timeout=15) == 0
    state = raw[:, 9]
    assert ((0 <= state) & (state <= 2)).all()
    valid = state == 0
    if indexed:
        row, col = raw[:, 7], raw[:, 8]
        assert (row >= 0).all() and (row < 1074).all() and (col >= 0).all() and (col < 345).all()
        cell = col*1074 + row
        assert np.unique(cell).size == n
    else:
        assert (raw[:, 7:9] == -1).all()
        cell = None
    values = raw[valid, :7]
    local = values[:, :3]*scale[:3]
    amp, rgb = values[:, 3]*scale[3], values[:, 4:7]
    expected = sphere(local) if polar else local
    with (stage/"station.ply").open("rb") as f:
        m, count = header(f)
        assert count == len(values) == m["pointCount"] == m["validIntensityCount"]
        assert m["sourcePointCount"] == n and m["sourceFile"] == path.name
        assert m["guid"] == guid and m["fileGuid"] == file_guid and m["pointFrame"] == "file"
        assert m["poseProvided"] is False and m["rotationWxyz"] == [1, 0, 0, 0]
        assert m["translationMetres"] == [0, 0, 0] and not m["coordinateMetadata"]
        assert m["hasIntensity"] and m["hasRgb"] and m["rgbMaximum"] == 255
        out = read_rows(f, count)
        assert not f.read(1)
    lo, hi = float(amp.min()), float(amp.max())
    assert hi > lo and maxabs(np.subtract(m["intensityRange"], [lo, hi])) <= 1e-15
    byte = np.floor(255*((amp-lo)/(hi-lo)) + 0.5)
    assert np.array_equal(1 + np.floor(byte*254/255 + 0.5), out["code"])
    assert np.array_equal(out["rgb"], rgb) and np.array_equal(out["display"], rgb)
    assert (out["cv"] == 1).all() and (out["iv"] == 1).all()
    error = maxabs(out["xyz"] - expected)
    assert error <= 1e-10 and maxabs(out["amp"] - amp) <= 1e-15
    report = dict(file=path.name, stored=n, state_0_1_2=np.bincount(state, minlength=3).tolist(),
                  kept=count, pose_provided=False, indexed=indexed, original_valid_order=True,
                  valid_zero_intensity=int((amp == 0).sum()), valid_black=int((rgb == 0).all(axis=1).sum()),
                  import_max_component_m=error, intensity_range=[lo, hi])
    if polar:
        x, y, z = out["xyz"].T
        h = np.hypot(x, y)
        assert (h > 0).all() and (local[:, 0] > 0).all()
        dr = maxabs(np.hypot(h, z) - local[:, 0])
        da = maxabs(np.angle(np.exp(1j*(np.arctan2(y, x)-local[:, 1]))))
        de = maxabs(np.arctan2(z, h) - local[:, 2])
        assert max(dr, da, de) < 1e-10
        report.update(inverse_range_max_m=dr, inverse_azimuth_max_rad=da, inverse_elevation_max_rad=de)
    return report, dict(guid=guid, file_guid=file_guid, cell=cell, valid=valid, values=values,
                        local=local, xyz=expected)


def unique_attributes(item):
    # Exact raw, unscaled integer measurements. No position, stream offset or
    # assumption of common culling enters this key.
    i, r, g, b = item["values"][:, 3:].T
    assert (i >= 0).all() and (i <= 32767).all()
    for c in (r, g, b):
        assert (c >= 0).all() and (c <= 255).all()
    keys, first, freq = np.unique((i << 24) | (r << 16) | (g << 8) | b,
                                  return_index=True, return_counts=True)
    single = freq == 1
    return keys[single], first[single]


def compare(items):
    cart, sphere_data, dense, sparse = items
    assert len({x["guid"] for x in items}) == 1
    assert len({x["file_guid"] for x in items}) == 4
    # The two structured files explicitly encode row and column. Validate the
    # sets before comparing measurements. Never infer the missing rows as zeros.
    total = 345*1074
    assert len(dense["cell"]) == total
    dense_ids = dense["cell"][dense["valid"]]
    sparse_ids = sparse["cell"][sparse["valid"]]
    omitted = np.setdiff1d(dense["cell"], sparse["cell"], assume_unique=True)
    assert np.array_equal(omitted, np.sort(dense["cell"][~dense["valid"]]))
    assert sparse["valid"].all()
    left, right = np.argsort(dense_ids), np.argsort(sparse_ids)
    assert np.array_equal(dense_ids[left], sparse_ids[right])
    assert np.array_equal(dense["values"][left], sparse["values"][right])
    grid = dict(rows=1074, columns=345, dense_cells=total, sparse_cells=len(sparse_ids),
                omitted=len(omitted), omitted_equals_invalid=True, common_exact_integer_rows=len(left),
                equal_valid_stream_order=bool(np.array_equal(dense_ids, sparse_ids)))

    # The two unstructured files carry bounds but no per-record row/column.
    # Bridge only distinct measurement keys shared by all four representations.
    sets = [unique_attributes(v) for v in items]
    shared = sets[0][0]
    for keys, _ in sets[1:]:
        shared = np.intersect1d(shared, keys, assume_unique=True)
    assert len(shared) == 131374  # Frozen sample regression only.
    c, s, d, t = [pos[np.searchsorted(keys, shared)] for keys, pos in sets]
    assert np.array_equal(dense_ids[d], sparse_ids[t])
    assert np.array_equal(cart["values"][c], dense["values"][d])
    assert np.array_equal(cart["values"][c, 3:], sphere_data["values"][s, 3:])
    # Conservative one stored tick per Cartesian component, one range tick
    # and one tick for each rotation (arc length bound). This is a file
    # comparison diagnostic, never a product or survey accuracy tolerance.
    r = sphere_data["local"][s, 0]
    allowance = (np.sqrt(3.)+1+2*r)*1e-6 + 1e-12
    delta = cart["xyz"][c] - sphere_data["xyz"][s]
    residual = np.linalg.norm(delta, axis=1)
    consistent = residual <= allowance
    # A shifted pairing is a negative control only.
    shifted = np.linalg.norm(np.roll(cart["xyz"][c], 1, axis=0) - sphere_data["xyz"][s], axis=1)
    assert consistent.all() and not (shifted <= allowance).any()
    bridge = dict(unique_keys_by_file=[len(k) for k, _ in sets],
                  common_unique_intensity_rgb=len(shared), exact_indexed_cartesian_rows=len(c),
                  excluded_valid_cartesian=len(cart["values"])-len(c),
                  within_tick_envelope=int(consistent.sum()), outside_tick_envelope=int((~consistent).sum()),
                  shifted_control_within_envelope=int((shifted <= allowance).sum()),
                  max_abs_component_m=maxabs(delta), max_norm_m=float(residual.max()),
                  median_norm_m=float(np.median(residual)), p95_norm_m=float(np.quantile(residual, .95)),
                  max_fraction_of_tick_envelope=float((residual/allowance).max()))
    return dict(distinct_file_guids=4, shared_nonempty_scan_guid=True, indexed=grid, unique_bridge=bridge)
def crop(probe, root):
    source = root/"s1/station.ply"
    before = identity(source)
    with source.open("rb") as f:
        meta, n = header(f)
        data = read_rows(f, n)
    # One small closed box, including real boundary points. Never publish the bounds.
    xyz = data["xyz"]
    low, high = xyz.min(axis=0), xyz.max(axis=0)
    high[0] = np.partition(xyz[:, 0], n//100)[n//100]
    keep = ((low <= xyz) & (xyz <= high)).all(axis=1)
    selected = int(keep.sum())
    assert 0 < selected < n
    dest = root/"out"
    args = [probe, "--crop-point-cloud", source, dest, "--bounds",
            ",".join(format(x, ".17g") for x in (*low, *high))]
    run = subprocess.run(args, capture_output=True, timeout=90)
    assert run.returncode == 0 and json.loads(run.stdout)["ok"], "crop export"
    manifest = json.loads((dest/"crop.json").read_bytes())
    assert manifest == json.loads(run.stdout)["result"]
    assert manifest["sourceSha256"] == before[1] and manifest["sourcePoints"] == n
    assert manifest["keptPoints"] == selected and len(manifest["tiles"]) == 1
    tile = manifest["tiles"][0]
    assert tile["file"] == "crop.ply" and tile["count"] == selected
    assert tile["validColorCount"] == tile["validIntensityCount"] == selected
    final = dest/tile["file"]
    with final.open("rb") as f:
        after, n_out = header(f)
        assert after == dict(meta, pointCount=selected, validIntensityCount=selected, cropTile=tile["file"])
        assert n_out == selected and f.read() == data[keep].tobytes()
    output = [final, dest/"crop.json"]
    saved = list(map(identity, output))
    retry = subprocess.run(args, capture_output=True, timeout=90)
    assert retry.returncode == 2 and not json.loads(retry.stderr)["ok"]
    subprocess.run([probe, "reopen", final, root/"project"], check=True, timeout=90)
    assert saved == list(map(identity, output)) and before == identity(source)
    return dict(source=FILES[1][0], station=1, source_points=n, kept=selected, source_digest_verified=True,
                row_bytes_and_order_equal=True, closed_bounds=True, export_exit=run.returncode,
                existing_directory_exit=retry.returncode, original_and_export_unchanged=True,
                gsw_reopened_same_layer_id_station_and_bytes=True)


def main():
    if not __debug__:
        raise SystemExit("Run without -O. Assertions are required.")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--probe", type=Path, required=True)
    args = parser.parse_args()
    probe = args.probe.resolve(strict=True)
    paths = [(args.data/name).resolve(strict=True) for name, _, _ in FILES]
    before = list(map(identity, paths))
    assert [x[:2] for x in before] == [v[1:] for v in FILES]
    os.umask(0o077)
    with tempfile.TemporaryDirectory(prefix="pump-a-") as temp:
        root = Path(temp).resolve()
        for k in ("HOME", "TMPDIR", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME"):
            (root/k).mkdir()
            os.environ[k] = str(root/k)
        results, items = zip(*(validate(path, i, probe, root) for i, path in enumerate(paths)))
        # Check the measured denominators for these hashes, with no
        # assumptions about culling, order or labels on any other file.
        assert [r["state_0_1_2"] for r in results] == [[155201, 0, 215329]]*3 + [[155201, 0, 0]]
        correspondence = compare(items)
        exported = crop(probe, root)
        assert exported["kept"] == 1553
        assert list(map(identity, paths)) == before
        receipt = dict(files=results, comparisons=correspondence, crop=exported,
                       original_size_digest_and_mtime_preserved=True,
                       probe_sha256=digest(probe), block_records=BLOCK,
                       driver_peak_rss_kib=resource.getrusage(resource.RUSAGE_SELF).ru_maxrss,
                       working_ply_bytes=sum((root/f"s{i}"/"station.ply").stat().st_size for i in range(4)))
    print(json.dumps(receipt, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
