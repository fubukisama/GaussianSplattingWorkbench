"""Observe each frozen original boundary without modifying its input."""
import json,subprocess,sys
from pathlib import Path
root=Path(sys.argv[2]); rows={}
tests=[("valid","points-8.laz",0),("cancel","points-3.laz",10)]
tests += [("refuse",s,11) for s in ("truncated.las","truncated.laz","extra.las","wave.las","unknown-vlr.las","copc.laz","bad-scale.las")]
for mode,name,expected in tests:
    try:
        r=subprocess.run([sys.argv[1],mode,str(root/name)],capture_output=True,timeout=18)
        rows[mode+":"+name]={"return":r.returncode,"windowsHex":hex(r.returncode&0xffffffff),"expected":expected,"stdout":r.stdout.decode(errors="replace")[-300:]}
    except subprocess.TimeoutExpired:rows[mode+":"+name]={"return":None,"expected":expected,"timeout":True}
Path("diagnosis.json").write_text(json.dumps(rows,indent=2),encoding="utf8");print(json.dumps(rows))
if rows["valid:points-8.laz"]["return"]!=0 or not any(v["return"]!=v["expected"] for v in rows.values()):
    raise SystemExit("original failure not isolated; this never qualifies a release")
