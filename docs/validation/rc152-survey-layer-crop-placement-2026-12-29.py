"""Synthetic only. No external input files apart from the pinned RC148 fixture helper."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile

if not __debug__:
    raise RuntimeError("Assertions required")
las_probe, e57_fixture, probe, las_helper = (Path(s).resolve(strict=True) for s in sys.argv[1:])


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


assert sha(las_helper) == "b559e84fe404cca97561029bd6760e5956776d7298ea351a88ee73ecaac4907a"
rc148 = runpy.run_path(str(las_helper))
xs = [2, 2, 3, 4, 5, 6]
cells = [0, 2, 3, 4, 6, 7]
laser = [(127000+x, -41000+y, 22+z) for x, y, z in zip(xs, [0,0,2,4,6,8], [1,1,3,2,0,5])]
station = [(x, 0, 1) for x in xs]


def generate(d):
    las, laz, ptx = (d / ("測点 测试." + fmt) for fmt in ("las","laz","ptx"))
    scale, offset = (.125,.25,.5), (127004.,-40996.,24.)
    integers = [tuple(int((p[k]-offset[k])/scale[k]) for k in range(3)) for p in laser]
    las.write_bytes(rc148["make_las"]((scale, offset, integers, range(6))))
    rc148["check_header"](las.read_bytes(), False)
    rc148["run"]("pack", las, laz)
    rc148["check_header"](laz.read_bytes(), True)
    # Explicit Cyclone convention. Row-vector [3,12-x,0,1] maps to [x,0,1,1].
    header = "4\n2\n12 -3 1\n0 1 0\n-1 0 0\n0 0 1\n0 1 0 0\n-1 0 0 0\n0 0 1 0\n12 -3 1 1\n"
    rows = ["0 0 0 0 0 0 0"] * 8
    for i, c in enumerate(cells):
        rows[c] = f"3 {12-xs[i]} 0 {i/8} {7+i} {40+i} {100+i}"
    ptx.write_text(header + "\n".join(rows) + "\n", encoding="ascii")
    out = d / "e57"
    subprocess.run([e57_fixture, "synthetic", out], check=True, timeout=30)
    return dict(las=las, laz=laz, ptx=ptx, e57=out/"合成 テスト.e57")


def invoke(d, fmt, file, mode):
    dest = d / (fmt + " " + mode)
    result = subprocess.run([probe, fmt, file, dest, mode], capture_output=True, timeout=90,
                            env=dict(os.environ, GSW_UNTITLED_ROOT=str(d/"scratch")))
    if result.returncode:
        raise RuntimeError((fmt, mode, result.returncode, result.stderr.decode(errors="replace")[-800:]))
    return dest, json.loads(result.stdout)


def ply(file, fmt):
    header, data = file.read_bytes().split(b"end_header\n", 1)
    lines = header.splitlines()
    assert lines[:2] == [b"ply", b"format binary_little_endian 1.0"]
    assert [l for l in lines if l.startswith(b"property ")][:3] == [
        b"property double " + c for c in (b"x", b"y", b"z")]
    count, = [int(l.split()[2]) for l in lines if l.startswith(b"element vertex ")]
    layout = {"ptx": struct.Struct("<3d3B3dBdBB3dI"), "e57": struct.Struct("<3d")}.get(fmt, rc148["ROW"])
    assert len(data) == count * layout.size
    return list(layout.iter_unpack(data))


def raw_records(file, sample, indices):
    raw, baseline = file.read_bytes(), sample.read_bytes()
    assert raw[:4] == b"LASF" and raw[104] == 8 and raw[105:107] == b"\x26\x00"
    assert raw[131:179] == baseline[131:179]  # complete scale/offset
    assert struct.unpack_from("<Q", raw, 247)[0] == len(indices)
    p = struct.unpack_from("<I", raw, 96)[0]
    q = struct.unpack_from("<I", baseline, 96)[0]
    assert rc148["WKT"] in raw[375:p]
    assert raw[p:] == b"".join(baseline[q+38*i:q+38*(i+1)] for i in indices)


def check_row(fmt, row, i, xyz):
    assert row[:3] == xyz
    if fmt in ("las", "laz"):
        assert row[3] == rc148["INTENSITY"][i] and row[5:9] == ([2,205,0,6,1,9][i],1,1,13+i)
        rgb = rc148["RGB"][i]
        assert row[9:12] == tuple((v+128)//257 for v in rgb) and row[12:15] == rgb
        assert row[15:] == (432100000.25+i/8,[0,65535,5,11,13,60000][i])
    elif fmt == "ptx":
        rgb = (7+i,40+i,100+i)
        assert row[3:6] == row[6:9] == rgb and row[9:12] == (1,i/8,1)
        assert row[13:] == (3,12-xs[i],0,cells[i])


def mid(points):
    return [(min(v)+max(v))/2 for v in zip(*points)]


def verify(fmt, mode, dest, observed, sample):
    is_las = fmt in ("las", "laz")
    original = laser if is_las else station
    px,py,pz = mid(original)
    expected = [(px+11-(y-py)/2, py-7+2*(x-px), pz+3+1.5*(z-pz))
                for x,y,z in original] if mode != "identity" else original
    active = [0,2,3,4,5] if mode == "deleted" else list(range(6))
    # Closed X range [2,5] relative to the survey origin. Point 5 is outside.
    groups = [active, [i for i in active if xs[i] < 3.5], [3,4]]
    assert bool(observed["0"]["edit"]) == (mode == "deleted")
    errors = {}
    outputs = {}
    total = 0

    def compare(test, lhs, rhs):
        assert len(lhs) == len(rhs) == 3
        delta = max(abs(a-b) for a,b in zip(lhs,rhs))
        assert delta < 1e-5, (fmt,mode,test,delta)
        errors[test] = max(errors.get(test,0), delta)

    for number, ids in enumerate(groups):
        label = str(number)
        info = observed[label]
        work = dest / (label+".ply")
        assert info["work"] == sha(work)
        raw = ply(work,fmt)
        placed = ply(dest / (label+"-placed.ply"),fmt)
        original_ids = ids if number else list(range(6))
        assert len(info["cpu"]) == len(raw) == len(original_ids) and len(placed) == len(ids)
        assert info["pivot"] == mid([original[i] for i in original_ids])
        for row,i in zip(raw,original_ids):
            check_row(fmt,row,i,original[i])
        if is_las:
            raw_records(dest / (label+".las"), sample, ids)
        if not number:
            outputs = dict(zip(ids,placed))
        for ordinal,(out,i) in enumerate(zip(placed,ids)):
            local = ordinal if number else i
            assert out[3:] == raw[local][3:]  # including that layer's own display code
            point = info["cpu"][local]
            compare("cpu_vs_analytic", point, expected[i])
            compare("ply_vs_analytic", out[:3], expected[i])
            if number:
                compare("cpu_child_vs_parent", point, observed["0"]["cpu"][i])
                compare("ply_child_vs_parent", out[:3], outputs[i][:3])
        total += len(ids)
    return dict(format=fmt,mode=mode,children=list(map(len,groups[1:])),placed_rows=total,
                las_rows=total if is_las else 0,max_abs_axis_delta=errors)


def main():
    with tempfile.TemporaryDirectory(prefix="rc152-") as tmp:
        root = Path(tmp)
        files = generate(root)
        hashes = {key:sha(path) for key,path in files.items()}
        cases = []
        for fmt, path in files.items():
            for mode in ("identity","transform","deleted"):
                dest, measured = invoke(root,fmt,path,mode)
                cases.append(verify(fmt,mode,dest,measured,files["las"]))
                assert hashes == {key:sha(source) for key,source in files.items()}
        print(json.dumps(dict(cases=cases,success=len(cases),synthetic_input_sha256=hashes,
                              placed_rows=sum(c["placed_rows"] for c in cases),
                              las_records=sum(c["las_rows"] for c in cases),
                              child_points=sum(sum(c["children"]) for c in cases)),
                         ensure_ascii=False,indent=2,allow_nan=False))


if __name__ == "__main__":
    main()
