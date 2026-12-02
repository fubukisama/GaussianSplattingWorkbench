"""Observe each frozen original boundary without modifying its input."""
import json,os,subprocess,sys
from pathlib import Path
root=Path(sys.argv[2]); rows={}
tests=[("valid","points-8.laz",0),("cancel","points-3.laz",10)]
tests += [("refuse",s,11) for s in ("truncated.las","truncated.laz","extra.las","wave.las","unknown-vlr.las","copc.laz","bad-scale.las")]
fixed=sys.argv[3:]==["--fixed"]
if fixed:tests.append(("refuse","broken-table.laz",11))
for mode,name,expected in tests:
    try:
        r=subprocess.run([sys.argv[1],mode,str(root/name)],capture_output=True,timeout=18)
        rows[mode+":"+name]={"return":r.returncode,"windowsHex":hex(r.returncode&0xffffffff),"expected":expected,"stdout":r.stdout.decode(errors="replace")[-300:]}
    except subprocess.TimeoutExpired:rows[mode+":"+name]={"return":None,"expected":expected,"timeout":True}
out=Path(os.environ.get("GSW_LAS_QA_TMP","."))
(out/"diagnosis.json").write_text(json.dumps(rows,indent=2),encoding="utf8");print(json.dumps(rows))
abnormal={k for k,v in rows.items() if v["return"]!=v["expected"]}
if fixed:
    if abnormal:raise SystemExit("not all invalid inputs and cancellation were cleanly handled")
elif abnormal!={"refuse:truncated.laz"}:raise SystemExit("frozen original did not reproduce its specific failure")
