"""Remote-only acceptance via the actual native command, UI, and independent file decoders."""
import hashlib,io,json,os,shutil,subprocess,sys,traceback,zipfile
from pathlib import Path
base=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(base/"native/tests/las"))
from qa_storage import make_owned
sys.path.insert(0,str(base/".github/qa/cloud-crop"))
from source_rows import run as sparse, make as make_sparse, ROW, LOW, Y
from survey_rows import verify as fields, make as make_survey, compare
from grid_files import edges,memory,sha

def persist(output,data):output.write_text(json.dumps(data,sort_keys=True,indent=2)+"\n",encoding="utf-8")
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
            witnesses=sparse(exe,root/"sparse");grid=edges(exe,root);las=fields(exe,root);rss=memory(exe,root)
            if retained:
                shutil.copytree(root/"sparse"/"kept",out/"off-sample")
                for src in (root/"originals").glob("*"):
                    if src.name.startswith(("evlr.","points-")): (out/"originals").mkdir(exist_ok=True);shutil.copy2(src,out/"originals"/src.name)
                for k in las:shutil.copytree(root/("outside" if k=="outside" else k.replace(".","-")),out/("outside" if k=="outside" else k.replace(".","-")))
                for k in grid:shutil.copytree(root/("cut-"+k),out/("cut-"+k))
            persist(out/"measurements.json",{"sparse":witnesses,"grid":grid,"survey":las,"memory":rss})
        else:
            inputs=root/"inputs";make_survey(inputs);make_sparse(inputs/"survey.ply")
            before={n:sha(inputs/n) for n in ("survey.ply","points-8.laz")}
            subprocess.run([str(exe),"--smoke-test-source-cloud-crop",str(inputs),"--language","en_US","--theme","dark"],env=env,timeout=230,check=True)
            away=root/"originals-away";assert not inputs.exists() and {n:sha(away/n) for n in before}==before
            w=json.loads((out/"window.json").read_bytes())
            assert 0<w["liveLodRows"]<w["sourceRows"]==1_000_003 and w["liveLodHits"]==0 and w["cancelProgress"]>0 and w["cancelPreserved"] and w["trilingual"]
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
