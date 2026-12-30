"""RC53 signed numeric controls. Invoke with the adjacent QtCore probe."""
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

if len(sys.argv) != 2 or not __debug__:
    raise SystemExit("Use python3 -B probe.py PATH_TO_PROBE")
reader = Path(sys.argv[1]).resolve()
header = "X,Y,Z,Intensity\n"
valid = [
    ("decimal.csv", header + "650000.125,-2.5,0.125,0\n-4,5,-0.25,-2\n3,1,8,NaN\n"),
    ("signed.csv", header + '  +6.50000125E+5 , "-.25e+1" , +1.25E-1 , +0\n'
                    '-4E+0, +.5E+1, -25e-2, -2E0\n+3,+1,+8,NaN\n'),
    ("mapped.xyz", "  +0   +6.50000125E+5  +1.25E-1  -.25e+1  \n"
                   "-2E0  -4E+0   -25e-2 +.5E+1\nNaN  +3  +8 +1\n"),
]
controls = [
    ("coordinate.csv", header + "NaN,+2,-3,0\n", "NaN"),
    ("comma.csv", header + '"1,25",+2,-3,0\n', "1,25"),
]
points = [(650000.125,-2.5,0.125,0.,1,255),(-4.,5.,-.25,-2.,1,1),(3.,1.,8.,None,0,0)]
results = []
reference = None

def sha(data):
    return hashlib.sha256(data).hexdigest()

def read(path, text, manual=False):
    raw = text.encode("utf-8")
    path.write_bytes(raw)
    p = subprocess.run([str(reader),str(path),"manual" if manual else "named"],
                       check=True,stdout=subprocess.PIPE)
    doc = json.loads(p.stdout.decode("utf-8"))
    assert path.read_bytes() == raw
    assert not doc["inspectError"] and not doc["cancelled"]
    results.append({"name":path.name,"sha256":sha(raw),"intact":True,"lines":doc["lines"]})
    return doc

with tempfile.TemporaryDirectory() as tmp:
    for name,text in valid:
        manual = name.endswith(".xyz")
        data = read(Path(tmp)/name,text,manual)
        assert data["stage"] and data["hasPath"] and not data["mappingError"] and not data["convertError"], data
        assert data["lines"] == ([1,2,3] if manual else [2,3,4])
        m = data["meta"]
        assert m["schema"] == "gsw.text_points/1" and m["sourceSha256"] == results[-1]["sha256"]
        assert m["columnsZeroBased"] == ([1,3,2,-1,-1,-1,0] if manual else [0,1,2,-1,-1,-1,3])
        assert m["delimiter"] == ("space" if manual else "comma") and m["headerLine"] == int(not manual)
        assert m["pointCount"] == 3 and m["hasIntensity"] and not m["hasRgb"]
        assert m["validIntensityCount"] == 2 and m["intensityRange"] == [-2,0]
        ply = bytes.fromhex(data["ply"])
        head,body = ply.split(b"end_header\n",1)
        assert b"comment unit " not in head and b"element vertex 3\n" in head
        decoded = list(struct.iter_unpack("<4dBB",body))
        assert len(decoded) == len(points)
        for actual,expected in zip(decoded,points):
            assert actual[:3] == expected[:3] and actual[4:] == expected[4:]
            assert (math.isnan(actual[3]) if expected[3] is None else actual[3] == expected[3])
        if reference is None:
            reference = ply
        assert ply == reference
        results[-1].update(columns=m["columnsZeroBased"],plySha256=sha(ply),outcome="imported")
    for name,text,cell in controls:
        data = read(Path(tmp)/name,text)
        assert data["lines"] == [2] and data["cells"] == [[cell,"+2","-3","0"]]
        assert not data["stage"] and not data["hasPath"] and not data["meta"] and "ply" not in data
        error = data["mappingError"]
        assert error == data["convertError"] and "第 2 行、第 1 列" in error and "有限坐标" in error, data
        results[-1].update(outcome="rejected",firstCell=cell,diagnostic=error)
assert len({r["sha256"] for r in results}) == 5
print(json.dumps({"qt":data["qt"],"expectedXYZIntensityValidCode":points,
                  "accepted":3,"expectedRejections":2,"results":results},ensure_ascii=False,indent=2))
