"""Check two ordinary points per encoding, with independent byte and numeric controls."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

if len(sys.argv) != 2 or not __debug__:
    raise SystemExit("Use python3 -B probe.py PATH_TO_READER")
reader = Path(sys.argv[1]).resolve()
formats = ("ascii", "binary_little_endian", "binary_big_endian")
cases = [
    ("float", "uchar", "f", "B", "comment unit cm\n", "cm", 1.125),
    ("double", "ushort", "d", "H", "obj_info units mm\n", "mm", 1000000.125),
    ("double", "uchar", "d", "B", "", "", 1000000.125),
]
names = ["x","red","intensity","y","id","blue","z","green"]
results = []
hashes = set()

def check(path, raw):
    path.write_bytes(raw)
    sha = hashlib.sha256(raw).hexdigest()
    assert sha not in hashes
    hashes.add(sha)
    p = subprocess.run([str(reader),str(path)], check=True, stdout=subprocess.PIPE)
    r = json.loads(p.stdout)
    assert path.read_bytes() == raw and r["sha256"] == sha
    assert r["extent"]
    return r

with tempfile.TemporaryDirectory() as tmp:
    for ct, rgb, c, b, decl, unit, x in cases:
        maximum = 255 if b == "B" else 65535
        kinds = [ct,rgb,"double",ct,"uint",rgb,ct,rgb]
        pts = [[x,0,-1.25,2.5,4000000001,maximum,-4,maximum//2],
               [x+0.25,maximum,0,2.75,7,1,-3.5,0]]
        ref = None
        for fmt, order in zip(formats, ("","<",">")):
            key = (unit or "unknown") + "-" + fmt
            header = "ply\nformat " + fmt + " 1.0\n" + decl + "element vertex 2\n"
            header += "".join(f"property {typ} {name}\n" for typ,name in zip(kinds,names))
            data = (header+"end_header\n").encode()
            for pt in pts:
                data += (struct.pack(order+c+b+"d"+c+"I"+b+c+b,*pt) if order else
                         (" ".join(map(str,pt))+"\n").encode())
            r = check(Path(tmp)/(key+".ply"),data)
            assert r["load"] and r["visit"] and not r["error"] and not r["visitError"], r
            assert r["fields"] == names and r["sourceCount"] == len(r["display"]) == len(r["rows"]) == 2
            assert r["double"] == (c == "d") and r["shift"] == (x >= 100000)
            assert not r["splat"] and not r["previewOnly"]
            assert r["unit"] == unit and r["declared"] == bool(unit), r
            for i,pt in enumerate(pts):
                xyz = [i,pt[0],pt[3],pt[6]]
                colors = [struct.unpack("<f",struct.pack("<f",pt[j]/maximum))[0] for j in (1,7,5)]
                assert r["display"][i] == xyz+colors, r
                assert r["rows"][i] == xyz+colors+[pt], r
            values = {k:v for k,v in r.items() if k != "sha256"}
            if ref is None:
                ref = values
            assert values == ref
            results.append({"case":key,"sha256":r["sha256"],"observed":values})
    # A valid generic PLY scalar table, with no Z coordinate.
    data = (b"ply\nformat ascii 1.0\nelement vertex 2\nproperty float x\n"
            b"property float y\nend_header\n1 2\n3 4\n")
    r = check(Path(tmp)/"xy.ply",data)
    assert not r["load"] and not r["visit"] and not r["display"] and not r["rows"]
    assert all("x, y, and z" in r[k] for k in ("error","visitError")), r
    print(json.dumps({"supported":results,"xyBoundary":r,"unchangedInputs":len(hashes)},
                     indent=2,ensure_ascii=False))
