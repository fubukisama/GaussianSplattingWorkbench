"""Python stdlib. Pass the RC182 and RC183 native probe executables, in that order."""
from hashlib import sha256
import json
from math import hypot, log
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from types import SimpleNamespace

assert __debug__ and len(sys.argv) == 3
probes = [Path(x).resolve(strict=True) for x in sys.argv[1:]]
# Load only the existing fixture and independent arithmetic. Never run its project matrix.
ref = SimpleNamespace(**runpy.run_path(str(Path(__file__).with_name(
    "rc154-gaussian-transform-export-2026-12-29.py"))))
A = [[1.75*v for v in row] for row in ref.R]
rotated = [ref.basis(ref.mv(A, direction)) for direction in ref.DIRECTIONS]
for band in zip(*rotated):
    ref.full_rank(band)


def verify(rows, placed, dims, binary):
    maxima = {}
    def measure(key, delta, bound):
        assert 0 <= delta < bound, (key, delta, bound)
        maxima[key] = max(maxima.get(key, 0.), delta)
    tol = 8e-7 if binary else 3e-13
    count = 0
    assert len(rows) == len(placed) == 4
    for src, dst in zip(rows, placed):
        assert len(src) == len(dst) == 83+dims and src[3:7] == dst[3:7]
        xyz = ref.add(ref.PIVOT, ref.T, ref.mv(A, ref.diff(src[:3], ref.PIVOT)))
        measure("xyz_cm", ref.distance(dst[:3], xyz), 2e-12)
        axes, cov, radii, _, sh = ref.gaussian(src, dims)
        new_axes, new_cov, new_radii, q, new_sh = ref.gaussian(dst, dims)
        measure("log_radius", ref.distance(new_radii, [r+log(1.75) for r in radii]), tol)
        measure("quat_norm", abs(hypot(*q)-1), tol)
        expect = ref.mm(ref.mm(A, cov), ref.tr(A))
        measure("cov_cm2", ref.distance(ref.flat(new_cov), ref.flat(expect)), 2e-5 if binary else 5e-12)
        for j in range(3):  # includes the oriented surfel normal
            measure("frame", ref.distance(new_axes[j], ref.unit(ref.mv(A, axes[j]))), tol)
        assert len(sh) == len(new_sh) == 72
        for c in range(3):
            for band in range(1, 5):
                begin = 24*c+band*band-1
                indices = slice(begin, begin+2*band+1)
                assert hypot(*sh[indices]) > 0
                for left, right in zip(ref.SOURCE, rotated):
                    delta = abs(ref.dot(sh[indices], left[band-1])-ref.dot(new_sh[indices], right[band-1]))
                    measure("sh", delta, 2e-7 if binary else 3e-13)
                    count += 1
    return dict(max_error=maxima, sh_checks=count)


def digest(data):
    return sha256(data).hexdigest()


def exercise(root, dims, binary):
    seed = root/"seed.ply"
    layout, fields = ref.create(seed, dims, "similarity", "float" if binary else "double")
    original = seed.read_bytes()
    rows, payload = ref.read(seed, layout, fields)
    src = seed
    broken = []
    if not binary:
        src = root/"ascii.ply"
        header = original.split(b"end_header\n")[0].replace(b"binary_big_endian", b"ascii")+b"end_header\n"
        tokens = [[repr(x).encode() for x in row] for row in rows]
        def encode(values):
            return header+b"\r\n \t\n".join(b"\t".join(row) for row in values)+b"\n"
        src.write_bytes(encode(tokens))
        invalid = [line[:] for line in tokens]
        if dims == 2:
            invalid[2].pop()
            reason = "ASCII PLY record has fewer values than its header declares."
            prop = "f_rest_71"
        else:
            invalid[2][14+17] = b"bad"
            reason = "ASCII PLY record contains an invalid number."
            prop = "f_rest_17"
        bad = root/"broken.ply"
        bad.write_bytes(encode(invalid))
        broken = [bad]
    inputs = {p:p.read_bytes() for p in (src,seed,*broken)}
    reports = []
    outputs = []
    for i, exe in enumerate(probes):
        folder = root/str(i)
        folder.mkdir()
        r = subprocess.run([exe, str(dims), src, folder, *broken], capture_output=True, timeout=10)
        assert not r.returncode, (dims, binary, i, r.returncode, r.stderr)
        data = json.loads(r.stdout)
        assert data["source"] == list(map(list, rows)) and tuple(data["pivot"]) == ref.PIVOT
        assert all(p.read_bytes() == content for p, content in inputs.items())
        files = {p.name:p.read_bytes() for p in folder.iterdir()}
        assert set(files) == ({"original.ply", "placed.ply"} if binary else
                              {"original.ply", "placed.ply", "existing.ply"})
        assert files["original.ply"] == inputs[src]
        if binary:
            values, raw = ref.read(folder/"placed.ply", layout, fields)
            for n in range(4):
                at = n*layout.size+24
                assert raw[at:at+16] == payload[at:at+16]
        else:
            assert files["existing.ply"] == inputs[src]
            assert data["prefix"] == data["source"][:2]
            expected = reason + (f" Element vertex, record 3, property {prop}." if i else "")
            assert data["visitorError"] == data["bakeError"] == expected, data["bakeError"]
            assert "Non-uniform Gaussian scaling with non-zero directional SH" in data["stretchError"]
            h, body = files["placed.ply"].split(b"end_header\n", 1)
            lines = h.decode("ascii").splitlines()
            assert "format ascii 1.0" in lines and "element vertex 4" in lines
            assert [line for line in lines if line.startswith("property ")] == fields
            written = [line.split() for line in body.splitlines() if line.strip()]
            assert [line[3:7] for line in written] == [line[3:7] for line in tokens]
            values = [tuple(map(float, line)) for line in written]
        assert data["placed"] == list(map(list, values))
        outputs.append(files)
        reports.append(data)
    assert outputs[0] == outputs[1]
    assert all({k:v for k,v in a.items() if k not in ("visitorError","bakeError")} ==
               {k:v for k,v in reports[0].items() if k not in ("visitorError","bakeError")} for a in reports)
    return dict(dimensions=dims, format="binary_le_float" if binary else "ascii_double", rows=4,
                source_hashes={p.name:digest(b) for p,b in inputs.items()},
                matched_hashes={k:digest(v) for k,v in outputs[0].items()},
                refusals=[{k:v for k,v in a.items() if k.endswith("Error")} for a in reports],
                **verify(rows, values, dims, binary))


results = []
for dims, binary in ((2, False), (3, False), (3, True)):
    with tempfile.TemporaryDirectory(prefix="rc184-") as work:
        results.append(exercise(Path(work), dims, binary))
print(json.dumps(dict(directions=len(rotated), cases=results), allow_nan=False))
