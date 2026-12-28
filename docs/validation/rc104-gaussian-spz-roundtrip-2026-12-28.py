"""RC104. Synthetic-only Linux CPU test. Run with a trusted compiled adapter and a new directory."""
import gzip
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import sys


def digest(data):
    return hashlib.sha256(data).hexdigest()


def save(path, content):
    with path.open("xb") as f:
        f.write(content)


def invoke(folder, op, version=4, quality=1, expected=0):
    p = subprocess.run([EXE, op, str(version), str(quality)], cwd=folder,
                       stdin=subprocess.DEVNULL, capture_output=True, timeout=15)
    assert p.returncode == expected, (folder.name, op, p.returncode, p.stderr[-500:])
    if expected == 2:
        assert b"adapter: " in p.stderr
    return p.stdout


def case(name):
    folder = ROOT / name
    folder.mkdir()
    save(folder / "rc104.synthetic", b"RC104 synthetic only\n")
    return folder


def names(degree):
    return ("x y z f_dc_0 f_dc_1 f_dc_2 opacity scale_0 scale_1 scale_2 rot_0 rot_1 rot_2 rot_3".split()
            + [f"f_rest_{i}" for i in range(3 * degree * (degree + 2))])


def normalized(q):
    return tuple(x / math.hypot(*q) for x in q)


def fixture(n, degree, surfel=False):
    fields = names(degree)
    if surfel:
        fields.remove("scale_2")
    header = ("ply\nformat binary_little_endian 1.0\n"
              f"comment gsw_spz_antialiased {int(degree == 4)}\nelement vertex {n}\n"
              + "".join(f"property float {f}\n" for f in fields) + "end_header\n")
    payload = bytearray(header.encode())
    qs = [(1, 0, 0, 0), (2, -9, 3, 1), (-3, 2, 7, 1), (1, -3, 2, -8),
          (-9, -2, 4, 1), (5, -4, 3, 2), (2, 1, -4, 6)]
    for i in range(n):
        xyz = [0.3124 + 0.719 * i, -0.5214 - i, 1.6543 - 0.687 * i]
        if i == 6:
            xyz = [-2047.999755859375, 2047.999755859375, -0.0001220703125]
        row = [*xyz, -0.453 + i * 0.104, 0.08, 0.628 - i * 0.017,
               [0, -2.33, 0.61, 1.82, 3.07, -12, 12][i],
               -1.271 - i * 0.02, -3.117, -4.791 + 0.285 * i, *normalized(qs[i])]
        if surfel:
            del row[9]
        # Channel-major PLY. Across the seven degree-four rows every real basis appears.
        for c in range(3):
            for k in range(degree * (degree + 2)):
                value = (-1)**(c + k) * (0.183 + c * 0.214 + 0.007 * k)
                row.append(value if k % n == i else 0)
        payload.extend(struct.pack(f"<{len(fields)}f", *row))
    return bytes(payload)


def ply(data, n, d):
    header, body = data.split(b"end_header\n", 1)
    lines = header.decode("ascii").splitlines()
    assert lines[:2] == ["ply", "format binary_little_endian 1.0"]
    assert f"element vertex {n}" in lines and f"comment gsw_spz_antialiased {int(d == 4)}" in lines
    assert [s for s in lines if s.startswith("property ")] == ["property float " + f for f in names(d)]
    assert len(body) == n * len(names(d)) * 4
    return list(struct.iter_unpack(f"<{len(names(d))}f", body))


def streams(data, v, n, d):
    raw = gzip.decompress(data) if v == 3 else data
    assert struct.unpack_from("<4sIIBBB", raw) == (b"NGSP", v, n, d, 12, int(d == 4))
    sizes = [9*n, n, 3*n, 3*n, 4*n] + ([3*n*d*(d+2)] if d else [])
    parts = []
    offset = 16 if v == 3 else 32 + 16 * len(sizes)
    if v == 4:
        assert raw[15] == len(sizes) and raw[16:32] == (32).to_bytes(16, "little")
    for i, size in enumerate(sizes):
        if v == 3:
            length = size
            chunk = raw[offset:offset + length]
        else:
            length, decoded = struct.unpack_from("<QQ", raw, 32 + 16*i)
            assert decoded == size and offset + length <= len(raw)
            chunk = subprocess.run(["zstd", "-qd", "-c"], input=raw[offset:offset + length],
                                   capture_output=True, timeout=10, check=True).stdout
        assert len(chunk) == size
        parts.append(chunk)
        offset += length
    assert offset == len(raw)
    return parts if d else parts + [b""]


def parity(d):
    # Real SH under phi -> -phi and z -> -z. Negative m has a sine factor.
    return [(-1)**(l + abs(m) + int(m < 0)) for l in range(1, d+1) for m in range(-l, l+1)]


def q_rdf(word):
    largest = word >> 30
    codes = [(word >> shift) & 1023 for shift in (20, 10, 0)]
    q = [(-1 if code & 512 else 1) * (code & 511) / (511*math.sqrt(2)) for code in codes]
    q.insert(largest, math.sqrt(1 - sum(a*a for a in q)))
    x, y, z, w = q
    return (w, x, -y, -z)


def activation(x):
    return 1 / (1 + math.exp(-x))


def nearest(x):
    return int(math.copysign(math.floor(abs(x) + 0.5), x))


def verify(src, packet, returned, v, quality, n, d):
    original, reloaded = ply(src, n, d), ply(returned, n, d)
    pos, alpha, dc, scale, rot, sh = streams(packet, v, n, d)
    signs = parity(d)
    maxima = {}

    def bound(key, diff, limit):
        assert 0 <= diff <= limit, (key, diff, limit, v, quality, n, d)
        maxima[key] = max(maxima.get(key, 0), diff)

    for i, (a, b) in enumerate(zip(original, reloaded, strict=True)):
        assert all(math.isfinite(x) for x in b)
        for c, axis in enumerate((1, -1, -1)):
            j = 3*i + c
            code = int.from_bytes(pos[3*j:3*j+3], "little", signed=True)
            assert code == nearest(a[c] * 4096 * axis) and b[c] == code * axis / 4096
            bound("xyz_source_units", abs(b[c] - a[c]), 1/8192)
            assert dc[j] == nearest((0.15*a[3+c] + 0.5) * 255)
            assert abs(b[3+c] - (dc[j]/255 - 0.5)/0.15) < 5e-7
            bound("dc", abs(b[3+c] - a[3+c]), 0.5/(255*0.15) + 5e-7)
            assert scale[j] == nearest((a[7+c] + 10) * 16) and b[7+c] == scale[j]/16 - 10
            bound("log_scale", abs(b[7+c] - a[7+c]), 1/32)
        assert alpha[i] == nearest(255*activation(a[6]))
        logit = {0: -20, 255: 20}.get(alpha[i])
        if logit is None:
            logit = math.log(alpha[i]/(255-alpha[i]))
        assert abs(logit - b[6]) < 3e-6
        bound("alpha_probability", abs(activation(a[6]) - activation(b[6])), 0.5/255 + 1e-7)
        expected = q_rdf(struct.unpack_from("<I", rot, i*4)[0])
        assert max(abs(x-y) for x, y in zip(expected, b[10:14])) < 2e-7
        dot = abs(sum(x*y for x, y in zip(normalized(a[10:14]), normalized(b[10:14]))))
        bound("rotation_degrees", math.degrees(2*math.acos(min(1, dot))), 0.30)
        for k, sign in enumerate(signs):
            step = ((16, 32), (8, 16), (1, 1))[quality][int(k >= 3)]
            for c in range(3):
                idx = 14 + c * len(signs) + k
                raw = sh[3*(i*len(signs)+k)+c]
                bucket = (128 + nearest(sign * a[idx]*128) + step//2)//step
                assert raw == min(255, bucket * step)
                assert b[idx] == sign * (raw - 128)/128
                bound("sh1" if k < 3 else "sh2_4", abs(a[idx]-b[idx]), (step+1)/256)
    return maxima


def run():
    results, failures, retained = [], [], {}
    packets, copies = {}, {}
    base = fixture(7, 4)
    for v in (3, 4):
        for quality in (0, 1, 2):
            for n, d in ((1, 0), (4, 1), (7, 4)):
                folder = case(f"v{v}-q{quality}-d{d}")
                src = fixture(n, d)
                save(folder/"source.ply", src)
                invoke(folder, "export", v, quality)
                packet = (folder/"packet.spz").read_bytes()
                assert invoke(folder, "import", v, quality).splitlines()[-1] == str(n).encode("ascii")
                returned = (folder/"work.ply").read_bytes()
                assert (folder/"source.ply").read_bytes() == src
                assert (folder/"packet.spz").read_bytes() == packet
                errors = verify(src, packet, returned, v, quality, n, d)
                # Both versions should carry the same attribute streams for these inputs.
                if v == 3:
                    copies[quality, d] = returned
                else:
                    assert returned == copies[quality, d]
                if quality == 1 and d == 4:
                    packets[v] = packet
                results.append(dict(version=v, quality=quality, count=n, degree=d,
                                    source_sha256=digest(src), packet_sha256=digest(packet),
                                    work_sha256=digest(returned), bytes_spz=len(packet),
                                    bytes_ply=len(src), max_abs_errors=errors))

    def check(label, v, op, buf, expected=2):
        folder = case(label)
        writing = op.endswith("export")
        source = folder / ("source.ply" if writing else "packet.spz")
        destination = folder / ("packet.spz" if writing else "work.ply")
        save(source, buf)
        if label == "two_scales":
            invoke(folder, "check2d")
        previous = packets[3] if writing else copies[1, 1]
        save(destination, previous)
        snapshot = {p.name: digest(p.read_bytes()) for p in folder.iterdir()}
        invoke(folder, op, v, expected=expected)
        assert snapshot == {p.name: digest(p.read_bytes()) for p in folder.iterdir()}
        # In this new synthetic directory only, set aside both fixtures unchanged before retry.
        source.rename(folder/"kept-input")
        destination.rename(folder/"kept-prior")
        clean_input = base if writing else packets[v]
        save(source, clean_input)
        invoke(folder, "export" if writing else "import", v)
        retry = destination.read_bytes()
        assert retry == (packets[v] if writing else copies[1, 4])
        assert (folder/"kept-input").read_bytes() == buf and source.read_bytes() == clean_input
        assert (folder/"kept-prior").read_bytes() == previous
        failures.append(dict(case=label, operation=op, code=expected, unchanged=True,
                             input_sha256=digest(buf), previous_sha256=digest(previous),
                             retry_sha256=digest(retry), retry_equal=True))

    for v, packet in packets.items():
        check(f"v{v}_short", v, "import", packet[:-1])
        plain = bytearray(gzip.decompress(packet) if v == 3 else packet)
        struct.pack_into("<I", plain, 8, 8)  # row count 8 instead of 7
        check(f"v{v}_count", v, "import", gzip.compress(plain, mtime=0) if v == 3 else bytes(plain))
        check(f"v{v}_stop_import", v, "cancel-import", packet, 3)
        check(f"v{v}_stop_export", v, "cancel-export", base, 3)
    check("alias_import", 4, "alias-import", packets[4])
    check("alias_export", 4, "alias-export", base)
    check("two_scales", 4, "export", fixture(4, 1, surfel=True))
    check("short_ply", 4, "export", base[:-4])
    check("missing_sh", 4, "export", base.replace(b"f_rest_71", b"spare_071", 1))
    for quality in (0, 1, 2):
        maxima = {}
        for row in results:
            if row["quality"] == quality:
                for key, value in row["max_abs_errors"].items():
                    maxima[key] = max(maxima.get(key, 0), value)
        retained[str(quality)] = maxima
    return dict(round_trips=results, errors_by_quality=retained, negative_and_retry=failures,
                same_working_ply_across_versions=len(copies), exit_code_scope="fixture adapter only")


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 3:
        raise SystemExit("Run without -O. Arguments are TRUSTED_ADAPTER and NEW_DIRECTORY.")
    EXE = Path(sys.argv[1]).resolve(strict=True)
    ROOT = Path(sys.argv[2]).absolute()
    ROOT.mkdir()
    print(json.dumps(run(), ensure_ascii=False, indent=2, allow_nan=False))
