"""Independently read every retained point and compare actual viewport pixels on Windows."""
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import numpy as np
from PIL import Image
from plyfile import PlyData

root = Path(sys.argv[1]).resolve()
observed = {}
def need(good, why):
    if not good:
        raise ValueError(why)
for mode in ("resident", "paged"):
    d = root / mode
    result = json.loads((d / "result.json").read_text(encoding="utf8"))
    need(result["passed"] and result["renderPath"] == mode and result["projectReopened"] and
         result["headerlessOverride"] and result["duplicateBlocked"] and result["cancelPreservesScene"] and
         result["languages"] and result["badRow"] == 32, "real window outcome")
    expected = np.array([[650000.000000001,4500000.00000001,-.125,0,1,255],
                         [650000.25,4500000.5,2.75,252,64,32],[650001.5,4500001.,-.75,127,128,129]])
    for ext in ("xyz","csv"):
        lines=(d/("export."+ext)).read_text("utf8").splitlines()
        rows=list(csv.reader(lines)) if ext=="csv" else [line.split() for line in lines]
        if ext=="csv":
            need(rows.pop(0)==["x","y","z","red","green","blue"],"current CSV header")
        need(np.array_equal(np.array(rows,dtype=np.float64),expected),"actual emitted text values")
        a=PlyData.read(str(d/("reimport-"+ext+".ply")))["vertex"].data
        need(np.array_equal(np.column_stack([a[k] for k in ("x","y","z","red","green","blue")]),expected),"point coordinates / RGB changed on reimport")
        need(any(x["format"]==ext and x["mappingShown"] is False and x["points"]==3 for x in result["workbenchExports"]),"direct route was not used")
    a=PlyData.read(str(d/"mapped.ply"))["vertex"].data
    x,y=np.meshgrid(np.arange(41),np.arange(31));x=x.ravel();y=y.ravel()
    need(len(a)==len(x) and np.array_equal(a["x"],650000.125+x/16) and
         np.array_equal(a["y"],4500000.25+y/16) and np.all(a["z"]==101.5),"64-bit survey coordinates")
    missing=x==1
    need(np.array_equal(a["intensity_valid"],~missing) and np.all(np.isnan(a["intensity"][missing])) and
         np.array_equal(a["intensity"][~missing],x[~missing]*.5) and np.all(a["gsw_point_intensity_code"][x==0]==1) and
         np.all(a["gsw_point_intensity_code"][missing]==0),"missing vs real zero")
    for k,raw,display in (("red",60000,233),("green",6000,23),("blue",8000,31)):
        need(np.all(a["text_"+k]==raw) and np.all(a[k]==display),"original RGB encoding")
    meta=result["mapped"]
    need(meta["columnsZeroBased"]==[2,4,5,6,7,1,3] and meta["rgbMaximum"]==65535 and
         meta["intensityRange"]==[0,20] and meta["validIntensityCount"]==1240,"reopened mapping")
    rgb,gray=[np.asarray(Image.open(d/f).convert("RGB"),dtype=np.int16) for f in ("rgb.png","intensity.png")]
    need(rgb.shape==gray.shape,"paired frames")
    h,w=rgb.shape[:2]; sl=np.s_[h//5:h*4//5,w//6:w*5//6];r,g,b=rgb[sl].transpose(2,0,1)
    original=(r>105)&(r>g*2)&(r>b*2); gray=gray[sl]; matched=original & (np.ptp(gray,axis=2)<55)
    need(original.sum()>65 and matched.sum()>.5*original.sum() and (matched&(gray[:,:,1]<100)).sum()>5 and
         (matched&(gray[:,:,1]>130)).sum()>5,"rendered grayscale on the actual colored points")
    need((d/"column-mapping.png").stat().st_size>1000,"actual column dialog capture")
    observed[mode]={"points":len(a),"validIntensity":int((~missing).sum()),"missing":int(missing.sum()),
                    "coloredPixels":int(original.sum()),"grayAtSamePixels":int(matched.sum()),
                    "exportedFormats":["xyz","csv"],"maxCoordinateError":0}
report={"status":"PASS","source":os.environ["GITHUB_SHA"],"tree":subprocess.check_output(["git","rev-parse","HEAD^{tree}"],text=True).strip(),
        "run":os.environ["GITHUB_RUN_ID"],"modes":observed}
(root/"acceptance.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")
print(json.dumps(report))
