"""Read-only, bounded diagnostics; neither an admission policy nor an accuracy certificate."""
from array import array
from collections import Counter, defaultdict
import hashlib
import io
import math
import struct

import numpy as np
from PIL import Image

# The ordinary preview skips all these allocations. Never compute a photo
# statistic from a display subsample or silently truncate its observations.
MAX_OBSERVATIONS = 5_000_000
MAX_TARGETS = 1_500_000
MAX_IMAGE_BYTES = 128 * 1024 * 1024
MAX_PIXELS = 80_000_000
OBS = np.dtype([("xy", "<f8", 2), ("id", "<i8")])


def sharpness(path, snapshot):
    """Contrast-normalized detail in the best focused textured tiles, not a probability."""
    if snapshot["size"] > MAX_IMAGE_BYTES:
        return None, "image_budget"
    try:
        with path.open("rb") as stream:
            raw = stream.read(snapshot["size"] + 1)
        if hashlib.sha256(raw).hexdigest() != snapshot["sha256"]:
            return None, "source_changed"
        with Image.open(io.BytesIO(raw)) as image:
            if image.width * image.height > MAX_PIXELS:
                return None, "image_budget"
            if min(image.size) < 16:
                return None, "too_small"
            image.thumbnail((1536, 1536), Image.Resampling.LANCZOS)
            luma = np.asarray(image.convert("L"), dtype=np.float32)
    except (OSError, ValueError, Image.DecompressionBombError, SyntaxError):
        return None, "decode_failed"
    core = luma[1:-1, 1:-1]
    lap = 4*core - luma[2:, 1:-1] - luma[:-2, 1:-1] - luma[1:-1, 2:] - luma[1:-1, :-2]
    side = min(64, max(8, min(core.shape)//3))
    def tiles(a):
        h, w = a.shape
        return a[:h//side*side, :w//side*side].reshape(h//side, side, w//side, side)
    contrast = tiles(core).var(axis=(1, 3))
    texture = contrast >= 36
    if not texture.any():
        return None, "low_texture"
    detail = tiles(lap).var(axis=(1, 3))[texture] / contrast[texture]
    score = float(np.percentile(detail, 90))
    return round(100*score/(score + .08), 2), "measured"


def project(camera, xyz):
    """Project in the recorded COLMAP pixel frame, without altering calibration."""
    pose, (model, width, height, k) = camera
    if model in ("SIMPLE_PINHOLE", "SIMPLE_RADIAL", "RADIAL"):
        fx, cx, cy = k[:3]
        fy = fx
        k1 = k[3] if len(k) >= 4 else 0.
        k2 = k[4] if len(k) >= 5 else 0.
        p1 = p2 = 0.
    elif model in ("PINHOLE", "OPENCV"):
        fx, fy, cx, cy = k[:4]
        k1, k2, p1, p2 = k[4:] if model == "OPENCV" else (0., 0., 0., 0.)
    else:
        return None
    if min(fx, fy) <= 0:
        return None
    with np.errstate(over="ignore", invalid="ignore", divide="ignore"):
        local = (xyz - pose[:3, 3]) @ pose[:3, :3]
        z = local[:, 2]
        x, y = local[:, 0]/z, local[:, 1]/z
        r2 = x*x+y*y
        radial = 1 + r2*(k1 + r2*k2)
        u = fx*(x*radial + 2*p1*x*y + p2*(r2 + 2*x*x)) + cx
        v = fy*(y*radial + 2*p2*x*y + p1*(r2 + 2*y*y)) + cy
    return np.column_stack((u, v)), z, width, height


class Measurements:
    def __init__(self, inspection):
        self.inspection = inspection
        self.obs = {}
        self.cameras = {}
        self.links = defaultdict(lambda: array("I"))
        self.rejected = Counter()
        self.ids = set()
        self.xyz = array("d")
        self.count = self.track_count = 0
        self.issue = None

    def reserve(self, count):
        self.count += count
        if self.count > MAX_OBSERVATIONS:
            self.issue = "observation_budget"
        return not self.issue

    def observe(self, image, raw):
        self.obs[image] = np.frombuffer(raw, OBS)

    def observe_text(self, image, line):
        if self.issue:
            return
        if len(line) > 16*1024*1024:
            self.issue = "observation_budget"
            return
        fields = line.split()
        if not self.reserve(len(fields)//3):
            return
        try:
            payload = np.empty(len(fields)//3, dtype=OBS)
            payload["xy"] = np.asarray(fields, dtype=object).reshape(-1, 3)[:, :2]
            payload["id"] = fields[2::3]  # do not round-trip identifiers through float
            self.obs[image] = payload
        except (ValueError, OverflowError):
            self.issue = "invalid_observations"

    def accepts_point(self, length):
        self.track_count += length
        if length < 0 or length > 20000 or self.track_count > MAX_OBSERVATIONS or len(self.ids) >= MAX_TARGETS:
            self.issue = "observation_budget"
        return not self.issue

    def track_text(self, fields, xyz):
        try:
            if len(fields) < 8 or len(fields) % 2:
                raise ValueError
            self.track(int(fields[0]), xyz, ((int(fields[i]), int(fields[i+1])) for i in range(8,len(fields),2)))
        except (ValueError, OverflowError):
            self.issue = "invalid_observations"

    def track(self, point, xyz, links):
        if point in self.ids or point < 0 or len(xyz) != 3 or not all(map(math.isfinite, xyz)):
            self.issue = "invalid_observations"
            return
        self.ids.add(point)
        seen = set()
        at = len(self.xyz)//3
        self.xyz.extend(xyz)
        for image, idx in links:
            if (image in seen or image not in self.obs or idx < 0 or idx >= len(self.obs[image])
                    or int(self.obs[image]["id"][idx]) != point):
                if image in self.obs:
                    self.rejected[image] += 1
                continue
            seen.add(image)
            self.links[image].extend((at, idx))

    def calibrate(self, image, pose, camera):
        self.cameras[image] = (np.asarray(pose, dtype=np.float64), camera)

    def measure(self, rows, diagnostics):
        xyz = np.frombuffer(self.xyz, np.float64).reshape(-1,3)
        support = np.zeros(len(xyz), dtype=np.uint16)
        samples = {}
        for image, row in rows.items():
            self.inspection.check()
            pairs = np.frombuffer(self.links[image], np.uint32).reshape(-1, 2)
            indices = pairs[:, 0]
            coords = self.obs[image]["xy"][pairs[:, 1]]
            projection = project(self.cameras[image], xyz[indices])
            q = row["quality"]
            if projection is None:
                q["errorStatus"] = "unsupported_projection"
                continue
            uv, z, w, h = projection
            delta = np.hypot(uv[:, 0] - coords[:, 0], uv[:, 1] - coords[:, 1])
            ok = ((z > 0) & np.isfinite(z) & np.isfinite(delta) & (delta < 1.e12)
                  & (coords >= 0).all(axis=1) & (coords < (w,h)).all(axis=1))
            indices = indices[ok]
            # No duplicate view per track. A landmark must survive verification
            # from at least two independent image records before it contributes.
            support[indices] += 1
            samples[image] = (indices, delta[ok])
            q["rejected"] = int(self.rejected[image] + len(ok) - ok.sum())
        for image,(indices,delta) in samples.items():
            usable = support[indices] >= 2
            residuals = delta[usable]
            row = rows[image]
            q = row["quality"]
            q["rejected"] += int(len(usable)-usable.sum())
            if not len(residuals):
                q["errorStatus"] = "no_tracks"
                continue
            q.update(matches=len(residuals), p95=float(np.percentile(residuals, 95)), errorStatus="measured")
            row["perImageError"] = float(math.sqrt(np.mean(residuals**2)))
        usable = support >= 2
        if usable.any():
            diagnostics["coverage"] = coverage(xyz[usable], support[usable], "tie_points")

    def attach(self, report):
        from native.backend.reconstruction_review import safe_path
        rows = {}
        for row in report["rows"]:
            self.inspection.check()
            focus, state = None, "missing_image"
            name = row.get("imagePath")
            if name and self.inspection.files.get(name, {}).get("sha256"):
                focus, state = sharpness(safe_path(self.inspection.root,name), self.inspection.files[name])
                if state == "source_changed":
                    raise ValueError(state)
            row["quality"] = dict(sharpness=focus, sharpnessStatus=state, matches=None, p95=None,
                                  rejected=0, errorStatus=self.issue or "no_tracks")
            if row.get("registered") is True and row.get("imageId"):
                rows[int(row["imageId"])] = row
        report["diagnostics"] = dict(schema="gsw.reconstruction_diagnostics/1",
                                     method="observed_reprojection_rms_px", issue=self.issue)
        if rows and not self.issue:
            self.measure(rows, report["diagnostics"])
        measured = sum(row["perImageError"] is not None for row in rows.values())
        report["perImageErrorStatus"] = ("unavailable" if not measured else
                                         "measured" if measured == len(rows) else "partial")


def coverage(xyz, counts, kind):
    """Count first, then decimate for display, retaining weak regions."""
    weak = counts < 3
    histogram = np.bincount(np.minimum(counts, 5), minlength=6)
    low = np.flatnonzero(weak)
    overview = []
    # Avoid framing individual dots in small surveys. The grid adapts to
    # sample count, never to an assumed metre scale.
    divisions = min(8, max(2, round((len(xyz)/12.)**(1./3.))))
    if len(low):
        lo, hi = xyz.min(axis=0), xyz.max(axis=0)
        cells = np.clip(((xyz[low]-lo) * divisions /
                         np.maximum(hi-lo, 1e-15)).astype(int), 0, divisions-1)
        keys = cells @ [64, 8, 1]
        freq = np.bincount(keys, minlength=512)
        for k in np.argsort(-freq, kind="stable")[:8]:
            if not freq[k]:
                break
            chosen = low[keys == k]
            cloud = xyz[chosen]
            center = (cloud.min(axis=0)+cloud.max(axis=0)) * .5
            radius = float(np.linalg.norm(cloud-center, axis=1).max())
            overview.append(dict(center=center.tolist(), radius=radius, count=len(chosen),
                                 minimum=int(counts[chosen].min())))
    if len(counts) > 12000:
        n = min(len(low), max(3000, int(12000 * len(low)/len(counts))))
        strong = np.flatnonzero(~weak)
        n = max(n, 12000-len(strong))
        def take(indices, limit):
            return indices[np.arange(limit)*len(indices)//max(1,limit)]
        ids = np.sort(np.concatenate((take(low,n),take(strong,12000-n))))
    else:
        ids = np.arange(len(counts))
    return dict(kind=kind, total=len(counts), weak=len(low), weakBelow=3, gridDivisions=divisions, histogram=histogram.tolist(),
                samples=[xyz[i].tolist()+[int(counts[i])] for i in ids], regions=overview)


def _centers(path):
    """Only bounded, scalar Gaussian vertex data; no mesh, list, or arbitrary side files."""
    from plyfile import PlyData
    with path.open("rb") as stream:
        header = stream.read(65536).partition(b"end_header")
    if not header[1]:
        raise ValueError("invalid_gaussian")
    fields = [line.split() for line in header[0].decode("ascii").splitlines() if line.strip()]
    elements = [v for v in fields if v[0] == "element"]
    if (len(elements) != 1 or len(elements[0]) != 3 or elements[0][1] != "vertex" or
            not 0 < int(elements[0][2]) <= 10000000 or
            any(v[0] == "property" and (len(v) != 3 or v[1] not in ("float","float32")) for v in fields)):
        raise ValueError("invalid_gaussian")
    props = [v[2] for v in fields if v[0] == "property"]
    dim = 3 if "scale_2" in props else 2
    required = {"x","y","z","opacity","scale_0","scale_1","rot_0","rot_1","rot_2","rot_3",
                "f_dc_0","f_dc_1","f_dc_2"}
    if not required.issubset(props) or len(props)>128 or int(elements[0][2])*len(props)*4>900*1024*1024:
        raise ValueError("invalid_gaussian")
    data = PlyData.read(str(path), mmap="r")["vertex"].data
    sample = data[::max(1, math.ceil(len(data)/120000))]
    xyz = np.column_stack([sample[k] for k in ("x","y","z")]).astype(np.float64)
    # Native splat opacity is stored as a logit. Barely visible floaters
    # must not hide an otherwise visible point in the z-buffer.
    valid = np.isfinite(xyz).all(axis=1) & np.isfinite(sample["opacity"]) & (sample["opacity"] >= math.log(.05/.95))
    if not valid.any():
        raise ValueError("empty_gaussian")
    return xyz[valid], str(dim)+"dgs", len(data), len(sample)


def _visible(xyz, rows, inspection):
    """Conservative, bounded depth-bin estimate, not an opacity render."""
    counts = np.zeros(len(xyz), dtype=np.uint16)
    if len(rows)*len(xyz) > 100_000_000:
        raise ValueError("visibility_budget")
    for row in rows:
        inspection.check()
        pose = row["pose"]
        k = pose["K"]
        offset = .5 if pose.get("pixel_coordinates") == "opencv_integer" else 0.
        params = (k[0][0], k[1][1], k[0][2]+offset, k[1][2]+offset)
        camera = np.asarray(pose["c2w_opencv"],float), ("PINHOLE",pose["width"],pose["height"],params)
        uv, z, w, h = project(camera, xyz)
        if k[0][1]:
            uv[:,0] += k[0][1]*(uv[:,1]-params[3])/params[1]
        ok = np.flatnonzero((z > 0) & np.isfinite(z) & (uv >= 0).all(axis=1) & (uv < (w,h)).all(axis=1))
        step = max(1, math.ceil(max(w, h)/512))
        cells = (uv[ok]/step).astype(int)
        index = cells[:, 1]*512 + cells[:, 0]
        depth = np.full(512*512, np.inf)
        np.minimum.at(depth, index, z[ok])
        counts[ok[z[ok] <= depth[index]*1.01]] += 1
    return counts

def review_surface(report, inspection, iteration, contract, camera_dataset):
    from native.backend.reconstruction_review import safe_path
    if not 0 < iteration < 2**31:
        raise ValueError("invalid_iteration")
    diagnostics = report.get("diagnostics")
    def status(value):
        if diagnostics is not None:
            diagnostics["surfaceStatus"] = value

    root = inspection.root
    folder = "point_cloud/iteration_{}/".format(iteration)
    path = safe_path(root, folder+"point_cloud.ply")
    if not path.is_file() or path.stat().st_size > 900*1024*1024:
        status("model_unavailable")
        return
    # Capture the same provenance during both an inspection and a later
    # identity-only navigation check. Never switch to a newer iteration.
    inspection.capture(path, 900*1024*1024)
    marker = inspection.json(root/"training_backend.json")
    sidecar = inspection.json(root/(folder+"point_cloud.camera-scale.json"))
    if contract:
        for name in (".gsw/camera-input/training-camera-dataset.json",
                     ".gsw-camera-input/training-camera-dataset.json"):
            inspection.capture(root/name, 16*1024*1024)
    if diagnostics is None:
        return
    if (report["selectedGroup"] != report.get("actualTrainingGroup") or
            not report["trainingStatus"].startswith("verified") or bool(sidecar) != bool(contract)):
        status("unverified_frame")
        return
    rows = [r for r in report["rows"] if r.get("training") and r.get("pose")]
    if len(rows) != report["trainingCount"] or not rows:
        status("missing_cameras")
        return
    try:
        xyz, backend, total, sampled = _centers(path)
        if marker is not None and (not isinstance(marker, dict) or marker.get("backend") != backend):
            status("unverified_frame")
            return
        if contract:
            from native.backend.gs_geometry import inspect_geometry_source, geometry_coordinates
            bound = inspect_geometry_source(root, iteration, camera_dataset, cancelled=inspection.cancelled)
            if (bound["model_sha256"] != inspection.files[folder+"point_cloud.ply"]["sha256"]
                    or bound["backend"] != backend):
                status("unverified_frame")
                return
            transform = geometry_coordinates(contract)["transform"]
            xyz = transform["s"] * (xyz @ np.asarray(transform["R"]).T) + transform["t"]
        counts = _visible(xyz,rows,inspection)
        diagnostics["surface"] = dict(coverage(xyz,counts,"visible_centers"), iteration=iteration,
                                      backend=backend, inputCount=total, sampled=sampled, views=len(rows),
                                      opacityMinimum=.05, depthTolerance=.01, gridLength=512)
        status("estimated")
    except InterruptedError:
        raise
    except (ValueError, IndexError, KeyError, TypeError, ArithmeticError, OSError, ImportError) as exc:
        status("visibility_budget" if str(exc) == "visibility_budget" else "model_unavailable")


def advise(report):
    """An explanation, never a new admission gate. No synthetic accuracy scores."""
    d = report["diagnostics"]
    group = next((g for g in report["groups"] if g["id"] == report.get("selectedGroup")), {})
    rows = report["rows"]
    def median(field):
        values = [r["quality"][field] for r in rows if r["quality"][field] is not None]
        return float(np.median(values)) if len(values) >= 3 else None

    focus = median("sharpness")
    links = median("matches")
    thresholds = dict(rmsPx=2., p95Px=4., weakViewsBelow=3,
                      focusBelow=round(max(35., (focus or 0.)*.85), 2),
                      matchesBelow=max(16, int((links or 0.)*.3)))
    d["thresholds"] = thresholds
    totals = Counter()
    for row in rows:
        q = row["quality"]
        flags = []
        if row["status"] in ("missing","conflict","unregistered"):
            flags.append(row["status"])
        if q["sharpness"] is not None:
            if q["sharpness"] < thresholds["focusBelow"]:
                flags.append("soft")
        elif q["sharpnessStatus"] != "missing_image":
            flags.append(q["sharpnessStatus"])
        if q["matches"] is not None:
            if q["matches"] < thresholds["matchesBelow"]:
                flags.append("few_matches")
            if row["perImageError"] > thresholds["rmsPx"] or q["p95"] > thresholds["p95Px"]:
                flags.append("reprojection")
        elif row.get("registered") is True:
            flags.append(q["errorStatus"])
        if q["rejected"]:
            flags.append("invalid_links")
        q["flags"] = flags
        totals.update(flags)

    reasons = []
    if not group:
        reasons.append("no_solution")
    elif not group.get("usable"):
        reasons.append("admission")
    if not report["trainingStatus"].startswith("verified"):
        reasons.append("unknown_input")
    if not report["registrationApplicable"]:
        reasons.append("known_poses")
    if d.get("issue"):
        reasons.append(d["issue"])
    reasons.extend(sorted(totals))
    if any(d.get(k,{}).get("weak",0) for k in ("coverage","surface")):
        reasons.append("weak_coverage")
    if d.get("surfaceStatus") not in (None, "estimated"):
        reasons.append(d["surfaceStatus"])
    if report.get("selectedGroup") != report.get("actualTrainingGroup"):
        reasons.append("other_group")
    actions = []
    if "soft" in totals:
        actions.append("check_focus")
    if any(k in totals for k in ("reprojection", "unregistered", "invalid_links")):
        actions.append("check_alignment")
    if any(k in reasons for k in ("weak_coverage","admission","few_matches","low_texture")):
        actions.append("more_angles")
    if any(k in reasons for k in ("missing","decode_failed","conflict","unknown_input","model_unavailable",
                                  "no_solution","unverified_frame","missing_cameras","other_group")):
        actions.append("check_source")
    if any(k in reasons for k in ("unsupported_projection","no_tracks","known_poses","invalid_observations")):
        actions.append("verify_tracks")
    if any(k in reasons for k in ("image_budget","observation_budget","visibility_budget","too_small")):
        actions.append("check_limits")
    if not actions and reasons:
        actions.append("check_source")
    insufficient = not group or not rows or d.get("issue") or "unknown_input" in reasons or "other_group" in reasons
    insufficient = insufficient or (not d.get("coverage") and not d.get("surface"))
    severity = ("high" if "admission" in reasons else "insufficient" if insufficient else
                "review" if actions and set(reasons) != {"known_poses"} else "nominal")
    d["risk"] = dict(severity=severity, flags=dict(totals),
                     flagged=sum(bool(r["quality"]["flags"]) for r in rows),
                     reasons=sorted(set(reasons)), actions=actions, accuracyVerified=False)
