"""ASCII crop row lifetime and length tests. Pass the real application as argv[1]."""
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
import tempfile


HEADER = (b"ply\r\nformat ascii 1.0\r\ncomment units m\r\nelement vertex 2\r\n"
          b"property double Z\r\nproperty double x\r\nproperty double Y\r\n"
          b"property uint id\r\nproperty uchar value\r\nend_header\r\n")
PROJ = b'LOCAL_CS["synthetic",UNIT["metre",1]]\r\n'
LIMIT = 1024 * 1024
FIRST = b" +0.0\t-1e0   0  4000000001 255"
LAST = b"0 1 0 7 0"


def run(exe, directory):
    results = {}

    def case(name, data, expected, target=None):
        src = directory / (name + ".ply")
        side = src.with_suffix(".prj")
        src.write_bytes(HEADER + data)
        side.write_bytes(PROJ)
        dst = directory / (target or name)
        p = subprocess.run([exe, "--crop-point-cloud", src, dst, "--bounds", "-1,0,0,1,0,0"],
                           capture_output=True, timeout=20)
        assert src.read_bytes() == HEADER + data and side.read_bytes() == PROJ
        assert not list(directory.glob("cloud-crop-*"))
        assert p.returncode == (0 if expected is not None else 2), (name, p.returncode)
        reply = json.loads(p.stdout if expected is not None else p.stderr)
        assert reply["ok"] is (expected is not None)
        results[name] = dict(exit=p.returncode, replySha256=sha256(p.stdout + p.stderr).hexdigest())
        if expected is None:
            assert reply["error"] and not dst.exists() and not reply["result"]
            return
        assert reply["result"]["keptPoints"] == 2
        assert reply["result"]["sourceSha256"] == sha256(HEADER + data).hexdigest()
        assert json.loads((dst / "crop.json").read_bytes()) == reply["result"]
        assert (dst / "crop.prj").read_bytes() == PROJ
        actual = (dst / "crop.ply").read_bytes()
        assert actual == HEADER + expected
        results[name]["plySha256"] = sha256(actual).hexdigest()

    long_line = FIRST.ljust(LIMIT-3) + b"\r\n"
    assert len(long_line) == LIMIT-1
    case("long_then_short", long_line + LAST, long_line + LAST)
    case("short_then_long", LAST + b"\n" + FIRST.ljust(LIMIT-1), LAST + b"\n" + FIRST.ljust(LIMIT-1))
    rows = FIRST + b"\r\n" + LAST + b"\n"
    case("whitespace", b"\t \n" + FIRST + b"\r\n  \t\n" + LAST + b"\n \t\r\n", rows)
    case("at_limit_lf", FIRST.ljust(LIMIT-1) + b"\n" + LAST, None)
    case("at_limit_eof", LAST + b"\n" + FIRST.ljust(LIMIT), None)
    case("over_limit", FIRST.ljust(LIMIT) + b"\n" + LAST, None)
    case("missing_row", FIRST + b"\n", None)
    case("missing_field", FIRST + b"\n0 1 0 7", None)
    case("extra_field", rows[:-1] + b" 1", None)
    case("invalid_outside_box", FIRST + b"\n0 2 0 8 256", None)
    case("extra_row", rows + LAST, None)
    case("retry", rows, rows, "at_limit_lf")
    return results


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(sys.argv[1]).resolve(strict=True), Path(temp)), sort_keys=True))
