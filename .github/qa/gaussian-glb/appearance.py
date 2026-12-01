"""Independent file and pixel observer. No Workbench math or user assets."""
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import sys
import numpy as np
from PIL import Image

out = Path(os.environ["GSW_GLB_EVIDENCE"])
K, S = "KHR_gaussian_splatting", "GSW_gaussian_surfels"
M = np.array([[1., 0, 0], [0, 0, 1], [0, -1, 0]])  # Z-up to glTF
N, F = 144, 143.


def fixtures():
    for surfel in [False, True]:
        dims = 2 if surfel else 3
        keys = ["x", "y", "z", *[f"f_dc_{c}" for c in range(3)], "opacity",
                *[f"scale_{i}" for i in range(dims)], *[f"rot_{i}" for i in range(4)],
                *[f"f_rest_{i}" for i in range(45)]]
        lines = ["ply", "format ascii 1.0", "comment units m", "element vertex 12",
                 *["property double " + k for k in keys], "end_header"]
        for j in range(12):
            a, b = .15 + (j % 4) * .22, -.48 + (j % 5) * .23
            quat = [math.cos(a)*math.cos(b), -math.sin(a)*math.sin(b),
                    math.sin(a)*math.cos(b), math.cos(a)*math.sin(b)]
            coeff = [(.36 if i % 15 < 3 else .065)*math.sin(.64*j+.91*i+.2) for i in range(45)]
            line = [((j % 4)-1.5)*.24, ((j//4)-1)*.28, .09*math.sin(2*j),
                    *[(1.05 if j % 3 == c else -.85) for c in range(3)],
                    .7 + .13*(j % 5), *np.log([.24+(.03*(j%2)), .080, .16][:dims]), *quat, *coeff]
            lines.append(" ".join(f"{float(v):.16g}" for v in line))
        (out / ("2dgs.ply" if surfel else "3dgs.ply")).write_text("\n".join(lines)+"\n", encoding="ascii")


def ply(path):
    b = path.read_bytes()
    end = b.index(b"end_header") + len(b"end_header")
    off = b.index(b"\n", end)+1
    rows = b[:off].decode("ascii").splitlines()
    n = int(next(x for x in rows if x.startswith("element vertex ")).split()[-1])
    props = [x.split()[1:] for x in rows if x.startswith("property ")]
    if "format ascii 1.0" in rows:
        m = np.loadtxt(b[off:].decode().splitlines(), ndmin=2)
        p = {k: m[:, i] for i, (_, k) in enumerate(props)}
    else:
        assert "format binary_little_endian 1.0" in rows
        typ = {"float":"<f4", "float32":"<f4", "double":"<f8", "float64":"<f8"}
        a = np.frombuffer(b[off:], dtype=[(k,typ[t]) for t,k in props], count=n)
        p = {k: a[k].astype(float) for _, k in props}
    def cols(names): return np.stack([p[x] for x in names], axis=1)
    rest = cols([f"f_rest_{i}" for i in range(45)]).reshape(n,3,15).transpose(0,2,1)
    return (cols("xyz"), cols(["rot_1","rot_2","rot_3","rot_0"]),
            np.exp(cols([f"scale_{i}" for i in range(3 if "scale_2" in p else 2)])),
            1/(1+np.exp(-p["opacity"])), np.concatenate((cols([f"f_dc_{c}" for c in range(3)])[:,None],rest),axis=1))


def glb(path, surfel, baseline):
    b = path.read_bytes()
    magic,v,total,j,ct = struct.unpack_from("<5I",b)
    assert (magic,v,total,ct)==(0x46546c67,2,len(b),0x4e4f534a)
    root = json.loads(b[20:20+j]); size,t = struct.unpack_from("<II",b,20+j)
    assert t==0x004e4942 and size==len(b)-28-j
    node=root["nodes"][0]; prim=root["meshes"][node["mesh"]]["primitives"][0]
    attrs=prim["attributes"]
    if baseline:
        assert prim["mode"]==0 and "POSITION" in attrs and "COLOR_0" in attrs
        assert K not in prim.get("extensions",{}) and root["extras"]["gswGaussianCentersOnly"] is True
        return None
    assert prim["mode"]==0 and set(root["extensionsRequired"])==({K,S} if surfel else {K})
    k=prim["extensions"][K]
    assert k["kernel"]==("surfel" if surfel else "ellipse") and k["colorSpace"]=="srgb_rec709_display"
    assert k.get("projection","perspective")==("rayPlane" if surfel else "perspective")
    assert (S in k.get("extensions",{}))==surfel
    assert not set(node).intersection({"matrix","scale","rotation","children"})  # profile bakes basis once
    def values(key, dims):
        a=root["accessors"][attrs[key]]; w=root["bufferViews"][a["bufferView"]]
        assert a["componentType"]==5126 and a["type"]==("SCALAR" if dims==1 else f"VEC{dims}") and a["count"]==11
        base=w.get("byteOffset",0)+a.get("byteOffset",0); stride=w.get("byteStride",4*dims)
        assert w["buffer"]==0 and base+10*stride+4*dims<=size
        return np.ndarray((11,dims),"<f4",b,28+j+base,(stride,4)).astype(float)
    pos=values("POSITION",3)+np.array(node["translation"])
    rot=values(K+":ROTATION",4); assert np.max(np.abs(np.linalg.norm(rot,axis=1)-1))<2e-6
    scale=values(S+":TANGENT_SCALE",2) if surfel else values(K+":SCALE",3)
    op=values(K+":OPACITY",1)[:,0]; assert np.all((op>0)&(op<1)) and np.all(scale>0)
    sh=np.stack([values(f"{K}:SH_DEGREE_{l}_COEF_{m}",3) for l in range(4) for m in range(2*l+1)],axis=1)
    return pos,rot,scale,op,sh


def axes(q):
    x,y,z,w = q/np.linalg.norm(q)
    return np.array([[1-2*(y*y+z*z),2*(x*y-w*z),2*(x*z+w*y)],
                     [2*(x*y+w*z),1-2*(x*x+z*z),2*(y*z-w*x)],
                     [2*(x*z-w*y),2*(y*z+w*x),1-2*(x*x+y*y)]])


def basis(d):
    # Explicit real SH polynomial oracle, coefficient order m=-l..l.
    x,y,z=d
    return np.array([.2820947918,-.4886025119*y,.4886025119*z,-.4886025119*x,
        1.0925484306*x*y,-1.0925484306*y*z,.3153915653*(3*z*z-1),-1.0925484306*x*z,
        .5462742153*(x*x-y*y),-.5900435899*y*(3*x*x-y*y),2.8906114426*x*y*z,
        -.4570457995*y*(5*z*z-1),.3731763326*z*(5*z*z-3),-.4570457995*x*(5*z*z-1),
        1.4453057213*z*(x*x-y*y),-.5900435899*x*(x*x-3*y*y)])


def norm(x): return x/np.linalg.norm(x)


def render(model, eye, up, mode="normal"):
    pos,quat,scale,opacity,sh=model
    forward=norm(-eye); right=norm(np.cross(forward,up)); down=np.cross(forward,right)
    V=np.array([right,down,forward]); y,x=np.mgrid[:N,:N]+.5
    pix=np.stack([x-N/2,y-N/2],axis=-1)
    rays=np.dstack((pix/F,np.ones((N,N))))@V
    img=np.zeros((N,N,3))
    for i in np.argsort(np.linalg.norm(pos-eye,axis=1))[::-1]:
        c=pos[i]-eye; cam=V@c; assert cam[2]>0
        uv=pix-(F*cam[:2]/cam[2]); R=axes(quat[i]); s=scale[i]
        if mode=="centres":
            rho=np.where((uv*uv).sum(axis=-1)<1.4,0.,100.)
        elif len(s)==2 and mode!="thin-volume":
            normal=R[:,2]; den=rays@normal
            t=np.divide(c@normal,den,out=np.zeros_like(den),where=np.abs(den)>1e-10)
            local=(rays*t[:,:,None]-c)@R[:,:2]/s
            rho=np.where(t>0,(local*local).sum(axis=-1),100.)
        else:
            widths=np.array([*s,.0001]) if len(s)==2 else s
            J=F/cam[2]*np.array([[1.,0.,-cam[0]/cam[2]],[0.,1.,-cam[1]/cam[2]]])
            A=J@V@R@np.diag(widths); cov=A@A.T+np.eye(2)*.0001
            rho=np.einsum("...i,ij,...j->...",uv,np.linalg.inv(cov),uv)
        B=basis(norm(c))
        if mode=="dc-only": B[1:]=0
        col=np.maximum(.5+B@sh[i],0); alpha=np.where(rho<=9,opacity[i]*np.exp(-.5*np.minimum(rho,100)),0)
        img=col*alpha[:,:,None]+img*(1-alpha[:,:,None])
    return np.clip(img,0,1)


def image(path,img): Image.fromarray(np.rint(np.clip(img,0,1)*255).astype("uint8")).save(path)
def rmse(a,b): return float(np.sqrt(np.mean((a-b)**2)))


def verify(kind):
    surfel=kind=="2dgs"; baseline=os.environ.get("BASELINE")=="1"
    src=tuple(v[:11] for v in ply(out/(kind+".ply")))
    path=out/(kind+".glb"); target=glb(path,surfel,baseline)
    metrics={}; up=np.array([0.,1.,0.])
    reopened=None if baseline else ply(out/(kind+"-reopened.ply"))
    for name,eye in [("front",[0.,0.,2.3]),("oblique",[1.75,.3,1.15]),("reverse",[-1.05,.25,-2.05])]:
        eye=np.array(eye); ref=render(src,eye,up); points=render(src,eye,up,"centres")
        actual=points if baseline else render(target,M@eye,M@up)
        row={"export_rmse":rmse(ref,actual),"max_error":float(np.max(np.abs(ref-actual))),
             "points_rmse":rmse(ref,points),"dc_only_rmse":rmse(ref,render(src,eye,up,"dc-only"))}
        panels=[ref,actual,points]
        if surfel:
            thin=render(src,eye,up,"thin-volume");row["thin_volume_rmse"]=rmse(ref,thin);panels.append(thin)
        if reopened is not None:
            back=render(reopened,eye,up);row["reopen_rmse"]=rmse(ref,back);panels.append(back)
        image(out/f"{kind}-{name}.png",np.hstack(panels));metrics[name]=row
    report={"kind":kind,"baseline":baseline,"sha256":hashlib.sha256(path.read_bytes()).hexdigest(),"views":metrics}
    # Retain even a failed result; thresholds deliberately apply to masked-out/retained source mix.
    (out/(kind+"-metrics.json")).write_text(json.dumps(report,indent=2),encoding="utf8")
    print(json.dumps(report))
    assert min(v["points_rmse"] for v in metrics.values())>.035
    assert max(v["dc_only_rmse"] for v in metrics.values())>.007
    if surfel: assert metrics["oblique"]["thin_volume_rmse"]>.001
    if baseline: assert min(v["export_rmse"] for v in metrics.values())>.035
    else:
        assert max(v["export_rmse"] for v in metrics.values())<.001
        assert max(v["reopen_rmse"] for v in metrics.values())<.001


if __name__=="__main__":
    if sys.argv[1]=="fixtures": fixtures()
    else: verify(sys.argv[1])
