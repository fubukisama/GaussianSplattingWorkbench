"""Frozen collection file observer. Use common world cameras; never fit to an exported layer."""
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import sys
import numpy as np

spec = importlib.util.spec_from_file_location("splat_oracle", Path(__file__).resolve().parents[1]/"gaussian-glb"/"appearance.py")
ref = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ref)
out = Path(os.environ["GSW_GLB_EVIDENCE"])


def parameters(kind):
    if kind == "3dgs":
        return .01, np.array([75.,-20.,8.]), np.array([-115.,35.,5.]), .72, np.array([0.,0.,1.]), 90.
    return .001, np.array([-350.,180.,-20.]), np.array([730.,-260.,120.]), .65, np.array([0.,1.,0.]), -40.


def fixtures():
    ref.fixtures()  # known degree-three, anisotropic, semi-transparent synthetic splats
    for kind,unit in (("3dgs","cm"),("2dgs","mm")):
        factor,pivot,*_=parameters(kind)
        initial=out/(kind+".ply")
        head,data=initial.read_text(encoding="ascii").split("end_header\n",1)
        keys=[s.split()[-1] for s in head.splitlines() if s.startswith("property ")]
        rows=np.loadtxt(data.splitlines(),ndmin=2)
        rows[:,:3]=rows[:,:3]/factor+pivot
        for i,k in enumerate(keys):
            if k.startswith("scale_"):rows[:,i]-=math.log(factor)
        dest=out/kind;dest.mkdir()
        with (dest/"model.ply").open("x",encoding="ascii",newline="\n") as f:
            f.write(head.replace("comment units m\n",f"comment units {unit}\n")+"end_header\n")
            np.savetxt(f,rows,fmt="%.16g")


def product(a,b):
    # XYZW Hamilton product. Rotation of local tangents precedes scene rotation.
    av,aw=a[:3],a[3];bv,bw=b[:3],b[3]
    return np.r_[aw*bv+bw*av+np.cross(av,bv),aw*bw-av@bv]


def expected(kind,eye):
    u,pivot,translation,s,axis,angle=parameters(kind)
    p,q,sc,op,sh=(a[:11] for a in ref.ply(out/kind/"model.ply"))
    half=math.radians(angle)/2
    rot=np.r_[axis*math.sin(half),math.cos(half)]; R=ref.axes(rot)
    means=((p-pivot)@R.T*s+pivot+translation)*u
    # Independent direction gather in the SOURCE frame: do not use the writer's
    # SH rotation/rebaking code. Encode this camera's evaluated color in DC only.
    lit=np.zeros_like(sh)
    for i,point in enumerate(means):
        direction=R.T@ref.norm(point-eye)
        lit[i,0]=(ref.basis(direction)@sh[i])/.2820947918
    return means,np.stack([product(rot,b) for b in q]),sc*s*u,op,lit


def observe(kind):
    disc=kind=="2dgs";before=os.environ.get("BASELINE")=="1"
    directory=out/"set";m=json.loads((directory/"scene.json").read_text(encoding="utf-8-sig"))
    rows=m["objects"];assert m["scope"]=="selected" and m["referenceId"]=="other-reference"
    assert [v["id"] for v in rows]==["3dgs","2dgs"] and [v["visible"] for v in rows]==[True,False]
    assert [v["name"] for v in rows]==["model.ply","model.ply"]
    names=[v["file"] for v in rows]
    assert len(set(names))==2 and all(Path(n).name==n and not Path(n).is_absolute() for n in names)
    assert {f.name for f in directory.iterdir()}==set(names)|{"scene.json"}
    source=(out/kind/"model.ply").read_bytes();item=directory/names[int(disc)];raw=item.read_bytes()
    report=dict(kind=kind,baseline=before,file=item.name,sourceSha256=hashlib.sha256(source).hexdigest(),
                sha256=hashlib.sha256(raw).hexdigest())
    if before:
        assert raw.startswith(b"ply\n") and item.suffix==".ply" and not list(directory.glob("*.glb"))
        report["witness"]="collection_wrote_only_ply"
    else:
        assert m["format"]=="glb" and m["unit"]=="m" and m["upAxis"]=="Y" and m["metresPerCoordinate"]==1
        assert item.suffix==".glb" and raw[:4]==b"glTF"
        target=ref.glb(item,disc,False);back=ref.ply(out/(kind+"-reopened.ply"))
        assert (back[2].shape==(11,2 if disc else 3)) and back[4].shape==(11,16,3)
        pos=expected(kind,np.array([0.,0.,2.3]))[0]
        err=float(np.max(np.abs(target[0]-pos@ref.M.T)))
        assert err<2e-6 and np.max(np.abs(back[0]-pos))<2e-6
        report["maxWorldMetresError"]=err;report["views"]={}
        for name,eye in (("front",[0.,0.,2.3]),("oblique",[1.75,.3,1.15]),("reverse",[-1.05,.25,-2.05])):
            eye=np.array(eye);up=np.array([0.,1.,0.]);world=expected(kind,eye)
            a=ref.render(world,eye,up);b=ref.render(target,ref.M@eye,ref.M@up);c=ref.render(back,eye,up)
            point=ref.render(world,eye,up,"centres")
            recentered=ref.render((world[0]-world[0].mean(axis=0),*world[1:]),eye,up)
            row=dict(export_rmse=ref.rmse(a,b),reopen_rmse=ref.rmse(a,c),points_rmse=ref.rmse(a,point),
                     dc_only_rmse=ref.rmse(b,ref.render(target,ref.M@eye,ref.M@up,"dc-only")),
                     recentered_rmse=ref.rmse(a,recentered))
            panels=[a,b,c,point,recentered]
            if disc:
                thin=ref.render(world,eye,up,"thin-volume");row["thin_volume_rmse"]=ref.rmse(a,thin);panels.append(thin)
            report["views"][name]=row
            ref.image(out/f"batch-{kind}-{name}.png",np.hstack(panels))
        views=report["views"].values()
        assert max(max(v["export_rmse"],v["reopen_rmse"]) for v in views)<.001
        assert min(v["points_rmse"] for v in views)>.02 and max(v["recentered_rmse"] for v in views)>.035
        assert max(v["dc_only_rmse"] for v in views)>.005
        if disc:assert max(v["thin_volume_rmse"] for v in views)>.001
    (out/f"batch-{kind}-metrics.json").write_text(json.dumps(report,indent=2),encoding="utf8")
    print(json.dumps(report))


if __name__=="__main__":
    if sys.argv[1]=="fixtures":fixtures()
    else:observe(sys.argv[1])
