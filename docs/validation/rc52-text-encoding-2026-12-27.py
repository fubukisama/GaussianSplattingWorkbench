"""Two UTF-8 point layouts, toggling BOM and line endings independently."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

if len(sys.argv) != 2 or not __debug__:
    raise SystemExit("Use python3 -B probe.py PATH_TO_PROBE")
probe = Path(sys.argv[1]).resolve()
cases = [
    ("観測.csv", "comma", 1, [4,6,1,3,7,5,0],
     '"反射強度",Z[cm],地点,R,X[cm],B,Y[cm],G\n'
     '// 測点の記録・坐标原值\n'
     '0,-0.5,"東,一",0,650000.125,255,4500000.25,128\n'
     '12.5,2,"西,二",250,650000.375,8,4500000.75,10\n',
     ["反射強度","Z[cm]","地点","R","X[cm]","B","Y[cm]","G"],
     [["0","-0.5","東,一","0","650000.125","255","4500000.25","128"],
      ["12.5","2","西,二","250","650000.375","8","4500000.75","10"]]),
    ("测量.xyz", "tab", 2, [1,3,5,6,4,0,2],
     "# 測量データ　单位见表头\n"
     "B\tX[cm]\t反射强度\tY[cm]\tG\tZ[cm]\tR\n"
     "255\t650000.125\t0\t4500000.25\t128\t-0.5\t0\n"
     "8\t650000.375\t12.5\t4500000.75\t10\t2\t250\n",
     ["B","X[cm]","反射强度","Y[cm]","G","Z[cm]","R"],
     [["255","650000.125","0","4500000.25","128","-0.5","0"],
      ["8","650000.375","12.5","4500000.75","10","2","250"]])
]

def sha(raw):
    return hashlib.sha256(raw).hexdigest()

rows = [(650000.125,4500000.25,-.5,0,128,255,0,1),
        (650000.375,4500000.75,2,250,10,8,12.5,255)]
expected = b"".join(struct.pack("<3d3B3dBdBB",x,y,z,r,g,b,r,g,b,1,i,1,code)
                    for x,y,z,r,g,b,i,code in rows)
outputs = []
reference = None
with tempfile.TemporaryDirectory() as tmp:
    for name,delimiter,header,mapping,layout,names,cells in cases:
        path = Path(tmp)/name
        for bom in (False,True):
            for eol,newline in (("LF","\n"),("CRLF","\r\n")):
                raw = (b"\xef\xbb\xbf" if bom else b"") + layout.replace("\n",newline).encode("utf-8")
                path.write_bytes(raw)
                p = subprocess.run([str(probe),str(path)], stdout=subprocess.PIPE, check=True)
                doc = json.loads(p.stdout.decode("utf-8"))
                assert path.read_bytes() == raw
                assert doc["columns"] == names and doc["cells"] == cells
                assert not doc["standard"] and doc["lines"] == [3,4]
                assert doc["meta"] == {
                    "schema":"gsw.text_points/1","name":name,"sourceSha256":sha(raw),
                    "delimiter":delimiter,"headerLine":header,"columnsZeroBased":mapping,
                    "pointCount":2,"hasRgb":True,"hasIntensity":True,"skippedLines":0,
                    "validColorCount":2,"validIntensityCount":2,"rgbMaximum":255,
                    "intensityRange":[0,12.5]}
                ply = bytes.fromhex(doc["ply"])
                head,body = ply.split(b"end_header\n",1)
                assert head.startswith(b"ply\nformat binary_little_endian 1.0\ncomment unit cm\nelement vertex 2\n")
                assert body == expected
                if reference is None:
                    reference = ply
                assert ply == reference
                outputs.append(dict(name=name,bom=bom,eol=eol,sourceSha256=sha(raw),
                                    plySha256=sha(ply),headerLine=header,columnsZeroBased=mapping))
assert len({r["sourceSha256"] for r in outputs}) == len(outputs) == 8
print(json.dumps(dict(qt=doc["qt"],passed=len(outputs),recordsPerFile=2,
                      expectedBodySha256=sha(expected),cases=outputs), ensure_ascii=False, indent=2))
