"""Prepare a disposable copy of the existing workspace sequence with a real crop result.

Run from this repository with the merged application path and a new .cpp destination.
Compile the result in place of ProjectPortabilityUiTests.cpp in the separate QA target.
Use --workspace-sequence in an isolated test environment. The original test stays intact.
"""
from base64 import b64encode
from hashlib import sha1, sha256
import json
from pathlib import Path
import subprocess
import sys
import tempfile

FIELDS = ("double X", "double y", "double Z", "float scale_0", "uint original_id",
          "ushort red", "ushort green", "ushort blue", "uchar text_color_valid",
          "double intensity", "uchar intensity_valid")
ROWS = (b"0 0 0 0.125 91 0 0 0 1 0 1\r\n",
        b"2 0 0 0.25 44 4 7 9 1 3 1\r\n",
        b"2 3 0 0.75 13 88 77 66 0 999 0\r\n",
        b"0 3 0 1.25 4000000123 65535 7 0 1 42.25 1\r\n",
        b"3 3 0 0.5 42 5 6 7 1 17 1\r\n")


def ply(rows):
    return (f"ply\r\nformat ascii 1.0\r\ncomment units m\r\nelement vertex {len(rows)}\r\n"
            + "".join(f"property {name}\r\n" for name in FIELDS)
            + "end_header\r\n").encode("ascii") + b"".join(rows)


def prepare(app, output):
    driver = Path(__file__).resolve().parents[2] / "native/tests/ProjectPortabilityUiTests.cpp"
    data = driver.read_bytes()
    assert sha1(f"blob {len(data)}\0".encode() + data).hexdigest() == "d85f546bc6d7b51afd1535e690ecf8ff976412af"
    with tempfile.TemporaryDirectory() as temp:
        src = Path(temp) / "測量 cloud.ply"
        dst = Path(temp) / "cropped"
        raw = ply(ROWS)
        src.write_bytes(raw)
        r = subprocess.run([app, "--crop-point-cloud", src, dst, "--bounds", "0,0,-1,2,3,1"],
                           capture_output=True, timeout=30, check=True)
        status = json.loads(r.stdout)
        assert status["ok"] and not status["error"]
        manifest = json.loads((dst / "crop.json").read_bytes())
        assert status["result"] == manifest and manifest["sourceSha256"] == sha256(raw).hexdigest()
        assert manifest["sourcePoints"] == 5 and manifest["keptPoints"] == 4
        assert manifest["tiles"] == [dict(cell=0, file="crop.ply", count=4, validColorCount=3,
                                          validIntensityCount=3, intensityRange=[0, 42.25])]
        tile = (dst / "crop.ply").read_bytes()
        assert tile == ply(ROWS[:4]) and src.read_bytes() == raw
    assert tile.count(b"2 3 0") == 1
    start = data.index(b'  const QByteArray ply="ply\\nformat ascii 1.0\\nelement vertex 4')
    stop = data.index(b'  const bool withCrop =', start)
    assert data[start:stop].count(b"\n") == 2
    fixture = b'  const QByteArray ply=QByteArray::fromBase64("' + b64encode(tile) + b'");\n'
    combined = data[:start] + fixture + data[stop:]
    hook = b"    snapshotTransaction(window, *doc, *view, root, saveAs, withCrop);"
    assert combined.count(hook) == 1
    combined = combined.replace(hook, b'    check(bytes(doc->scenePath())==ply, "moved layer matches real crop bytes");\n' + hook)
    with output.open("xb") as f:
        f.write(combined)
    print(json.dumps(dict(sourceSha256=sha256(raw).hexdigest(), cropSha256=sha256(tile).hexdigest(),
                          driverSha256=sha256(combined).hexdigest(), ids=[91,44,13,4000000123], deletedBit=1)))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Use without -O")
    prepare(Path(sys.argv[1]).resolve(strict=True), Path(sys.argv[2]))
