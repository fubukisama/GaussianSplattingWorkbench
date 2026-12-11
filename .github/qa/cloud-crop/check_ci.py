"""Bind the two observed public seams and actual outputs to the exact Windows build."""
from pathlib import Path
import json,os,subprocess,sys
root=Path(sys.argv[1])
files=json.loads((root/"files/measurements.json").read_bytes());win=json.loads((root/"window/measurements.json").read_bytes())
rss=files["memory"];sample=win["window"]
assert files["sparse"]["ids"]==[12345,987651] and files["sparse"]["points"]==1000003 and len(files["survey"])==17
assert len(files["grid"])==3 and len(rss)==2 and rss[1]["points"]==8388608 and rss[1]["allRowsReadBack"] and rss[1]["peakProcessCommit"]<=rss[1]["perProcessCommitLimit"]<rss[1]["inputBytes"]
assert sample["liveLodHits"]==0 and sample["cancelProgress"]>0 and sample["trilingual"] and 0<sample["liveLodRows"]<1000003 and len(win["movedRawRecords"])==2
assert sample["station"]["pointCount"]==sample["station"]["validIntensityCount"]==1 and sample["station"]["pointFrame"]=="file"
assert sample["text"]["pointCount"]==sample["text"]["validColorCount"]==2 and sample["text"]["validIntensityCount"]==1 and sample["text"]["rgbMaximum"]==65535
for name in ("e57-cropped.ply","text-cropped.ply","text-original.ply","original.laz","reopened-tile_0_0_0.laz","reopened-tile_1_0_0.laz"):
    assert (root/"window"/name).is_file() and (root/"window"/name).stat().st_size>0
for name in ("dialog-ja.png","dialog-en.png","dialog-zh.png","crop-box.png","paged-source.png"):
    assert (root/"window"/name).stat().st_size>400
assert (root/"window/portable.gsw").stat().st_size>0 and "100% tests passed, 0 tests failed out of 2" in (root/"ctest.log").read_text("utf-8-sig",errors="replace")
sha=subprocess.check_output(["git","rev-parse","HEAD"],text=True).strip();tree=subprocess.check_output(["git","rev-parse","HEAD^{tree}"],text=True).strip()
assert sha==os.environ["GITHUB_SHA"]
(root/"acceptance.json").write_text(json.dumps({"status":"PASS","source":sha,"tree":tree,"run":os.environ["GITHUB_RUN_ID"],"attempt":os.environ["GITHUB_RUN_ATTEMPT"],"inputPoints":1000003,"offSampleOriginalIds":[12345,987651],"liveLodRows":sample["liveLodRows"],"liveLodHits":0,"surveyRawRecordComparisons":33,"portableTiles":2,"memory":rss},indent=2)+"\n",encoding="utf8")
