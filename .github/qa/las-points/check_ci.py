"""Verify the complete retained native window/codec artifact, not a synthetic status bit."""
import hashlib,json,os,subprocess,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from check_exchange import check
root=Path(sys.argv[1]).resolve()
def need(b,m):
    if not b:raise ValueError(m)
results={}
for mode in ("codec","resident","paged"):
    d=root/mode
    verified=check(d/"originals",d,mode)
    storage=json.loads((d/"storage.json").read_bytes())
    if storage["workspace"].casefold()!=storage["system"].casefold():
        need(all(storage[k] and storage[k].casefold()!=storage["system"].casefold() for k in ("fixture","childTemp","oracle")),"wrong survey scratch volume")
    need(json.loads((d/"measurements.json").read_bytes())==verified,"original bytes/frames differ from the runner measurement")
    if mode=="codec":
        need(len(verified)==25 and all(x["maxCoordinateError"]==0 for x in verified.values()),"LAS 0–3/6–8 and EVLR controls")
        results[mode]={"comparisons":len(verified),"formats":sorted({v["format"] for v in verified.values()}),"maxCoordinateError":0,"removedRows":2}
    else:
        ui=json.loads((d/"ui.json").read_bytes())
        need((d/"export-chooser.png").stat().st_size>1024 and ui["metadata"]["pointCount"]==1271,"true opened window")
        results[mode]={"points":verified["portable"]["points"],"maxCoordinateError":verified["portable"]["maxCoordinateError"],"pixels":verified["pixels"],"boundedPreviewPoints":ui["boundedPreviewPoints"],"generic":verified["generic"],"portable":ui["savedReopened"],"cancelPreserved":ui["cancelPreserved"],"badPreserved":ui["badPreserved"]}
log=(root/"ctest.log").read_text(encoding="utf-8-sig",errors="replace")
need("100% tests passed, 0 tests failed out of 3" in log and all("LAS_INDEPENDENT_READBACK_PASS "+m in log for m in results),"complete original CTest evidence")
report={"status":"PASS","source":os.environ["GITHUB_SHA"],"tree":subprocess.check_output(["git","rev-parse","HEAD^{tree}"],text=True).strip(),"run":os.environ["GITHUB_RUN_ID"],"modes":results}
(root/"acceptance.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")
print(json.dumps(report))
