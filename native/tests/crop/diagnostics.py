"""Small Linux CPU crop regression. Pass the application and optionally --before RC175_APP."""
import argparse
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import tempfile


CATALOG = json.loads((Path(__file__).resolve().parents[2] / "i18n/catalog.json").read_bytes())
CHANGED = "原始点云或删除记录不一致"
UNSUITABLE = "此操作仅支持普通标量点云"
POINT = "第 %1 个源点的 XYZ"


def message(lang, prefix, *values):
    entry, = [v for key, v in CATALOG.items() if key.startswith(prefix)]
    text = entry[lang]
    for i, n in enumerate(values, 1):
        text = text.replace(f"%{i}", str(n))
    return text


def fixture(binary, bad=None):
    kind = "binary_little_endian" if binary else "ascii"
    header = (f"ply\nformat {kind} 1.0\nelement vertex 5\nproperty double X\nproperty double y\n"
              "property double Z\nproperty float intensity\nproperty uint id\nend_header\n").encode()
    rows = []
    for i, x in enumerate((-1., 0., 1., math.nextafter(1., math.inf), -0.5), 1):
        v = [x, 0., 0., math.nan if i == 1 else 0., i]
        if bad and i == bad[0]:
            v[bad[1]] = bad[2]
        rows.append(struct.pack("<dddfI", *v) if binary else (" ".join(map(str, v)) + "\r\n").encode())
    return header, rows


def files(folder):
    return {p.name: p.read_bytes() for p in folder.iterdir()} if folder.exists() else {}


def check(exe, lang, root, legacy):
    env = dict(os.environ, LANG=lang+".UTF-8", LANGUAGE=lang, LC_ALL=lang+".UTF-8")
    results, outputs = {}, {}

    def attempt(key, data, expected, *, mask=None, bits=5, stale=False, cancel=False, dest=None):
        src = root / (key + ".ply")
        src.write_bytes(data)
        digest = sha256(data).hexdigest()
        worker = mask is not None
        if worker:
            job = root / ("cloud-crop-" + key)
            spool = job / "cloud-crop-spool-test"
            spool.mkdir(parents=True)
            request = dict(schema="gsw.crop_request/1", source=str(src), language=lang,
                           low=[-1]*3, high=[1]*3, grid=[2, 1, 1], maskBits=bits,
                           spool=str(spool), editSourceSha256="0"*64 if stale else digest)
            (job / "request.json").write_text(json.dumps(request), encoding="utf-8")
            if mask is not False:
                (job / "mask.bits").write_bytes(mask)
            if cancel:
                (job / "cancel").write_bytes(b"1")
            args = ["--internal-cloud-crop", job]
            dst = job / "tiles"
        else:
            dst = root / (dest or key)
            args = ["--crop-point-cloud", src, dst, "--bounds", "-1,-1,-1,1,1,1", "--grid", "2,1,1"]
        previous = files(dst)
        entries = set(root.iterdir())
        proc = subprocess.run([exe, *args], env=env, capture_output=True, timeout=20)
        ok = expected is None
        assert proc.returncode == (0 if ok else 2), (key, proc.returncode, proc.stderr)
        assert src.read_bytes() == data and set(root.iterdir()) == entries | ({dst} if ok and not worker else set())
        if worker:
            reply = json.loads((job / "result.json").read_bytes())
            assert reply["schema"] == "gsw.crop_response/1"
            if mask is not False:
                assert (job / "mask.bits").read_bytes() == mask
            manifest = reply["manifest"]
        else:
            assert not (proc.stderr if ok else proc.stdout)
            reply = json.loads(proc.stdout if ok else proc.stderr)
            assert set(reply) == {"ok", "error", "result"}
            manifest = reply["result"]
        assert reply["ok"] is ok
        wanted = "" if ok or cancel else message(lang, *expected)
        assert reply["error"] == wanted, (key, lang, reply["error"], wanted)
        results[key] = dict(exit=proc.returncode, error=reply["error"], source=digest)
        if not ok:
            assert manifest == {}
            # The final digest check runs after staging both tiles. Only the parent can publish them.
            if stale:
                assert worker and set(files(dst)) == {"tile_0_0_0.ply", "tile_1_0_0.ply"}
            else:
                assert files(dst) == previous
            if not worker and not previous:
                assert not dst.exists()
            return
        batch = files(dst)
        assert json.loads(batch["crop.json"]) == manifest
        assert manifest["sourcePoints"] == 5 and manifest["sourceSha256"] == digest
        assert manifest["keptPoints"] == (3 if worker else 4)
        assert set(batch) == {"crop.json", "tile_0_0_0.ply", "tile_1_0_0.ply"}
        header, rows = fixture(data.startswith(b"ply\nformat binary"))
        # Preserve inclusive endpoints, interior plane, NaN intensity and all original row bytes.
        for cell, ids in enumerate(((1, 5), (3,) if worker else (2, 3))):
            tile = batch[f"tile_{cell}_0_0.ply"]
            assert tile == header.replace(b"vertex 5", b"vertex %d" % len(ids)) + b"".join(rows[i-1] for i in ids)
            assert manifest["tiles"][cell]["validIntensityCount"] == len(ids) - (cell == 0)
        outputs[key] = batch

    def known(prefix, *nums):
        return (CHANGED,) if legacy else (prefix, *nums)

    header, rows = fixture(True)
    good = header + b"".join(rows)
    ascii_header, ascii_rows = fixture(False)
    for key, binary, bad in (("nan", True, (2, 0, math.nan)), ("outside_inf", True, (4, 1, math.inf)),
                             ("ascii_minus_inf", False, (5, 2, -math.inf)), ("ascii_nan", False, (2, 1, math.nan))):
        h, data = fixture(binary, bad)
        raw = h + (b"" if binary else b"\n") + b"".join(data)
        attempt(key, raw, known(POINT, bad[0]))
        if key == "nan":
            attempt("masked_nan", raw, known(POINT, 2), mask=b"\x02")
    attempt("short_binary", good[:-1], known("二进制 PLY 数据长度", 5))
    attempt("short_ascii", ascii_header + b"".join(ascii_rows[:-1]),
            (UNSUITABLE,) if legacy else ("未能读完 PLY", 5))
    attempt("bad_token", ascii_header + b"bad 0 0 0 1\n" + b"".join(ascii_rows[1:]), (UNSUITABLE,))
    attempt("retry", good, None, dest="nan")
    attempt("occupied", good, ("裁剪范围或分块数无效",), dest="nan")
    attempt("ascii", ascii_header + b"".join(ascii_rows), None)
    attempt("mask_count", good, known("删除掩码记录了", 4, 5), mask=b"\x02", bits=4)
    attempt("mask_length", good, known("删除掩码的字节数", 5), mask=b"\x02\x00")
    attempt("mask_missing", good, known("无法完整读取删除掩码"), mask=False)
    attempt("stale", good, (CHANGED,), mask=b"\x02", stale=True)
    attempt("pre_cancel", good, (), mask=b"\x02", cancel=True)
    attempt("mask_retry", good, None, mask=b"\x02")
    assert files(root / "cloud-crop-stale/tiles") == {
        k: v for k, v in outputs["mask_retry"].items() if k.endswith(".ply")}
    return results, outputs


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("--before", type=Path)
    options = parser.parse_args()
    report = {}
    for language in ("zh_CN", "en_US", "ja_JP"):
        with tempfile.TemporaryDirectory() as work:
            tests, output = check(options.app.resolve(), language, Path(work).resolve(), False)
        report[language] = dict(tests=tests, files={k: {n: sha256(v).hexdigest() for n, v in batch.items()}
                                                  for k, batch in output.items()})
        if options.before:
            with tempfile.TemporaryDirectory() as work:
                old, old_output = check(options.before.resolve(), language, Path(work).resolve(), True)
            assert old_output == output
            assert {k: (v["exit"], v["source"]) for k, v in tests.items()} == {
                k: (v["exit"], v["source"]) for k, v in old.items()}
            report[language]["before"] = {k: v["error"] for k, v in old.items()}
    print(json.dumps(report, ensure_ascii=False, sort_keys=True))
