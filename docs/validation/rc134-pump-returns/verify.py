"""Pump A multi-return and extension check, Linux CPU only. No file discovery or network.
© Copyright 2008, Carnahan-Proctor and Cross, Inc. No data included.
https://e57-3d-imgfmt.sourceforge.net/data.html sections 5, 8, 9, 17.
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
    ("pumpARowColumnIndex3ReturnIndex.e57", 8131584, "c705b2d16098a97d902f39363e227a4356f308279a016bc956457e680663607b"),
    ("pumpAVisualReferenceImage.e57", 4110336, "d45bebb09f7326610f950b2808103824187c20260bcc498ba9c4873d5ff1689a"),
    ("pumpARowColumnIndexWithExtensions.e57", 3067904, "b0995500601caf80bd0c30ff7a0c1e8fa6db383fd788a82b5fe1904645b439fb"),
)
BLOCK = 16384
XYZ = ["cartesianX", "cartesianY", "cartesianZ"]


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


def schema(path, index):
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
    main_ns = tree.tag.split("}")[0] + "}"
    extensions = [x.tag.split("}")[-1] for x in tree.iter() if not x.tag.startswith(main_ns)]
    extras = ["extraField1", "extraField2", "extraField3"]
    if index == 2:
        assert len(extensions) == 9 and all(x in extensions for x in extras)
    else:
        assert not extensions
    for tag in tree.iter():
        tag.tag = tag.tag.split("}")[-1]
    s, = list(tree.find("data3D"))
    cv = s.find("points")
    fields = cv.find("prototype")
    images = tree.findall("images2D/vectorChild")
    if index == 1:
        image, = images
        jpeg = image.find("visualReferenceRepresentation/jpegImage")
        assert jpeg.get("type") == "Blob" and int(jpeg.get("length")) > 0
    else:
        assert not images
    expected = XYZ + ["intensity", "colorRed", "colorGreen", "colorBlue"]
    if index == 0:
        expected.extend(["returnIndex", "returnCount"])
        assert list(vec(s, "indexBounds", ("returnMinimum", "returnMaximum"))) == [0, 2]
    expected.extend(["rowIndex", "columnIndex", "cartesianInvalidState"])
    if index == 2:
        for at, field in zip((2, 4, 11), extras, strict=True):
            expected.insert(at, field)
    assert [x.tag for x in fields] == expected
    nums = [fields.find(k) for k in XYZ + ["intensity"]]
    assert all(x.get("type") == "ScaledInteger" and float(x.get("offset", 0)) == 0 for x in nums)
    scale = np.array([float(x.get("scale")) for x in nums])
    assert np.array_equal(scale, [1e-6]*3 + [1/32767])
    assert list(vec(s, "indexBounds", ("columnMinimum", "rowMinimum"))) == [0, 0]
    assert list(vec(s, "indexBounds", ("columnMaximum", "rowMaximum"))) == [344, 1073]
    for ch in ["Red", "Green", "Blue"]:
        assert list(vec(s, "colorLimits", ("color"+ch+"Minimum", "color"+ch+"Maximum"))) == [0, 255]
    assert s.find("pose") is None and not tree.findtext("coordinateMetadata")
    assert s.findtext("guid") and tree.findtext("guid")
    return cv, scale, s.findtext("guid"), tree.findtext("guid"), s.findtext("name", "")


def packed_check(path, cv, raw):
    # Only these SHA-pinned fixtures. A separate physical-file path does
    # not rely on libE57Format for field ordering or value decoding.
    assert not len(cv.find("codecs"))
    fields = list(cv.find("prototype"))
    pages = np.fromfile(path, dtype="u1").reshape(-1, 1024)
    data = pages[:, :1020].tobytes()
    start = int(cv.get("fileOffset"))
    assert start == 48
    kind, length, first, ix = struct.unpack_from("<B7xQQQ", data, start)
    assert kind == 1 and ix == 0 and first == start + 32
    pos, end, packets = first, start + length, 0
    streams = [bytearray() for _ in fields]
    while pos < end:
        type_id, flags, minus1, width = struct.unpack_from("<BBHH", data, pos)
        assert type_id == 1 and flags == 0 and width == len(fields)
        sizes = struct.unpack_from("<" + "H"*width, data, pos+6)
        offset = pos + 6 + width*2
        for stream, size in zip(streams, sizes, strict=True):
            stream.extend(data[offset:offset+size])
            offset += size
        pos += minus1 + 1
        assert 0 <= pos-offset < 4
        packets += 1
    assert pos == end
    n = int(cv.get("recordCount"))
    names = ("cartesianX cartesianY cartesianZ intensity colorRed colorGreen colorBlue rowIndex "
             "columnIndex cartesianInvalidState returnIndex returnCount extraField1 extraField2 extraField3").split()
    for field, stream in zip(fields, streams, strict=True):
        minimum, maximum = int(field.get("minimum")), int(field.get("maximum"))
        bits = (maximum - minimum).bit_length()
        packed = np.unpackbits(np.frombuffer(stream, dtype="u1"), bitorder="little")
        assert 0 <= len(packed) - n*bits < 64 and not packed[n*bits:].any()
        weights = 1 << np.arange(bits, dtype=np.int64)
        values = packed[:n*bits].reshape(n, bits) @ weights + minimum
        assert (values <= maximum).all()
        assert np.array_equal(values, raw[:, names.index(field.tag)]), field.tag
    return dict(data_packets=packets, fields=len(fields), integers_matched=n*len(fields))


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


def validate(path, index, probe, root):
    cv, scale, guid, file_guid, name = schema(path, index)
    n = int(cv.get("recordCount"))
    stage = root/f"s{index}"
    subprocess.run([probe, "import", path, stage], check=True, timeout=60)
    raw = np.empty((n, 15), dtype="<i8")
    with subprocess.Popen([probe, "records", path], stdout=subprocess.PIPE) as proc:
        for start, k in blocks(n):
            raw[start:start+k] = np.frombuffer(proc.stdout.read(k*120), "<i8", count=k*15).reshape(k, 15)
        assert proc.stdout.read(1) == b"" and proc.wait(timeout=15) == 0
    direct = packed_check(path, cv, raw)
    state = raw[:, 9]
    assert (state == 0).all()  # These files only. No per-channel missing fields in prototype.
    row, col = raw[:, 7], raw[:, 8]
    assert (row >= 0).all() and (row < 1074).all() and (col >= 0).all() and (col < 345).all()
    cell = col*1074 + row
    ids, counts = np.unique(cell, return_counts=True)
    assert len(ids) == 155201 and (counts == (3 if index == 0 else 1)).all()
    values = raw[:, :7]
    expected = values[:, :3]*scale[:3]
    amp, rgb = values[:, 3]*scale[3], values[:, 4:7]
    with (stage/"station.ply").open("rb") as f:
        m, count = header(f)
        assert count == len(values) == m["pointCount"] == m["validIntensityCount"]
        assert m["sourcePointCount"] == n and m["sourceFile"] == path.name
        assert m["guid"] == guid and m["fileGuid"] == file_guid and m["pointFrame"] == "file"
        assert m["poseProvided"] is False and m["rotationWxyz"] == [1, 0, 0, 0]
        assert m["translationMetres"] == [0, 0, 0] and not m["coordinateMetadata"]
        assert m["hasIntensity"] and m["hasRgb"] and m["rgbMaximum"] == 255
        assert m["name"] == name
        assert set(m) == set(("schema index name guid fileGuid sourceFile coordinateMetadata poseProvided "
                              "rotationWxyz translationMetres pointFrame sourcePointCount pointCount hasRgb "
                              "hasIntensity validIntensityCount intensityRange rgbMaximum").split())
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
                  kept=count, distinct_cells=len(ids), direct_bitstream=direct, pose_provided=False,
                  original_valid_order=True, valid_zero_intensity=int((amp == 0).sum()),
                  valid_black=int((rgb == 0).all(axis=1).sum()), import_max_component_m=error,
                  intensity_max_error=maxabs(out["amp"] - amp), rgb_and_display_exact=True,
                  flags_and_display_codes_exact=True, station_identity_checked=True,
                  visual_reference_jpeg_declared=index == 1, work_ply_fields=13,
                  work_ply_grid_returns_and_extensions=False)
    # Count coincident observations separately from repeated grid cells.
    # Ordered equality above checks every occurrence, including duplicates.
    positions = np.ascontiguousarray(raw[:, :3]).view("V24").ravel()
    report["repeated_xyz_beyond_first"] = n - np.unique(positions).size
    order = np.lexsort((raw[:, 10], cell))
    first = order
    if index == 0:
        groups = order.reshape(-1, 3)
        assert (raw[:, 11] == 3).all() and (raw[groups, 10] == [0, 1, 2]).all()
        assert (cell[groups] == ids[:, None]).all()
        first = groups[:, 0]
        assert (raw[groups, 3:7] == raw[first, None, 3:7]).all()
        distances = {}
        for left, right in [(0, 1), (1, 2), (0, 2)]:
            a, b = groups[:, left], groups[:, right]
            delta = np.linalg.norm((raw[b, :3]-raw[a, :3])*scale[:3], axis=1)
            assert (delta > 0).all()
            assert maxabs(np.linalg.norm(out["xyz"][b]-out["xyz"][a], axis=1)-delta) <= 1e-10
            distances[f"{left}_to_{right}"] = [float(delta.min()), float(np.median(delta)), float(delta.max())]
        # Negative control. A cyclic within-cell reassignment would keep
        # RGB, intensity and totals unchanged. XYZ must detect it every time.
        rotated = np.roll(groups, 1, axis=1).ravel()
        wrong_matches = int(np.all(out["xyz"][rotated] == expected[order], axis=1).sum())
        assert wrong_matches == 0
        report.update(cyclic_negative_control_xyz_matches=wrong_matches,
                      returns_by_index=np.bincount(raw[:, 10]).tolist(), complete_triples=len(groups),
                      same_intensity_rgb_in_each_triple=True, separation_min_median_max_m=distances)
    else:
        assert (raw[:, 10:12] == -1).all()
    if index == 2:
        cardinalities = [len(np.unique(v)) for v in raw[:, 12:].T]
        assert cardinalities == [256]*3
        report.update(extension_cardinalities=cardinalities, extension_positions_zero_based=[2, 4, 11])
    else:
        assert (raw[:, 12:] == -1).all()
    item = dict(guid=guid, file_guid=file_guid, ids=ids, first=raw[first, :7])
    if index == 0:
        item.update(cell=cell, ret=raw[:, 10].copy())
    return report, item


def compare(items):
    # Compare numerical tuples on common *file-local* keys, never identify
    # scans with each other or treat any file as physical truth.
    a, b, c = items
    assert len({x["guid"] for x in items}) == len({x["file_guid"] for x in items}) == 3
    assert np.array_equal(a["ids"], b["ids"]) and np.array_equal(b["ids"], c["ids"])
    assert np.array_equal(a["first"], b["first"])
    diff = c["first"] - b["first"]
    return dict(distinct_scan_guids=3, distinct_file_guids=3, identical_cell_sets=True,
                return0_vs_visual_exact_tuples=len(b["ids"]),
                visual_vs_extensions_exact_tuples=int((diff == 0).all(axis=1).sum()),
                visual_vs_extensions_xyz_unequal=int((diff[:, :3] != 0).any(axis=1).sum()),
                visual_vs_extensions_max_component_ticks=int(np.abs(diff[:, :3]).max()),
                visual_vs_extensions_intensity_rgb_unequal=int((diff[:, 3:] != 0).any(axis=1).sum()))


def crop(probe, root, item):
    source = root/"s0/station.ply"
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
    # Associate export rows by the verified native order, for QA only.
    by_return = np.bincount(item["ret"][keep], minlength=3)
    cells, hits = np.unique(item["cell"][keep], return_counts=True)
    by_size = np.bincount(hits, minlength=4)[1:]
    assert (by_return > 0).all() and by_size[2] > 0 and by_size @ [1, 2, 3] == selected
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
    return dict(source=FILES[0][0], station=1, source_points=n, kept=selected, source_digest_verified=True,
                per_return=by_return.tolist(), distinct_cells=len(cells), cells_by_1_2_3_kept=by_size.tolist(),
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
        assert [r["kept"] for r in results] == [465603, 155201, 155201]
        correspondence = compare(items)
        exported = crop(probe, root, items[0])
        assert list(map(identity, paths)) == before
        receipt = dict(files=results, comparisons=correspondence, crop=exported,
                       original_size_digest_and_mtime_preserved=True,
                       probe_sha256=digest(probe), block_records=BLOCK,
                       driver_peak_rss_kib=resource.getrusage(resource.RUSAGE_SELF).ru_maxrss,
                       working_ply_bytes=sum((root/f"s{i}"/"station.ply").stat().st_size for i in range(3)))
    print(json.dumps(receipt, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
