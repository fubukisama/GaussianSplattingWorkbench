"""Independent spatial + raw LiDAR record verifier. lazrs / laspy, never the app's codec."""
import hashlib
import json
import os
from pathlib import Path
import sys
if os.environ.get("GSW_LAS_QA_SITE"):sys.path.insert(0,os.environ["GSW_LAS_QA_SITE"])
import laspy
import numpy as np

def need(v,why):
    if not v: raise ValueError(why)

def read(p):
    with laspy.open(p,laz_backend=laspy.LazBackend.Lazrs) as reader:
        need(reader.header.are_points_compressed==(p.suffix.lower()==".laz"),"wrong compression flag: "+p.name)
        return reader.read()

def records(ls,ext=False):
    vlrs=(ls.evlrs if ext else ls.vlrs) or []
    return [(v.user_id,v.record_id,v.description,v.record_data_bytes().hex())
            for v in vlrs if v.user_id!="laszip encoded"]

def compare(src,dest,indices=None):
    a,b=read(src),read(dest)
    indices=np.arange(len(a.points)) if indices is None else np.asarray(indices)
    original=a.points.array[indices]
    need(a.header.version==b.header.version and a.point_format.id==b.point_format.id,"point schema "+dest.name)
    need(original.dtype==b.points.array.dtype and original.tobytes()==b.points.array.tobytes(),"raw XYZ / return bits / classification / intensity / GPS / 16-bit RGB/NIR or other source record changed: "+dest.name)
    need(np.array_equal(a.header.scales,b.header.scales) and np.array_equal(a.header.offsets,b.header.offsets),"survey scale or offset")
    need(np.array_equal(a.xyz[indices],b.xyz),"survey XYZ drift")
    need(a.header.global_encoding.value==b.header.global_encoding.value and a.header.uuid==b.header.uuid and a.header.file_source_id==b.header.file_source_id,"header identity")
    for ext in (False,True):need(records(a,ext)==records(b,ext),"CRS metadata, VLRs or EVLRs changed "+dest.name)
    need(np.allclose(b.header.mins,np.min(b.xyz,axis=0),rtol=0,atol=1e-8) and np.allclose(b.header.maxs,np.max(b.xyz,axis=0),rtol=0,atol=1e-8),"actual output bounds")
    histogram=np.bincount(np.asarray(b.return_number,dtype=int),minlength=16)[1:16]
    need(np.array_equal(histogram,b.header.number_of_points_by_return),"return inventory")
    return {"points":len(original),"format":a.point_format.id,"rawRecordSha256":hashlib.sha256(original.tobytes()).hexdigest(),"maxCoordinateError":float(np.abs(a.xyz[indices]-b.xyz).max()),"vlrs":len(records(b)),"evlrs":len(records(b,True))}

def check(root,out,mode):
    report={}
    if mode=="codec":
        for base in ["points-"+str(n) for n in (0,1,2,3,6,7,8)]+["evlr"]:
            for name,ext in (("-from-las.laz","las"),("-from-laz.las","laz"),("-again.las","las")):
                report[base+name]=compare(root/(base+"."+ext),out/(base+name))
        report["retained"]=compare(root/"points-8.laz",out/"retained.laz",[0,2,4])
        need((out/"unchanged.las").read_bytes()==b"KEEP","rejected write changed an existing file")
    else:
        from PIL import Image
        from plyfile import PlyData
        report["menu"]=compare(root/"points-3.las",out/"menu-export.laz")
        report["drop"]=compare(root/"調査_測量.laz",out/"drop-export.las")
        report["portable"]=compare(root/"調査_測量.laz",out/"after-reopen.laz")
        g=read(root/"調査_測量.laz")
        x,y=np.meshgrid(np.arange(41),np.arange(31));x=x.ravel();y=y.ravel()
        need(np.array_equal(g.X,x*64) and np.array_equal(g.Y,y*64) and np.all(g.Z==0) and
             np.allclose(g.xyz,np.column_stack([650000.125+x*.064,4500000.25+y*.064,np.full(len(x),101.5)]),rtol=0,atol=1.e-9) and
             np.array_equal(g.intensity,x*1200),"external camera/control view must contain the intended two-dimensional survey")
        working=PlyData.read(str(out/"display.ply"))["vertex"].data
        need(np.array_equal(np.column_stack([working[n] for n in ("x","y","z")]),g.xyz) and
             np.array_equal(working["intensity"],g.intensity) and np.array_equal(working["classification"],g.classification),"display work cloud differs")
        ui=json.loads((out/"ui.json").read_text("utf8"))
        from zipfile import ZipFile
        with ZipFile(out/"portable.gsw") as archive:
            manifest=json.loads(archive.read("project.json"));layers=manifest["sceneCollection"]
            layer=next(v for v in layers["objects"] if v["id"]==layers["activeId"])
            need(layer["lasCloud"]==ui["metadata"] and layer["intensityView"],"portable file lost active survey metadata")
            def member(rel):
                names=[n for n in archive.namelist() if n==rel or n.endswith("/"+rel)]
                need(len(names)==1,"missing archived survey measurement");return archive.read(names[0])
            work=member(layer["path"]);raw=member(layer["path"].rsplit("/",1)[0]+"/source.lasblob")
            need(hashlib.sha256(raw).hexdigest()==layer["lasCloud"]["sourceSha256"] and raw==(root/"調査_測量.laz").read_bytes() and
                 hashlib.sha256(work).hexdigest()==layer["lasCloud"]["workingSha256"] and work==(out/"display.ply").read_bytes(),"archived survey bytes differ")
        reopened=json.loads((out/"reopen-state.json").read_bytes())
        need(all(reopened[k] for k in ("workingFileExists","surveyFileExists","workspacePathChanged","viewportMatchesReopenedFile","sourceExportable","exportActionEnabled")) and not reopened["viewportStillAtSaveSession"],"viewport did not bind the reopened working file")
        need(ui["actualMenu"] and ui["actualDrop"] and ui["savedReopened"] and ui["cancelPreserved"] and ui["badPreserved"] and ui["displayMode"]==mode and ui["languages"] and ui["points"]==1271,"window suite not exercised")
        if mode=="resident":need(0<ui["boundedPreviewPoints"]<ui["points"],"test must distinguish sampled vertices from full exported input")
        im,gray=[np.asarray(Image.open(out/n).convert("RGB"),dtype=np.int16) for n in ("rgb.png","intensity.png")]
        h,w=im.shape[:2];sl=np.s_[h//5:h*4//5,w//6:w*5//6];r,gc,b=im[sl].transpose(2,0,1);gr=gray[sl]
        red=(r>105)&(r>2*gc)&(r>2*b);matches=red & (np.ptp(gr,axis=2)<55)
        need(red.sum()>65 and matches.sum()>.5*red.sum() and (matches & (gr[:,:,1]<100)).sum()>5 and (matches & (gr[:,:,1]>130)).sum()>5,"intensity not displayed on the actual colored points")
        report["pixels"]={"original":int(red.sum()),"sameLocationGray":int(matches.sum())}
        plain=read(out/"plain.laz");coords=np.array([[650000.000000001,4500000.00000001,-.125],[650000.25,4500000.5,2.75],[650001.5,4500001,-.75]])
        error=np.max(np.abs(plain.xyz-coords),axis=0);ulp=np.spacing(np.abs(coords)).max(axis=0)
        need(plain.point_format.id==7 and len(plain.points)==3 and np.all(error<=.5*plain.header.scales+ulp) and
             np.array_equal(plain.intensity,[0,2145,65535]) and np.array_equal(plain.classification,[2,3,205]) and
             np.array_equal(plain.red,np.array([0,128,255])*257) and np.array_equal(plain.green,np.array([64,16,8])*257) and
             np.array_equal(plain.blue,np.array([255,16,0])*257),"ordinary full PLY quantization or scalar map")
        need((out/"generic-unchanged.las").read_bytes()==b"KEEP","unrepresentable point export replaced existing destination")
        report["generic"]={"points":3,"scales":plain.header.scales.tolist(),"maxErrors":error.tolist()}
    return report

if __name__=="__main__":
    result=check(Path(sys.argv[1]),Path(sys.argv[2]),sys.argv[3])
    (Path(sys.argv[2])/"measurements.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf8")
    print("LAS_INDEPENDENT_READBACK_PASS",sys.argv[3],len(result))
