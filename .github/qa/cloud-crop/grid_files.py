import hashlib,json,os,struct,subprocess,sys
from pathlib import Path
from survey_rows import command
def sha(path):
    with path.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()
def edges(exe,root):
    result={}
    # Source order deliberately interleaves cells. Two identical XYZ rows
    # straddle neither boundary; both are distinct original records.
    rel=[(1,1,1),(2,2,2),(0,0,0),(1,0,0),(1,0,0),(-1,0,0),(0,1,0),(0,0,1),(3,2,2)]
    groups={(0,0,0):[2],(1,0,0):[3,4],(0,1,0):[6],(0,0,1):[7],(1,1,1):[0,1]}
    for fmt in ("ascii","binary_big_endian","binary_little_endian"):
        src=root/(fmt+".ply");prj=src.with_suffix(".prj");prj.write_bytes(b'LOCAL_CS["survey",UNIT["metre",1]]\n')
        h=(f"ply\nformat {fmt} 1.0\ncomment original survey\n"
           "element vertex 9\nproperty ushort intensity\nproperty double z\nproperty uchar blue\nproperty double x\nproperty uint original_id\nproperty double y\nproperty float confidence\nend_header\n").encode()
        rows=[];origin=2.**30;step=2.**-10
        for i,(x,y,z) in enumerate(rel):
            v=(65534-i,origin+z*step,201-i,origin+x*step,i,origin+y*step,.25)
            if fmt=="ascii":rows.append(("  ".join(map(str,v))+"\n").encode())
            else:rows.append(struct.pack((">" if fmt=="binary_big_endian" else "<")+"HdBdIdf",*v))
        src.write_bytes(h+b"".join(rows));before=sha(src);dst=root/("cut-"+fmt)
        box=",".join(map(str,[origin]*3+[origin+2*step]*3))
        done=command(exe,src,dst,box,"2,2,2");assert done.returncode==0,done.stdout
        manifest=json.loads((dst/"crop.json").read_bytes())
        assert len(manifest["tiles"])==5 and manifest["keptPoints"]==7 and manifest["sourcePoints"]==9
        for cell,ids in groups.items():
            path=dst/("tile_%d_%d_%d.ply"%cell)
            assert path.read_bytes()==h.replace(b"element vertex 9",f"element vertex {len(ids)}".encode())+b"".join(rows[i] for i in ids),path
            assert path.with_suffix(".prj").read_bytes()==prj.read_bytes()
        assert before==sha(src);result[fmt]={"idsByCell":{str(k):v for k,v in groups.items()},"sourceSha256":before}
    bad=root/"broken.ply";bad.write_bytes(h+b"".join(rows)[:-1])
    assert command(exe,bad,root/"not-published",box).returncode==2 and not (root/"not-published").exists()
    bad.write_bytes(b"ply\nformat ascii 1.0\nelement vertex 2\nproperty float x\nproperty float y\nproperty float z\nend_header\n0 0 0\n1 bad 0\n")
    assert command(exe,bad,root/"not-published",box).returncode==2 and not (root/"not-published").exists()
    for tag,prop in (("mesh","element face 1\nproperty list uchar int vertex_indices\n"),("gaussian","property float scale_0\n")):
        other=root/(tag+".ply");other.write_text("ply\nformat ascii 1.0\nelement vertex 1\nproperty float x\nproperty float y\nproperty float z\n"+prop+"end_header\n0 0 0 0\n")
        assert command(exe,other,root/"not-published",box).returncode==2 and not (root/"not-published").exists()
    return result
def memory(exe,root):
    stats=[]
    pattern=[3,6,2,1,7,4,0,5]
    rows=[struct.pack("<dddIHB",i+.5,3.,.25,i,65000+i,i+1) for i in range(8)]
    block=b"".join(rows[x] for x in pattern)*1024
    header=b"ply\nformat binary_little_endian 1.0\nelement vertex %d\nproperty double x\nproperty double y\nproperty double z\nproperty uint source_id\nproperty ushort intensity\nproperty uchar classification\nend_header\n"
    for n in (262144,8388608):
        src=root/(str(n)+".ply");dst=root/(str(n)+"-tiles")
        with src.open("xb") as f:
            f.write(header%n)
            for _ in range(n//8192):f.write(block)
        rec=root/(str(n)+".json")
        subprocess.run([sys.executable,"-I","-B",str(Path(__file__).with_name("memory_probe.py")),str(rec),str(exe),"--crop-point-cloud",str(src),str(dst),"--bounds","0,0,0,8,4,1","--grid","8,1,1"],check=True,timeout=220)
        manifest=json.loads((dst/"crop.json").read_bytes());sample=json.loads(rec.read_bytes())
        assert manifest["sourcePoints"]==manifest["keptPoints"]==n and len(manifest["tiles"])==8 and 0<manifest["peakBufferedPayload"]<=manifest["blockPayloadLimit"]==4*1024**2
        for i in range(8):
            h=hashlib.sha256(header%(n//8));per=rows[i]*8192
            for _ in range((n//8)//8192):h.update(per)
            assert h.hexdigest()==sha(dst/(f"tile_{i}_0_0.ply"))
        stats.append(sample|{"inputBytes":src.stat().st_size,"points":n,"tiles":8,"allRowsReadBack":True,"bufferedPayloadBytes":manifest["peakBufferedPayload"]})
    assert stats[-1]["inputBytes"]>stats[-1]["perProcessCommitLimit"] and stats[-1]["peakProcessCommit"]<=stats[0]["peakProcessCommit"]+24*1024**2,stats
    return stats
