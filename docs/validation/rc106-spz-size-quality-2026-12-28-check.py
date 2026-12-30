"""Independent readback of the adjacent synthetic benchmark only. Copy its driver to run.py."""
import gzip
import json
from pathlib import Path
import statistics
import struct
import subprocess
import sys
import numpy as np
from run import FIELDS, SIZES, TIMES, sha


def read_ply(f, n):
    with f.open("rb") as src:
        lines = []
        for _ in range(70):
            line = src.readline().strip().decode("ascii")
            if line == "end_header":
                break
            lines.append(line)
        assert line == "end_header" and lines[:2] == ["ply", "format binary_little_endian 1.0"]
        assert f"element vertex {n}" in lines
        assert [s for s in lines if s.startswith("property ")] == ["property float " + k for k in FIELDS]
        body = src.read()
    assert len(body) == n * 59 * 4
    a = np.frombuffer(body, dtype="<f4").reshape(n, 59)
    assert np.isfinite(a).all()
    return a


def wire(f, n, v):
    raw = f.read_bytes()
    if v == 3:
        raw = gzip.decompress(raw)
    assert struct.unpack_from("<4sIIBBB", raw) == (b"NGSP", v, n, 3, 12, 0)
    if v == 4:
        assert raw[15] == 6 and raw[16:32] == (32).to_bytes(16, "little")
    offset, streams = (16 if v == 3 else 128), []
    for j, stride in enumerate((9, 1, 3, 3, 4, 45)):
        size = stride * n
        length = size
        if v == 4:
            length, plain = struct.unpack_from("<QQ", raw, 32 + j*16)
            assert plain == size
        buf = raw[offset:offset+length]
        offset += length
        if v == 4:
            buf = subprocess.run(["zstd", "-qd", "-c"], input=buf, check=True,
                                 capture_output=True, timeout=15).stdout
        assert len(buf) == size
        streams.append(np.frombuffer(buf, np.uint8).reshape(n, stride))
    assert offset == len(raw)
    return streams


def summary(x):
    e = np.abs(x.astype(np.float64))
    return [float(np.mean(e)), float(np.percentile(e, 95, method="linear")), float(e.max())]


def check(a, b, packet, n, version, quality):
    pos, alpha, color, scale, rot, sh = wire(packet, n, version)
    # Independent signed 24-bit unpacking and RUB -> RDF conversion.
    p = pos.reshape(n, 3, 3).astype(np.int32) @ np.array([1, 256, 65536], np.int32)
    p = ((p ^ 0x800000) - 0x800000) * [1, -1, -1] / 4096
    assert np.array_equal(p, b[:, :3])
    assert np.array_equal(scale / 16 - 10, b[:, 7:10])
    assert np.max(np.abs((color / 255 - .5) / .15 - b[:, 3:6])) < 6e-7
    assert np.all((alpha > 0) & (alpha < 255))
    p_alpha = 1 / (1 + np.exp(-b[:, 6].astype(float)))
    assert np.max(np.abs(alpha[:, 0] / 255 - p_alpha)) < 1e-7
    words = rot.view("<u4").ravel()
    codes = ((words[:, None] >> [20, 10, 0]) & 1023)
    xyz = (codes & 511) * np.where(codes & 512, -1, 1) / (511*np.sqrt(2))
    mask = (words >> 30)[:, None] == np.arange(4)
    quat = np.empty((n, 4))
    quat[~mask] = xyz.ravel()
    quat[mask] = np.sqrt(1 - (xyz**2).sum(axis=1))
    q = quat[:, [3, 0, 1, 2]] * [1, 1, -1, -1]
    assert np.max(np.abs(q - b[:, 10:14])) < 3e-7
    original = a[:, 10:14].astype(float)
    decoded = b[:, 10:14].astype(float)
    dot = np.abs((original * decoded).sum(axis=1)) / (
        np.linalg.norm(original, axis=1)*np.linalg.norm(decoded, axis=1))
    angle = 2 * np.degrees(np.arccos(np.minimum(dot, 1)))
    # Real SH parity from azimuth reflection and z reversal. Compare every integer code.
    parity = np.array([(-1)**(l+abs(m)+int(m < 0)) for l in range(1, 4) for m in range(-l, l+1)])
    source = a[:, 14:].reshape(n, 3, 15)
    mapped = source * parity
    step1, rest = ((16, 32), (8, 16), (1, 1))[quality]
    step = np.array([step1]*3 + [rest]*12)
    level = 128 + np.sign(mapped) * np.floor(np.abs(mapped)*128 + .5)
    code = ((level + step//2)//step * step).clip(0, 255)
    assert np.array_equal(code, sh.reshape(n, 15, 3).transpose(0, 2, 1))
    actual = b[:, 14:].reshape(n, 3, 15)
    assert np.array_equal((code - 128)*parity/128, actual)
    delta = b[:, :10].astype(float) - a[:, :10].astype(float)
    errors = dict(xyz=summary(delta[:, :3]), dc=summary(delta[:, 3:6]),
                  opacity_logit=summary(delta[:, 6]), log_scale=summary(delta[:, 7:10]),
                  alpha=summary(p_alpha - 1/(1 + np.exp(-a[:, 6].astype(float)))),
                  rotation_deg=summary(angle), sh1=summary((actual-source)[:, :, :3]),
                  sh2_3=summary((actual-source)[:, :, 3:]))
    assert errors["xyz"][2] <= 1/8192
    # Keep the ideal half-step check AND its counterexamples. Verify actual FP32 codes separately.
    linear = a[:, 7:10].astype(float)
    rounded = (a[:, 7:10] + np.float32(10)) * np.float32(16)
    expected = np.floor(rounded.astype(float) + 0.5)
    assert np.array_equal(expected, scale)
    outliers = np.argwhere(np.abs(delta[:, 7:10]) > 1/32)
    diagnostic = dict(ideal_half_step=1/32, within_ideal_bound=(len(outliers)==0),
                      component_count=3*n, fp32_codes_equal=bool(np.array_equal(expected, scale)),
                      exceptions=[dict(index=int(i), field="scale_"+str(c), source=float(linear[i, c]),
                                       as_double=float((linear[i,c]+10)*16), as_float=float(rounded[i,c]),
                                       packed=int(scale[i,c]), returned=float(b[i,c+7]),
                                       abs_error=float(abs(delta[i,c+7]))) for i,c in outliers])
    assert errors["rotation_deg"][2] < .30 and errors["alpha"][2] < .5/255 + 2e-7
    assert errors["dc"][2] <= .5/(255*.15) + 6e-7
    return errors, diagnostic


def verify(root):
    plan = json.loads((root/"plan.json").read_bytes())
    rows = [json.loads(s) for s in (root/"trials.jsonl").read_text().splitlines()]
    assert len(rows) == 48 and plan["order"] == [[r[k] for k in ("pair", "count", "quality", "version")] for r in rows]
    groups = []
    for n in SIZES:
        d = root / str(n)
        assert sha(d/"source.ply") == plan["source"][str(n)]["sha256"]
        a = read_ply(d/"source.ply", n)
        for q in range(3):
            for v in (3, 4):
                group = [r for r in rows if (r["count"], r["quality"], r["version"]) == (n, q, v)]
                assert [r["pair"] for r in group] == [1, 2, 3, 4]
                files = {}
                for key in ("spz", "ply"):
                    hashes = {r[key+"_sha256"] for r in group}
                    assert len(hashes) == 1
                    h = hashes.pop()
                    files[key] = d / (h+"."+key)
                    assert sha(files[key]) == h
                    assert {r[key+"_bytes"] for r in group} == {files[key].stat().st_size}
                b = read_ply(files["ply"], n)
                err, diagnostic = check(a, b, files["spz"], n, v, q)
                def stats(k):
                    values = [r[k] for r in group]
                    return [min(values), statistics.median(values), max(values)]
                groups.append(dict(count=n, quality=q, version=v, bytes=group[0]["spz_bytes"],
                                   log_scale_check=diagnostic, ply_sha256=group[0]["ply_sha256"], error_mean_p95_max=err,
                                   time_min_median_max={k:stats(k) for k in TIMES}))
            assert groups[-1]["ply_sha256"] == groups[-2]["ply_sha256"]
    return dict(plan=plan, plan_sha256=sha(root/"plan.json"), trials=rows,
                trials_sha256=sha(root/"trials.jsonl"), statistics=groups)


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit("Run without -O. Pass the generated synthetic benchmark directory.")
    print(json.dumps(verify(Path(sys.argv[1])), allow_nan=False, indent=2))
