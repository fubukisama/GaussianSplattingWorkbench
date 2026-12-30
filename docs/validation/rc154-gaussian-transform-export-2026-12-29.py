"""Run RC154 on new synthetic PLYs only. Independent binary64 oracle, stdlib."""
from hashlib import sha256
from itertools import product
import json
from math import exp, factorial, fsum, hypot, isfinite, log, pi, sqrt
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

if not __debug__:
    raise RuntimeError("Run with assertions enabled")
PROBE = Path(sys.argv[1]).resolve(strict=True)
MODES = ("similarity", "mirror", "stretch", "masked")
CENTERS = [(-3.25,5.5,2.75), (1.75,-2.125,1.875), (13.125,3.5,-6.), (2.625,-1.875,8.5)]
RADII = [(.03125,.19,.07), (1.125,.25,2.37), (.075,.5,.015), (.6,1.21,.13)]
WXYZ = [(1,-2,4,3), (3,2,-1,1), (-4,3,-2,1), (1,7,2,-5)]
BANDS = 4
REST = (BANDS+1)**2-1
PIVOT = tuple((min(v)+max(v))/2 for v in zip(*CENTERS))
T = (.75,-5.25,3.5)
# Rodrigues with axis (1,1,0)/sqrt(2), cos(theta)=-7/9, sin(theta)=4*sqrt(2)/9.
R = [[a/9 for a in row] for row in ((1,8,4),(8,1,-4),(-4,4,-7))]


def unit(v):
    n = hypot(*v)
    return tuple(x/n for x in v)


def create(path, dims, mode, storage):
    rest = 0 if mode == "stretch" else REST
    names = [*'xyz', *(f"f_dc_{i}" for i in range(3)), "opacity",
             *(f"scale_{i}" for i in range(dims)), *(f"rot_{i}" for i in range(4)),
             *(f"f_rest_{i}" for i in range(3*rest))]
    order, endian, code = ("<","little","f") if storage == "float" else (">","big","d")
    fields = [f"property {'double' if k < 3 else storage} {name}" for k,name in enumerate(names)]
    header = ["ply",f"format binary_{endian}_endian 1.0","comment unit cm",
              "element vertex 4",*fields,"end_header",""]
    row = struct.Struct(order+"3d"+code*(len(names)-3))
    raw = bytearray("\n".join(header).encode("ascii"))
    for i,xyz in enumerate(CENTERS):
        coeff = [(((i+2)*17+19*k+7*(k//rest)) % 47-23)/128 for k in range(3*rest)]
        if mode == "masked":
            coeff = [0.]*(3*rest)
            if i == 2:
                coeff[-1] = -.375
        raw += row.pack(*xyz,.125*(i+1),-.04*(i+1),.21,(-3.75,.5,1.25,-.0)[i],
                        *map(log,RADII[i][:dims]),*unit(WXYZ[i]),*coeff)
    with path.open("xb") as stream:
        stream.write(raw)
    return row,fields


def read(path, layout, expected_fields):
    header, raw = path.read_bytes().split(b"end_header\n",1)
    lines = header.decode("ascii").splitlines()
    assert lines[1] == ("format binary_little_endian 1.0" if layout.format[0]=="<"
                        else "format binary_big_endian 1.0")
    assert [s for s in lines if s.startswith("property ")] == expected_fields
    n, = [int(s.split()[2]) for s in lines if s.startswith("element vertex ")]
    assert len(raw) == n*layout.size
    return list(layout.iter_unpack(raw)), raw


def invoke(d, dims, mode):
    proc = subprocess.run([PROBE,d,str(dims),mode], capture_output=True, timeout=30,
                          env=dict(os.environ,GSW_UNTITLED_ROOT=str(d/"sandbox")))
    if proc.returncode:
        raise RuntimeError((dims,mode,proc.returncode,proc.stderr.decode(errors="replace")[-500:]))
    return json.loads(proc.stdout)


def add(*a):
    return tuple(map(sum,zip(*a)))


def diff(a,b):
    return tuple(x-y for x,y in zip(a,b))


def dot(a,b):
    return fsum(x*y for x,y in zip(a,b))


def cross(a,b):
    return tuple(a[i-2]*b[i-1]-a[i-1]*b[i-2] for i in range(3))


def mv(a,x):
    return tuple(dot(row,x) for row in a)


def tr(a):
    return list(zip(*a))


def mm(a,b):
    return [mv(tr(b),row) for row in a]


def flat(a):
    return [x for row in a for x in row]


def distance(a,b):
    assert len(a) == len(b) and all(isfinite(x) for x in (*a,*b))
    return max(map(abs,diff(a,b)))


def qmul(p,q):
    s,u,t,v = p[0],p[1:],q[0],q[1:]
    return (s*t-dot(u,v),*add([s*x for x in v],[t*x for x in u],cross(u,v)))


def frame(q):
    # Rotate unit axes by Hamilton products. q and -q describe the same frame.
    q = unit(q)
    adjoint = (q[0],-q[1],-q[2],-q[3])
    return [qmul(qmul(q,(0,*axis)),adjoint)[1:] for axis in ((1,0,0),(0,1,0),(0,0,1))]


def gaussian(row,dims):
    log_scale = row[7:7+dims]
    quat = row[7+dims:11+dims]
    axes = frame(quat)
    # Exactly two tangent vectors for 2DGS. Never add thickness.
    covariance = [[fsum(exp(2*s)*e[i]*e[j] for s,e in zip(log_scale,axes))
                   for j in range(3)] for i in range(3)]
    return axes, covariance, log_scale, quat, row[11+dims:]


# Closed Legendre polynomials, ascending powers of z. Use Cartesian complex
# powers for the real basis; no quadrature or change-of-basis code from GSW.
POLY = [(),(0,1),(-.5,0,1.5),(0,-1.5,0,2.5),(3/8,0,-30/8,0,35/8)]


def basis(direction):
    x,y,z = unit(direction)
    result = []
    for l in range(1,BANDS+1):
        band = []
        for m in range(-l,l+1):
            a = abs(m)
            derivative = fsum(term*factorial(p)/factorial(p-a)*z**(p-a)
                              for p,term in enumerate(POLY[l]) if p>=a)
            xy = complex(x,y)**a
            n = sqrt((2*l+1)*(2 if a else 1)*factorial(l-a)/(4*pi*factorial(l+a)))
            band.append(n*(-1)**a*derivative*(xy.imag if m<0 else xy.real))
        result.append(band)
    return result


def full_rank(matrix):
    # Confirm the finite direction set observes every coefficient in each band.
    a = [list(row) for row in matrix]
    for i in range(len(a[0])):
        j = max(range(i,len(a)),key=lambda r:abs(a[r][i]))
        assert abs(a[j][i]) > 1e-7
        a[i],a[j] = a[j],a[i]
        for k in range(i+1,len(a)):
            ratio = a[k][i]/a[i][i]
            a[k] = [x-ratio*y for x,y in zip(a[k],a[i])]


DIRECTIONS = [v for v in product((-1,0,1),repeat=3) if any(v)]
DIRECTIONS += [(a,b,c) for a,b,c in product((1,-2,4),(-2,3),(5,-1))]
SOURCE = [basis(v) for v in DIRECTIONS]
for band in zip(*SOURCE):
    full_rank(band)
assert distance(basis((0,1,0))[0],(-sqrt(3/(4*pi)),0,0)) < 1e-15


def check_case(d, dims, mode, storage):
    src, dst = d/"input.ply", d/"placed.ply"
    layout, fields = create(src,dims,mode,storage)
    original = src.read_bytes()
    observed = invoke(d,dims,mode)
    assert all((d/f).read_bytes()==original for f in ("input.ply","original.ply","existing.ply"))
    data, raw = read(src,layout,fields)
    baked, body = read(dst,layout,fields)
    assert len(data) == 4 and tuple(observed["pivot"]) == PIVOT
    assert distance(flat(tr(frame(observed["rotation"]))),flat(R)) < 1e-14
    # Compare the output of the project's full-record visitor with an independent binary reader.
    for name,rows in (("original",data),("output",baked)):
        assert all(all(map(isfinite,r)) for r in rows)
        assert list(map(list,rows)) == observed[name]
    ids = [0,1,3] if mode == "masked" else list(range(4))
    assert len(baked) == len(ids)
    scale = {"similarity":(1.75,)*3,"mirror":(-1.75,1.75,1.75)}.get(mode,(1.5,.75,2.25))
    A = [[x*s for x,s in zip(row,scale)] for row in R]
    conformal = mode in ("similarity","mirror")
    checks = {}
    channel_checks = 0
    if conformal:
        dest = [basis(mv(A,v)) for v in DIRECTIONS]
        for band in zip(*dest):
            full_rank(band)

    def measure(key,value,tolerance=None):
        if tolerance is None:
            tolerance = 8e-7 if storage=="float" else 3e-13
        assert isfinite(value) and value<tolerance, (dims,storage,mode,key,value,tolerance)
        checks[key] = max(checks.get(key,0.),value)

    for k,(idx,out) in enumerate(zip(ids,baked)):
        prior = data[idx]
        assert prior[:3] == CENTERS[idx]
        # Original DC and opacity bytes including negative zero and out-of-[0,1] logits.
        left,right,n = idx*layout.size+24,k*layout.size+24,(16 if storage=="float" else 32)
        assert raw[left:left+n] == body[right:right+n]
        center = add(PIVOT,T,mv(A,diff(prior[:3],PIVOT)))
        measure("xyz_cm", distance(out[:3],center), 2e-12)
        old_axes,cov,logs,_,coeff = gaussian(prior,dims)
        axes,result,new_logs,q,new_coeff = gaussian(out,dims)
        measure("quaternion_norm_error", abs(hypot(*q)-1))
        expected = mm(mm(A,cov),tr(A))
        delta = distance(flat(result),flat(expected))
        measure("covariance_scaled_max",delta/max(map(abs,flat(expected))))
        measure("covariance_cm2",delta,2e-5 if storage=="float" else 5e-12)
        if dims==2:
            normal = unit(cross(mv(A,old_axes[0]),mv(A,old_axes[1])))
            measure("oriented_normal",distance(axes[2],normal))
            measure("normal_residual_cm2",hypot(*mv(result,normal)),2e-5 if storage=="float" else 5e-12)
        if not conformal:
            assert all(v==0 for v in coeff) and coeff==new_coeff
            if mode=="masked":
                assert len(coeff)==72 and sum(v!=0 for v in data[2][-72:])==1
            else:
                assert len(coeff)==0
            continue
        measure("log_radii",distance(new_logs,[v+log(1.75) for v in logs]))
        # Proper similarities keep the ordered principal frame. The reflected
        # 3D basis can have one column negated without changing covariance.
        for j in range(dims):
            target = unit(mv(A,old_axes[j]))
            err = distance(axes[j],target)
            if mode=="mirror" and dims==3:
                err = min(err,distance(axes[j],[-x for x in target]))
            measure("principal_axis",err)
        assert len(coeff)==len(new_coeff)==3*REST
        for channel in range(3):
            for l in range(1,BANDS+1):
                start = channel*REST+l*l-1
                block = slice(start,start+2*l+1)
                a,b = coeff[block],new_coeff[block]
                assert hypot(*a)>0
                measure("sh_band_norm",abs(hypot(*a)-hypot(*b)))
                for src_basis,dst_basis in zip(SOURCE,dest):
                    # f_out(normalize(A d)) == f_in(d), by band and by channel.
                    measure(f"sh_l{l}",abs(dot(a,src_basis[l-1])-dot(b,dst_basis[l-1])),
                            2e-7 if storage=="float" else 3e-13)
                    channel_checks += 1
    return dict(axes=dims,storage=storage,mode=mode,rows=len(baked),
                sh_band_channel_pairs=channel_checks,max_error=checks,
                input_sha256=sha256(original).hexdigest(),output_sha256=sha256(dst.read_bytes()).hexdigest())


def main():
    cases = []
    for dims,storage,mode in product((2,3),("float","double"),MODES):
        with tempfile.TemporaryDirectory(prefix="rc154-") as td:
            cases.append(check_case(Path(td),dims,mode,storage))
    print(json.dumps(dict(passed=len(cases),rows=sum(c["rows"] for c in cases),
                          directions=len(DIRECTIONS),
                          sh_band_channel_pairs=sum(c["sh_band_channel_pairs"] for c in cases),
                          cases=cases),indent=2,allow_nan=False))


if __name__=="__main__":
    main()
