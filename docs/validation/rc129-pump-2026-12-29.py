"""Linux QA for the pinned Pump pair. See the matching rc129 report before use.
Test data © 2008 Carnahan-Proctor and Cross, Inc. No scan included.
https://e57-3d-imgfmt.sourceforge.net/data.html sections 7 and 17.
"""
import argparse
import base64
import hashlib
import itertools
import json
import os
from pathlib import Path
import resource
import struct
import subprocess
import tempfile
import xml.etree.ElementTree as ET

import numpy as np

PTX = (94464444, "02fbb5f6d8978d068b6397a1a33bb18dda487f4ded7ee4ab06c7d595f6a538d4")
E57 = (52496384, "5b582e9247979a29ac7cccb6afa942e632d84f91867130f094fa488629e3c124")
BLOCK = 16384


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


def rotate(v, q):
    # Quaternion sandwich product in vector form. Input is w,x,y,z.
    cross = np.cross(q[1:], v)
    return v + 2 * (q[0]*cross + np.cross(q[1:], cross)) / (q @ q)


def stations(path):
    # Physical page offsets include the last four checksum bytes per page.
    # The separate native raw integer reader uses the codec's normal CRC checks.
    with path.open("rb") as f:
        sig, major, minor, n, off, length, page = struct.unpack("<8sIIQQQQ", f.read(48))
        assert (sig, major, minor, n, page) == (b"ASTM-E57", 1, 0, E57[0], 1024)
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
    scans = []
    for i, scan in enumerate(tree.find("data3D"), 1):
        fields = scan.find("points/prototype")
        assert {f.tag for f in fields} == {
            "cartesianX", "cartesianY", "cartesianZ", "intensity", "colorRed",
            "colorGreen", "colorBlue", "rowIndex", "columnIndex", "cartesianInvalidState"}
        fields4 = [fields.find(k) for k in ("cartesianX", "cartesianY", "cartesianZ", "intensity")]
        assert all(f.get("type") == "ScaledInteger" for f in fields4)
        scale = np.array([float(f.get("scale")) for f in fields4])
        assert np.array_equal(scale, [1e-6, 1e-6, 1e-6, 1/32767])
        assert all(float(f.get("offset", "0")) == 0 for f in fields4)
        for c in ("Red", "Green", "Blue"):
            assert list(vec(scan, "colorLimits", ["color"+c+k for k in ("Minimum", "Maximum")])) == [0, 255]
        assert list(vec(scan, "indexBounds", ("columnMinimum", "rowMinimum"))) == [0, 0]
        dims = tuple(map(int, 1 + vec(scan, "indexBounds", ("columnMaximum", "rowMaximum"))))
        assert int(scan.find("points").get("recordCount")) == dims[0]*dims[1]
        present = scan.find("pose") is not None
        t = vec(scan, "pose/translation", "xyz") if present else np.zeros(3)
        q = vec(scan, "pose/rotation", "wxyz") if present else np.array([1., 0., 0., 0.])
        assert abs(q @ q - 1.) < 1e-5
        scans.append(dict(index=i, dims=dims, t=t, q=q, scale=scale, declared=present,
                          guid=scan.findtext("guid"), file_guid=tree.findtext("guid")))
    assert len(scans) == len({s["guid"] for s in scans}) == 5
    return scans


def index_ptx(path):
    out = []
    with path.open("rb") as f:
        for i in range(1, 6):
            dims = int(f.readline()), int(f.readline())
            scanner = np.array([list(map(float, f.readline().split())) for _ in range(4)])
            m = np.array([list(map(float, f.readline().split())) for _ in range(4)])
            assert np.array_equal(m[:, 3], [0, 0, 0, 1])
            out.append(dict(index=i, dims=dims, scanner=scanner, matrix=m, offset=f.tell()))
            for _ in itertools.islice(f, dims[0]*dims[1]):
                pass
        assert not f.read().strip()
    return out


def load_grid(f, p):
    f.seek(p["offset"])
    cols, rows = p["dims"]
    grid = np.empty((cols * rows, 7), dtype="f8")
    for off, k in blocks(len(grid)):
        lines = b"".join(itertools.islice(f, k))
        grid[off:off+k] = np.fromstring(lines, dtype="f8", sep=" ").reshape(k, 7)
    return grid


def read_header(f, ptx=False):
    assert f.readline() == b"ply\n" and f.readline() == b"format binary_little_endian 1.0\n"
    assert f.readline() == b"comment unit m\n"
    prefix = b"comment gsw_ptx_source " if ptx else b"comment gsw_e57_station "
    line = f.readline().strip()
    assert line.startswith(prefix)
    meta = json.loads(base64.b64decode(line[len(prefix):], validate=True))
    assert meta["schema"] == ("gsw.ptx_source/1" if ptx else "gsw.e57_station/1")
    count = f.readline().split()
    assert count[:2] == [b"element", b"vertex"]
    rgb = ["red", "green", "blue"]
    raw = [("text_" if ptx else "e57_color_")+x for x in rgb]
    suffix = (["text_color_valid", "intensity", "intensity_valid", "gsw_point_intensity_code",
               "ptx_local_x", "ptx_local_y", "ptx_local_z", "ptx_cell"] if ptx else
              ["e57_color_valid", "intensity", "e57_intensity_valid", "gsw_e57_intensity_code"])
    types = ["double"]*3 + ["uchar"]*3 + ["double"]*3 + ["uchar", "double", "uchar", "uchar"]
    if ptx:
        types += ["double"]*3 + ["uint"]
    for field, typ in zip(list("xyz") + rgb + raw + suffix, types, strict=True):
        assert f.readline().decode().split() == ["property", typ, field]
    assert f.readline() == b"end_header\n"
    return meta, int(count[2])


def read_rows(f, k, ptx=False):
    dt = [("xyz", "<3f8"), ("display", "3u1"), ("rgb", "<3f8"), ("cv", "u1"),
          ("amp", "<f8"), ("iv", "u1"), ("code", "u1")]
    if ptx:
        dt.extend([("local", "<3f8"), ("cell", "<u4")])
    dtype = np.dtype(dt)
    return np.frombuffer(f.read(dtype.itemsize*k), dtype=dtype, count=k)


def check_rows(out, raw, transform, limits, ptx):
    # Test each file against itself. Cross-file matching never controls admission.
    local, amp, rgb = raw[:, :3], raw[:, 3], raw[:, 4:7]
    once = transform(local)
    error = maxabs(out["xyz"] - once)
    assert error <= 1e-10 and np.array_equal(rgb, out["rgb"])
    cv = (rgb != 0).any(axis=1) if ptx else np.ones(len(raw), dtype=bool)
    assert np.array_equal(out["cv"], cv)
    assert np.array_equal(out["display"], np.where(cv[:, None], rgb, 160))
    assert (out["iv"] == 1).all() and maxabs(out["amp"] - amp) <= 1e-15
    lo, hi = limits
    assert hi > lo
    t = (amp - lo) / (hi - lo)
    if not ptx:
        t = np.floor(t*255 + 0.5)/255
    assert np.array_equal(1 + np.floor(t*254 + 0.5), out["code"])
    absent = np.any(abs(local - out["xyz"]) > 1e-10, axis=1)
    twice = np.any(abs(transform(once) - out["xyz"]) > 1e-10, axis=1)
    return error, int((absent & twice).sum())


def verify_ptx(path, p, grid, valid):
    m, scanner = p["matrix"], p["scanner"]
    limits = [float(x) for x in (grid[valid, 3].min(), grid[valid, 3].max())]
    error = distinguished = 0
    with path.open("rb") as f:
        meta, n = read_header(f, True)
        assert [meta["columns"], meta["rows"]] == list(p["dims"])
        assert meta["index"] == p["index"] and meta["fields"] == 7 and meta["sourceUnit"] == "m"
        assert meta["sourceSha256"] == PTX[1] and meta["cellOrder"] == "file"
        assert meta["sourceCellCount"] == len(grid) and meta["missingCells"] == len(grid)-n
        assert int(valid.sum()) == n == meta["sourcePointCount"]
        assert np.array_equal(meta["scannerPosition"], scanner[0])
        assert np.array_equal(meta["scannerAxes"], scanner[1:])
        assert np.array_equal(meta["pointMatrixRows"], m)
        for off, k in blocks(len(grid)):
            ids = np.flatnonzero(valid[off:off+k]) + off
            out = read_rows(f, len(ids), True)
            assert np.array_equal(out["cell"], ids) and np.array_equal(out["local"], grid[ids, :3])
            err, separated = check_rows(out, grid[ids], lambda v: v @ m[:3, :3] + m[3, :3], limits, True)
            error = max(error, err)
            distinguished += separated
        assert not f.read(1)
    return dict(kept=n, no_return=len(grid)-n, zero_intensity=int(((grid[:, 3] == 0) & valid).sum()),
                valid_xyz_black=int(((grid[:, 4:] == 0).all(axis=1) & valid).sum()),
                intensity_range=limits, max_once_abs_m=error, excludes_zero_and_twice=distinguished)


def verify_e57(path, s, stream, grid, valid, m):
    cols, rows = s["dims"]
    def world(v):
        return rotate(v, s["q"]) + s["t"]
    seen = np.zeros(len(grid), dtype=bool)
    states = np.zeros(3, dtype="i8")
    error = distinguished = dark = zero = 0
    lo, hi = np.inf, -np.inf
    paired = exact = equal_rgb = one_sided = reverse_hits = reverse_shifted = 0
    max_local = max_world = max_amp = 0.
    with path.open("rb") as f:
        meta, n = read_header(f)
        assert meta["guid"] == s["guid"] and meta["fileGuid"] == s["file_guid"]
        assert meta["poseProvided"] == s["declared"] and meta["pointFrame"] == "file"
        assert meta["index"] == s["index"] and meta["sourcePointCount"] == len(grid)
        assert np.array_equal(meta["rotationWxyz"], s["q"])
        assert np.array_equal(meta["translationMetres"], s["t"])
        assert meta["pointCount"] == meta["validIntensityCount"] == n
        assert meta["hasIntensity"] and meta["hasRgb"] and meta["rgbMaximum"] == 255
        for _, k in blocks(len(grid)):
            raw = np.frombuffer(stream.read(k*80), dtype="<i8", count=k*10).reshape(k, 10)
            row, col, state = raw[:, 7], raw[:, 8], raw[:, 9]
            assert (0 <= row).all() and (row < rows).all() and (0 <= col).all() and (col < cols).all()
            assert ((0 <= state) & (state <= 2)).all()
            states += np.bincount(state, minlength=3)
            ids = col*rows + row
            seen[ids] = True
            keep = state == 0
            one_sided += int((keep != valid[ids]).sum())
            if not keep.any():
                continue
            values = raw[keep, :7].astype("f8")
            values[:, :4] *= s["scale"]
            lo, hi = min(lo, values[:, 3].min()), max(hi, values[:, 3].max())
            dark += int((values[:, 4:] == 0).all(axis=1).sum())
            zero += int((values[:, 3] == 0).sum())
            out = read_rows(f, len(values))
            err, separated = check_rows(out, values, world, meta["intensityRange"], False)
            error = max(error, err)
            distinguished += separated

            # Cross-format comparisons require the same station, valid cell
            # and local coordinates within one stored E57 tick plus roundoff.
            idx = ids[keep]
            pt = grid[idx]
            delta = np.abs(pt[:, :3] - values[:, :3])
            ok = valid[idx] & (delta <= 1e-6 + 1e-12).all(axis=1)
            paired += int(ok.sum())
            exact += int((ok & (delta < 1e-12).all(axis=1)).sum())
            equal_rgb += int((ok & (pt[:, 4:] == values[:, 4:]).all(axis=1)).sum())
            reverse = (col*rows + rows-1-row)[keep]
            reversed_ok = valid[reverse] & (abs(grid[reverse, :3]-values[:, :3]) <= 1e-6+1e-12).all(axis=1)
            reverse_hits += int(reversed_ok.sum())
            reverse_shifted += int((reversed_ok & (idx != reverse)).sum())
            if ok.any():
                max_local = max(max_local, maxabs(delta[ok]))
                max_amp = max(max_amp, maxabs(pt[ok, 3]-values[ok, 3]))
                pt_world = pt[ok, :3] @ m[:3, :3] + m[3, :3]
                max_world = max(max_world, maxabs(pt_world - world(values[ok, :3])))
        assert seen.all() and states[0] == n and not f.read(1)
    # Frozen-pair regression only. Do not assume these properties for other exports.
    assert paired == n == int(valid.sum()) == equal_rgb and one_sided == 0
    assert paired > reverse_hits and reverse_shifted == 0 and max_amp <= s["scale"][3]
    audit = dict(kept=n, state_0_1_2=states.tolist(), pose_provided=s["declared"],
                 zero_intensity=zero, valid_xyz_black=dark, intensity_range=[float(lo), float(hi)],
                 max_once_abs_m=error, excludes_zero_and_twice=distinguished)
    common = dict(validity_mismatches=one_sided, paired=paired, exact_local_at_1e_12=exact,
                  same_rgb=equal_rgb, reversed_row_matches=reverse_hits,
                  reversed_matches_at_distinct_cells=reverse_shifted, max_local_abs_m=max_local,
                  max_world_abs_m=max_world, max_intensity_abs=max_amp)
    return audit, common, meta["intensityRange"]


def both(ptx, e57, work, probe):
    p_scans, e_scans = index_ptx(ptx), stations(e57)
    report, ranges, used = [], [], set()
    with ptx.open("rb") as f, subprocess.Popen([probe, "records", e57], stdout=subprocess.PIPE) as proc:
        for s in e_scans:
            rot = rotate(np.eye(3), s["q"])
            matches = [p for p in p_scans if p["dims"] == s["dims"]
                       and maxabs(p["matrix"][:3, :3]-rot) <= 1e-6
                       and maxabs(p["matrix"][3, :3]-s["t"]) <= 1e-6]
            assert len(matches) == 1
            p, = matches
            i, j = p["index"], s["index"]
            assert i not in used
            used.add(i)
            grid = load_grid(f, p)
            valid = (grid[:, :3] != 0).any(axis=1)
            p_metrics = verify_ptx(work / f"p{i}.ply", p, grid, valid)
            e_metrics, common, limits = verify_e57(work / f"e{j}.ply", s, proc.stdout, grid, valid, p["matrix"])
            if s["declared"]:
                for stats in (p_metrics, e_metrics):
                    assert stats["excludes_zero_and_twice"] == stats["kept"]
            ranges.append(limits)
            report.append(dict(ptx_station=i, e57_station=j, columns=s["dims"][0], rows=s["dims"][1],
                               rotation_max_abs=maxabs(rot-p["matrix"][:3, :3]),
                               translation_max_abs_m=maxabs(p["matrix"][3, :3]-s["t"]),
                               ptx=p_metrics, e57=e_metrics, paired_cells=common))
            del grid, valid
        assert proc.stdout.read(1) == b"" and proc.wait(timeout=15) == 0
    file_range = [min(x["e57"]["intensity_range"][0] for x in report),
                  max(x["e57"]["intensity_range"][1] for x in report)]
    assert all(maxabs(np.subtract(limit, file_range)) <= 1e-15 for limit in ranges)
    return report


def crop(app, probe, root):
    source = root/"work/e1.ply"
    before = identity(source)
    with source.open("rb") as f:
        meta, n = read_header(f)
        data = read_rows(f, n)
    # One small closed box, including real boundary points. Never publish the bounds.
    xyz = data["xyz"]
    low, high = xyz.min(axis=0), xyz.max(axis=0)
    high[0] = np.partition(xyz[:, 0], n//100)[n//100]
    keep = ((low <= xyz) & (xyz <= high)).all(axis=1)
    selected = int(keep.sum())
    assert 0 < selected < n
    dest = root/"out"
    args = [app, "--crop-point-cloud", source, dest, "--bounds",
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
        after, n_out = read_header(f)
        assert after == dict(meta, pointCount=selected, validIntensityCount=selected, cropTile=tile["file"])
        assert n_out == selected and f.read() == data[keep].tobytes()
    output = [final, dest/"crop.json"]
    saved = list(map(identity, output))
    retry = subprocess.run(args, capture_output=True, timeout=90)
    assert retry.returncode == 2 and not json.loads(retry.stderr)["ok"]
    subprocess.run([probe, "reopen", final, root/"project"], check=True, timeout=90)
    assert saved == list(map(identity, output)) and before == identity(source)
    return dict(station=1, source_points=n, kept=selected, source_digest_verified=True,
                row_bytes_and_order_equal=True, closed_bounds=True, export_exit=run.returncode,
                existing_directory_exit=retry.returncode, original_and_export_unchanged=True,
                gsw_reopened_same_layer_id_station_and_bytes=True)


def main():
    if not __debug__:
        raise SystemExit("Run without -O. Assertions are required.")
    parser = argparse.ArgumentParser(description=__doc__)
    for k in ("ptx", "e57", "probe", "app"):
        parser.add_argument("--"+k, type=lambda p: Path(p).resolve(strict=True), required=True)
    a = parser.parse_args()
    inputs = [a.ptx, a.e57]
    initial = list(map(identity, inputs))
    assert [i[:2] for i in initial] == [PTX, E57]
    os.umask(0o077)
    with tempfile.TemporaryDirectory(prefix="pump-qa-") as temp:
        root = Path(temp).resolve()
        for k in ("TMPDIR", "HOME", "XDG_CACHE_HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME"):
            p = root/k
            p.mkdir()
            os.environ[k] = str(p)
        work = root/"work"
        subprocess.run([a.probe, "import", a.ptx, a.e57, work], check=True, timeout=300)
        import_peak = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
        result = both(a.ptx, a.e57, work, a.probe)
        exported = crop(a.app, a.probe, root)
        assert list(map(identity, inputs)) == initial
        receipt = dict(stations=result, crop=exported, source_hash_size_and_mtime_unchanged=True,
                       app_sha256=digest(a.app), probe_sha256=digest(a.probe), block=BLOCK,
                       import_process_peak_rss_kib=import_peak,
                       driver_peak_rss_kib=resource.getrusage(resource.RUSAGE_SELF).ru_maxrss,
                       max_child_rss_kib=resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss,
                       work_ply_bytes=sum(f.stat().st_size for f in work.glob("*.ply")))
    print(json.dumps(receipt, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
