"""Remote CTest launcher: independent fixtures in a fresh private survey project."""
from pathlib import Path
import os,shutil,subprocess,sys,tempfile,json
qa=Path(__file__).resolve().parents[3]/".github/qa/las-points"
sys.path.insert(0,str(qa))
from make_fixtures import make
from check_exchange import check
mode,exe=sys.argv[1:3]
with tempfile.TemporaryDirectory(prefix="gsw-las-") as tmp:
    root=Path(tmp);cases=root/"external";make(cases)
    retained=os.environ.get("GSW_LAS_EVIDENCE")
    out=(Path(retained)/mode) if retained else root/"result"
    out.mkdir(parents=True,exist_ok=False)
    env=dict(os.environ,GSW_LAS_QA_OUTPUT=str(out),GSW_UNTITLED_ROOT=str(root/"sessions"))
    (root/"sessions").mkdir()
    args=[exe,str(cases),str(out)] if mode=="codec" else [exe,"--smoke-test-las-points",str(cases),"--language","en_US","--theme","dark"]
    subprocess.run(args,env=env,check=True,timeout=135)
    # The real GUI moves the source directory away before opening the travel copy.
    originals=cases if mode=="codec" else root/"originals-away"
    data=check(originals,out,mode)
    if retained:
        needed=[p.name for p in originals.iterdir() if p.name.startswith("points-") or p.name.startswith("evlr.") or p.name=="調査_測量.laz"]
        target=out/"originals";target.mkdir()
        for name in needed:shutil.copyfile(originals/name,target/name)
    (out/"measurements.json").write_text(json.dumps(data,indent=2)+"\n",encoding="utf8")
    print("LAS_INDEPENDENT_READBACK_PASS",mode,len(data))
