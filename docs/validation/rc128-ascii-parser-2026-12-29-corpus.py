"""Compatibility corpus against the two real crop commands. All records are synthetic."""
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
import tempfile

PRJ = b'LOCAL_CS["synthetic",UNIT["metre",1]]\r\n'
FIELDS = ["double Z", "double x", "double Y", "float scale_0", "uint original_id",
          "double intensity", "uchar intensity_valid"]
FIRST = b"\t+1.00e0\v -0.0\f\t.5  +0.125\r4294967295   0 1 \r\n"
SECOND = b"1 0 0.5 .25 9 13.5 0"
REGULAR = b"1 0 0.5 .125 7 0 1\n"
LATE = REGULAR * 4096


def header(rows, extra=0):
    fields = FIELDS + [f"property_{i}" for i in range(extra)]
    body = "".join("property " + (f if " " in f else "float " + f) + "\r\n" for f in fields)
    return (f"ply\r\nformat ascii 1.0\r\ncomment units m\r\nelement vertex {rows}\r\n" +
            body + "end_header\r\n").encode("ascii")


def corpus():
    yield "vertical", 2, FIRST + SECOND, FIRST + SECOND, 1, 0
    yield "empty_lines", 2, b"\t\v\f\r\n" + FIRST + b" \r\n" + SECOND + b"\n\v\f", FIRST + SECOND + b"\n", 1, 0
    for token in (b"nan", b"-Inf", b"+INFINITY"):
        tail = b"1 0 0.5 " + token + b" 9 " + token + b" 1\r\n"
        yield "scalar_" + token.decode(), 2, FIRST + tail, FIRST + tail, 1, 0
        yield "coord_" + token.decode(), 2, FIRST + b"1 " + token + b" 0 .25 9 0 1", None, 0, 0
    for name, tail in [
        ("u32", b"1 0 0 .25 4294967296 0 1"),
        ("float", b"1 0 0 3.5e38 9 0 1"),
        ("double", b"1 0 0 .25 9 1e400 0"),
        ("incomplete_exponent", b"1 0 0 .25 9 2e+ 1"),
        ("tail_field", b"1 0 0 .25 9 0 1x"),
        ("short", b"1 0 0 .25 9 0 \v"),
        ("extra", b"1 0 0 .25 9 0 1\f8"),
        ("outside_bad_flag", b"1 9 0 .25 9 17 256"),
    ]:
        yield "late_" + name, 4097, LATE + tail, None, 0, 0
    body = SECOND + b"\t1.25" * (1024 - len(FIELDS))
    yield "max_fields", 1, body, body, 0, 1024-len(FIELDS)
    yield "too_many", 1, body + b" 0", None, 0, 1025-len(FIELDS)
    yield "retry", 2, FIRST + SECOND, FIRST + SECOND, 1, 0


def run(app, root):
    receipts = {}
    src, dst = root/"測量.ply", root/"result"
    for name, count, body, expected, valid, extra in corpus():
        raw = header(count, extra) + body
        src.write_bytes(raw)
        src.with_suffix(".prj").write_bytes(PRJ)
        output = dst if expected is None or name == "retry" else root/name
        assert not output.exists()
        r = subprocess.run([app, "--crop-point-cloud", src, output, "--bounds", "-1,-1,-1,1,1,1"],
                           capture_output=True, timeout=20)
        assert src.read_bytes() == raw and src.with_suffix(".prj").read_bytes() == PRJ
        assert not list(root.glob("cloud-crop-*"))
        assert r.returncode == (2 if expected is None else 0), (name, r.returncode, r.stderr[-256:])
        assert not (r.stdout and r.stderr)
        receipt = json.loads(r.stdout or r.stderr)
        proof = dict(exit=r.returncode, replySha256=sha256(r.stdout or r.stderr).hexdigest(),
                     sourceSha256=sha256(raw).hexdigest())
        receipts[name] = proof
        if expected is None:
            assert not receipt["ok"] and receipt["error"] and receipt["result"] == {} and not output.exists()
            continue
        result = receipt["result"]
        assert receipt["ok"] and not receipt["error"] and result["keptPoints"] == result["sourcePoints"] == count
        assert result["sourceSha256"] == proof["sourceSha256"]
        assert len(result["tiles"]) == 1
        tile = result["tiles"][0]
        assert tile["validIntensityCount"] == valid
        assert tile.get("intensityRange") == ([0,0] if valid else None)
        ply = (output/"crop.ply").read_bytes()
        manifest = (output/"crop.json").read_bytes()
        assert ply == header(count, extra) + expected
        assert (output/"crop.prj").read_bytes() == PRJ and json.loads(manifest) == result
        proof.update(plySha256=sha256(ply).hexdigest(), manifestSha256=sha256(manifest).hexdigest())
    return receipts


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    reference = None
    for app in sys.argv[1:]:
        with tempfile.TemporaryDirectory() as directory:
            current = run(Path(app).resolve(strict=True), Path(directory))
            if reference is None:
                reference = current
            assert current == reference
    assert len(sys.argv) == 3
    print(json.dumps(reference, sort_keys=True))
