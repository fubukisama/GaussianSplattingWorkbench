"""Remote-only acceptance via the actual native command, UI, and independent file decoders."""
import base64,hashlib,io,json,os,shutil,subprocess,sys,traceback,zipfile,zlib
from pathlib import Path
base=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(base/"native/tests/las"))
from qa_storage import make_owned
sys.path.insert(0,str(base/".github/qa/cloud-crop"))
from source_rows import run as sparse, make as make_sparse, ROW, LOW, Y
from survey_rows import verify as fields, make as make_survey, compare
from grid_files import edges,memory,sha

def persist(output,data):output.write_text(json.dumps(data,sort_keys=True,indent=2)+"\n",encoding="utf-8")
def source_boundaries(exe,root):
    """Catch an off-by-one-ULP plane and a table that borrows bytes from an EVLR."""
    import math,struct
    from survey_rows import command
    src=root/"integer-face.ply"
    row=struct.Struct("<dddI")
    header=(b"ply\nformat binary_little_endian 1.0\nelement vertex %d\nproperty double x\n"
            b"property double y\nproperty double z\nproperty uint source_id\nend_header\n")
    values=[math.nextafter(7.,-math.inf),7.,7.,math.nextafter(7.,math.inf)]
    rows=[row.pack(x,0.,0.,i) for i,x in enumerate(values)]
    src.write_bytes(header%4+b"".join(rows))
    dst=root/"integer-tiles"
    p=command(exe,src,dst,"0,-1,-1,100,1,1","100,1,1")
    assert p.returncode==0,p.stdout[-1024:]
    assert (dst/"tile_6_0_0.ply").read_bytes()==header%1+rows[0]
    assert (dst/"tile_7_0_0.ply").read_bytes()==header%3+b"".join(rows[1:])

    # The intact fixture was checked by fields(). Move the EVLR forward
    # one byte to leave a valid projection immediately after a short index.
    b=bytearray((root/"originals"/"evlr.laz").read_bytes())
    end=struct.unpack_from("<Q",b,235)[0]
    data=struct.unpack_from("<I",b,96)[0]
    table=struct.unpack_from("<q",b,data)[0]
    assert data<table<table+8<end<len(b)
    del b[end-1]
    struct.pack_into("<Q",b,235,end-1)
    damaged=root/"short-index.laz"
    damaged.write_bytes(b)
    dst=root/"must-not-publish"
    p=command(exe,damaged,dst,"649999.125,4499000,100,650001.125,4501000,200")
    assert p.returncode==2 and not dst.exists() and damaged.read_bytes()==b
    return {"gridCells":[6,7,7,7],"shortIndexRefused":True}

def main(mode,exe):
    assert mode in ("files","window")
    root=make_owned("gsw-source-crop-");owner=root.parent.resolve()
    retained=os.environ.get("GSW_SOURCE_CROP_EVIDENCE")
    out=Path(retained)/mode if retained else root/"evidence";out.mkdir(parents=True,exist_ok=False)
    try:
        temp=root/"tmp";temp.mkdir()
        env=dict(os.environ,TEMP=str(temp),TMP=str(temp),TMPDIR=str(temp),GSW_UNTITLED_ROOT=str(root/"sessions"),GSW_SOURCE_CROP_UI_OUTPUT=str(out))
        (root/"sessions").mkdir()
        # Controller subprocesses inherit the same owned scratch location.
        os.environ.update({k:env[k] for k in ("TEMP","TMP","TMPDIR")})
        if mode=="files":
            from ply_axes import verify as verify_ply_axes
            verify_ply_axes(exe,root/"ply-axes")
            witnesses=sparse(exe,root/"sparse");grid=edges(exe,root);las=fields(exe,root)
            integrity=source_boundaries(exe,root);rss=memory(exe,root)
            if retained:
                shutil.copytree(root/"sparse"/"kept",out/"off-sample")
                for src in (root/"originals").glob("*"):
                    if src.name.startswith(("evlr.","points-")): (out/"originals").mkdir(exist_ok=True);shutil.copy2(src,out/"originals"/src.name)
                for k in las:shutil.copytree(root/("outside" if k=="outside" else k.replace(".","-")),out/("outside" if k=="outside" else k.replace(".","-")))
                for k in grid:shutil.copytree(root/("cut-"+k),out/("cut-"+k))
            persist(out/"measurements.json",{"sparse":witnesses,"grid":grid,"survey":las,"memory":rss,"integrity":integrity})
        else:
            inputs=root/"inputs";make_survey(inputs);make_sparse(inputs/"survey.ply")
            station=zlib.decompress(base64.b64decode((base/"native/tests/e57/stations.e57.zlib.b64").read_bytes()))
            assert hashlib.sha256(station).hexdigest()=="a9c8555d074b7d7d5fb95b3568b927de41f07d14eece74d9ea01c9adbe3916ae"
            (inputs/"測量.e57").write_bytes(station)
            (inputs/"attributes.csv").write_text("x,y,z,red,green,blue,intensity\n650000.125,4500000.25,101.5,65535,257,513,0\n650001.125,4500000.25,101.5,31,65535,8192,\n650010.125,4500000.25,101.5,60000,5,9,12.5\n",encoding="utf8")
            before={n:sha(inputs/n) for n in ("survey.ply","points-8.laz","測量.e57","attributes.csv")}
            subprocess.run([str(exe),"--smoke-test-source-cloud-crop",str(inputs),"--language","en_US","--theme","dark"],env=env,timeout=230,check=True)
            away=root/"originals-away";assert not inputs.exists() and {n:sha(away/n) for n in before}==before
            w=json.loads((out/"window.json").read_bytes())
            assert 0<w["liveLodRows"]<w["sourceRows"]==1_000_003 and w["liveLodHits"]==0 and w["cancelProgress"]>0 and w["cancelPreserved"] and w["trilingual"]
            from plyfile import PlyData
            import numpy as np
            # These are tiny observation files, not the stress input. plyfile maps
            # binary arrays by default; keeping one alive until finally would
            # prevent Windows from removing its owned file in the ordinary suite.
            def read_witness(name):
                with (out/name).open("rb") as stream:
                    return PlyData.read(stream,mmap=False)
            st=read_witness("e57-cropped.ply");row=st["vertex"].data
            assert len(row)==1 and np.allclose([row[k][0] for k in ("x","y","z")],[650006.125,4500002.25,102.],rtol=0,atol=1.e-8)
            assert [row[k][0] for k in ("red","green","blue","intensity","e57_intensity_valid")]==[32,78,229,12.125,1]
            embedded=json.loads(base64.b64decode(next(s.split(" ",1)[1] for s in st.comments if s.startswith("gsw_e57_station "))))
            assert embedded==w["station"] and embedded["name"]=="東站" and embedded["cropTile"]=="crop.ply"
            assert embedded["pointCount"]==embedded["validIntensityCount"]==1 and embedded["translationMetres"]==[650008.125,4500001.25,101.5]
            tx=read_witness("text-cropped.ply")["vertex"].data;orig=read_witness("text-original.ply")["vertex"].data
            assert tx.tobytes()==orig[:2].tobytes() and tx["intensity_valid"].tolist()==[1,0] and tx["intensity"][0]==0 and tx["text_red"].tolist()==[65535,31]
            raw=(out/"off-sample/crop.ply").read_bytes().split(b"end_header\n",1)[1]
            assert raw==b"".join(ROW.pack(LOW,Y,-1.,i,i%65536,i%31) for i in (12345,987651)),raw[:80].hex()
            ref=away/"points-8.laz";shutil.copy2(ref,out/"original.laz")
            names=["tile_0_0_0.laz","tile_1_0_0.laz"];assert sorted(w["movedTiles"])==names
            reported={n:compare(ref,out/("reopened-"+n),ids) for n,ids in zip(names,([0],[2]))}
            import laspy
            expected=laspy.read(ref,laz_backend=laspy.LazBackend.Lazrs)
            with zipfile.ZipFile(out/"portable.gsw") as z:
                objs=json.loads(z.read("project.json"))["sceneCollection"]["objects"]
                assert len(objs)==2
                for o in objs:
                    m=o["lasCloud"];tile=names.index(m["name"]);index=(0,2)[tile];rel=o["path"]
                    def member(r):
                        matches=[n for n in z.namelist() if n==r or n.endswith("/"+r)]
                        assert len(matches)==1;return z.read(matches[0])
                    ply=member(rel);blob=member(rel.rsplit("/",1)[0]+"/source.lasblob")
                    assert hashlib.sha256(ply).hexdigest()==m["workingSha256"] and hashlib.sha256(blob).hexdigest()==m["sourceSha256"]
                    with laspy.open(io.BytesIO(blob),laz_backend=laspy.LazBackend.Lazrs) as rd:
                        points=rd.read().points.array
                    assert points.tobytes()==expected.points.array[index:index+1].tobytes()
            persist(out/"measurements.json",{"window":w,"originalHashes":before,"movedRawRecords":reported,"deletedSourceId":1})
        print("SOURCE_CROP_REAL_FILES_PASS",mode)
    except Exception:
        if retained:
            (out/"failure.txt").write_text(traceback.format_exc(),encoding="utf8")
            # Only compact self-authored inputs/outputs; never copy the stress corpus.
            total=0
            for item in sorted(root.rglob("*")):
                if item.suffix.lower() not in (".las",".laz",".ply",".prj",".gsw",".json") or not item.is_file() or item.is_symlink():continue
                s=item.stat().st_size
                if s>1024**2 or total+s>24*1024**2:continue
                target=out/"failure-files"/item.relative_to(root);target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(item,target);total+=s
        raise
    finally:
        if root.is_symlink() or root.resolve().parent!=owner or not root.name.startswith("gsw-source-crop-"):
            raise ValueError("unexpected QA directory")
        shutil.rmtree(root)
if __name__=="__main__":main(sys.argv[1],Path(sys.argv[2]).resolve())
