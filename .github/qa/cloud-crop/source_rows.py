"""Public full-source crop contract: sparse viewport samples must not be the data source."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys

N = 1_000_003
LOW = 650000.125
Y = 4500000.25
ROW = struct.Struct("<dddIHB")
def make(path):
    with path.open("xb") as f:
        f.write((f"ply\nformat binary_little_endian 1.0\ncomment crs: EPSG:32653\nelement vertex {N}\n"
                 "property double x\nproperty double y\nproperty double z\nproperty uint source_id\n"
                 "property ushort intensity\nproperty uchar classification\nend_header\n").encode())
        for start in range(0, N, 8192):
            buf=bytearray()
            for i in range(start,min(start+8192,N)):
                # Only two source records are in this ROI; neither belongs to the 7-point sample.
                x=LOW if i in (12345,987651) else LOW+100+(i%1000)
                buf+=ROW.pack(x,Y,-1.,i,i%65536,i%31)
            f.write(buf)
def run(exe,root,expect_old=False):
    root.mkdir(parents=True,exist_ok=False)
    src=root/"survey.ply";dest=root/"kept";make(src)
    # The shipped native package includes qwindows, not the development-only
    # offscreen plugin. Use the actual runner platform even for the old parser.
    env=dict(os.environ,QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES="1",QT_QPA_PLATFORM="windows",GSW_FORCE_POINT_PAGING="1")
    with src.open("rb") as f: before=hashlib.file_digest(f,"sha256").hexdigest()
    p=subprocess.run([str(exe),"--crop-point-cloud",str(src),str(dest),"--bounds",
                      "650000,4500000,-2,650001,4500001,0"],env=env,cwd=root,
                     stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=90)
    with src.open("rb") as f: assert hashlib.file_digest(f,"sha256").hexdigest()==before
    if expect_old:
        assert p.returncode==1 and b"crop-point-cloud" in p.stdout and not dest.exists(),(p.returncode,p.stdout[-1000:])
        return {"outcome":"original does not perform requested crop","returncode":p.returncode,"points":N,
                "sourceSha256":before,"sourceUnchanged":True,"diagnostic":p.stdout.decode("utf8","replace")[-1600:]}
    assert p.returncode==0,p.stdout[-2000:]
    assert json.loads((dest/"crop.json").read_bytes())["sourceSha256"]==before
    plys=list(dest.glob("*.ply"));assert len(plys)==1,plys
    with plys[0].open("rb") as f:
        header=b""
        while not header.endswith(b"end_header\n"):
            line=f.readline();assert line and len(header)<100000;header+=line
        assert b"element vertex 2\n" in header and b"comment crs: EPSG:32653" in header
        data=f.read()
    expected=b"".join(ROW.pack(LOW,Y,-1.,i,i%65536,i%31) for i in (12345,987651))
    assert data==expected,(len(data),expected.hex(),data[:80].hex())
    return {"outcome":"two off-sample original rows preserved byte for byte","points":N,"ids":[12345,987651],"sourceSha256":before}
if __name__=="__main__":
    data=run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve(),"--original" in sys.argv)
    Path(sys.argv[3]).write_text(json.dumps(data,indent=2)+"\n",encoding="utf8")
    print(json.dumps(data))
