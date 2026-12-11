"""Independent LAS reader checks original point records, CRS, grid boundaries, and transaction failures."""
from pathlib import Path
import hashlib,json,os,subprocess,sys
qa=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(qa/"las-points"))
from make_fixtures import make
from check_exchange import compare
def command(exe,src,dest,bounds,grid="2,1,1",extra=()):
    return subprocess.run([str(exe),"--crop-point-cloud",str(src),str(dest),"--bounds",bounds,"--grid",grid,*extra],
                          stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=100)
def verify(exe,root):
    external=root/"originals";make(external);results={}
    box="649999.125,4499000,100,650001.125,4501000,200"
    for label in [f"points-{n}" for n in (0,1,2,3,6,7,8)]+["evlr"]:
        for ext in ("las","laz"):
            name=label+"."+ext;src=external/name;dst=root/(label+"-"+ext)
            before=hashlib.sha256(src.read_bytes()).hexdigest();p=command(exe,src,dst,box)
            assert p.returncode==0,(name,p.stdout[-2048:])
            manifest=json.loads((dst/"crop.json").read_bytes())
            assert manifest["sourceSha256"]==before and manifest["sourcePoints"]==5 and manifest["keptPoints"]==3 and [t["cell"] for t in manifest["tiles"]]==[0,1]
            # X=650000.125 is on the shared face: belongs to the right cell exactly once.
            parts=[compare(src,dst/("tile_0_0_0."+ext),[0]),compare(src,dst/("tile_1_0_0."+ext),[1,2])]
            assert hashlib.sha256(src.read_bytes()).hexdigest()==before
            results[name]=parts
    src=external/"points-8.laz";dst=root/"outside";p=command(exe,src,dst,box,"1,1,1",["--outside"])
    assert p.returncode==0,p.stdout[-2048:];results["outside"]=compare(src,dst/"crop.laz",[3,4])
    for name in ("truncated.laz","broken-table.laz","truncated.las","unknown-vlr.las","extra.las"):
        dst=root/("bad-"+name)
        p=command(exe,external/name,dst,box);assert p.returncode==2 and not dst.exists(),(name,p.returncode,p.stdout[-1024:])
    old=root/"existing";old.mkdir();(old/"sentinel").write_bytes(b"ORIGINAL")
    assert command(exe,src,old,box).returncode==2 and list(old.iterdir())==[old/"sentinel"] and (old/"sentinel").read_bytes()==b"ORIGINAL"
    return results
