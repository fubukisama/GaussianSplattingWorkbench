"""Hosted-only observer for the real drag sequence. No product imports or private data."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys

import numpy as np
from PIL import Image


def require(value, message):
    if not value:
        raise ValueError(message)


def read(path):
    with Image.open(path) as image:
        require(image.format == "PNG" and max(image.size) <= 4096, "invalid witness image")
        return np.array(image.convert("RGB"), dtype=np.int16)


def near(image, rgb, threshold):
    return np.abs(image - rgb).max(axis=2) <= threshold


def edges(image):
    # No contour information from the renderer. The flat backdrop projects
    # to a quadrilateral. Fit the middle of each edge, excluding corners.
    mask = near(image, [76, 103, 123], 10)
    h, w = mask.shape
    y = np.flatnonzero(mask.sum(axis=1) > w * .105)
    if len(y) < 45:
        return dict(rows=len(y), left=None, right=None, passed=False)
    inner = y[len(y) // 3:2 * len(y) // 3]
    sides = [mask.argmax(1), w - 1 - mask[:, ::-1].argmax(1)]
    def line_error(column):
        x = column[inner]
        predicted = np.polyval(np.polyfit(inner, x, 1), inner)
        return round(float(np.percentile(np.abs(x - predicted), 95)), 3)
    left, right = map(line_error, sides)
    return dict(rows=len(y), left=left, right=right, passed=max(left, right) <= 2.5)


def patch(image, yellow):
    r, g, b = np.moveaxis(image, 2, 0)
    mark = ((r > 180) & (g > 165) & (b < 75)) if yellow else near(image, [247, 16, 210], 23)
    mark[:65, :] = False
    mark[-35:, :] = False
    mark[:, :65] = False
    mark[:, -85:] = False
    return mark


def landmark(model, overlay):
    my, mx = np.where(patch(model, True))
    py, px = np.where(patch(overlay, False))
    if min(len(mx), len(px)) < 8:
        return dict(modelPixels=len(mx), photoPixels=len(px), passed=False)
    delta = float(np.hypot(np.median(mx) - np.median(px), np.median(my) - np.median(py)))
    # Count every stray marker pixel, not just its centroid.
    outside = (px < mx.min()-6) | (px > mx.max()+6) | (py < my.min()-6) | (py > my.max()+6)
    return dict(modelPixels=len(mx), photoPixels=len(px), drift=round(delta, 3),
                outliers=int(outside.sum()), passed=bool(delta <= 6 and not outside.any()))


def intact(image, original):
    # Recover the rectangle from the real photo's solid perimeter, never from
    # app-reported layout. All four edges and the surface-rich interior count.
    h, w = image.shape[:2]
    mask = near(image, [76, 103, 123], 2)
    ys = np.flatnonzero(mask.sum(axis=1) >= 35)
    xs = np.flatnonzero(mask.sum(axis=0) >= 35)
    if min(len(xs), len(ys)) < 120:
        return dict(passed=False, reason="no complete perimeter")
    left, top, right, bottom = int(xs[0]), int(ys[0]), int(xs[-1])+1, int(ys[-1])+1
    width, height = right-left, bottom-top
    oh, ow = original.shape[:2]
    rect = [left, top, width, height]
    if min(left, top, w-right, h-bottom) < 1 or abs(width-height*ow/oh) > 1.1:
        return dict(passed=False, rect=rect, reason="clipped or wrong proportions")
    # Independent pixel-centre sampling, not a projection of the synthetic
    # scene. No homography fit, colour correction, hole mask or edge exclusion.
    def axis(src, dest):
        t = np.clip((np.arange(dest)+.5)*src/dest-.5, 0, src-1)
        low = t.astype(int)
        return low, np.minimum(low+1, src-1), t-low
    x, x1, u = axis(ow, width)
    y, y1, v = axis(oh, height)
    columns = original[:, x]*(1-u[:, None]) + original[:, x1]*u[:, None]
    reference = columns[y]*(1-v[:, None, None]) + columns[y1]*v[:, None, None]
    error = np.abs(image[top:bottom, left:right] - reference).max(axis=2)
    outliers = int((error > 4).sum())
    corners = [error[a, b] for a in (slice(12), slice(-12, None)) for b in (slice(12), slice(-12, None))]
    worst_corner = float(max(c.mean() for c in corners))
    return dict(rect=rect, sourceSize=[ow, oh], pixels=int(error.size), outliers=outliers,
                worstCorner=round(worst_corner, 3), mean=round(float(error.mean()), 3),
                passed=bool(outliers == 0 and worst_corner <= 1 and error.mean() <= 1))


def registration(grab, log, backend):
    # Independent witnesses: an ink patch visible ONLY in the source PNG
    # and a yellow landmark visible ONLY in the rendered model.  Both views
    # must refer to the same pose, even with nonzero pan, roll and zoom.
    def pair(stage):
        photo = grab("reg-" + stage)
        scene = grab("reg-" + stage + "-model")
        align = landmark(scene, photo)
        field = near(photo, [76, 103, 123], 4)
        y, x = np.where(field)
        require(len(x) > 5000, backend + ": no continuous photograph at " + stage)
        rows = np.flatnonzero(field.sum(axis=1) > 90)
        require(len(rows) > 75, backend + ": fragmented image at " + stage)
        inner = rows[len(rows)//3:2*len(rows)//3]
        angle = np.polyfit(inner, field.argmax(axis=1)[inner], 1)[0]
        return dict(marker=align, center=[float(x.mean()), float(y.mean())],
                    area=int(field.sum()), slope=round(float(angle), 4))

    first = pair("orbit")
    if "ORBIT_QA " + backend + " REGISTERED default=1" not in log:
        return dict(default=False, orbit=first)
    outline = grab("reg-outline")
    # Only the wireframe is visible until the matching image is presented.
    wire = near(outline, [38, 133, 217], 12)
    pixels = int(wire.sum())
    anchor = landmark(outline, grab("reg-orbit"))
    # Verify actual border contact with the photographic field on all sides.
    yy, xx = np.where(wire)
    field = near(grab("reg-orbit"), [76, 103, 123], 6)
    h, w = field.shape
    matches = np.zeros(len(xx), dtype=bool)
    for dy in range(-4, 5):
        for dx in range(-4, 5):
            matches |= field[np.clip(yy+dy, 0, h-1), np.clip(xx+dx, 0, w-1)]
    pan, zoom, follow = pair("pan"), pair("zoom"), pair("follow")
    movement = np.subtract(pan["center"], first["center"])
    scale = np.sqrt(zoom["area"]/pan["area"])
    return dict(default=True, orbit=first, pan=pan, zoom=zoom, roll=pair("roll"), follow=follow,
                wirePixels=pixels, borderMatches=int(matches.sum()), beforeFill=anchor,
                delta=movement.round(2).tolist(), zoomRatio=round(float(scale), 4))


def control(grab, log, backend):
    # With the same mouse position capture both user-visible layers.
    # The photograph stays intact while the live model responds to input.
    trace = re.search(r"ORBIT_QA "+backend+r" CONTROL roll=([0-9.]+) pivot=(\d) settled=(\d) tilt=([0-9.]+) terrain=(\d)", log)
    require(trace, "no input trace")
    path, areas = [], []
    for i in range(1, 7):
        front = grab("control-front-" + str(i))
        areas.append(int(near(front, [76,103,123], 5).sum()))
        image = grab("control-" + str(i))
        y, x = np.where(patch(image, True))
        if len(x) >= 8:
            path.append([float(np.median(x)), float(np.median(y))])
    steps = np.linalg.norm(np.diff(np.array(path).reshape(-1, 2), axis=0), axis=1)
    travel = np.linalg.norm(np.subtract(path[0], path[-1])) if path else 0.
    match = landmark(grab("control-rest-model"), grab("control-rest"))
    initial = grab("control-start")
    left = int(patch(initial, False).sum())
    area = int(patch(grab("control-rest"), False).sum())
    ratio = area / max(1, left)
    worst = float(steps.max(initial=0))
    return dict(path=path, maxStep=round(worst, 2), travel=round(float(travel), 2),
                roll=float(trace[1]), pivot=int(trace[2]), settled=int(trace[3]), tilt=float(trace[4]),
                terrain=int(trace[5]), visibleAreas=areas,
                relativeArea=round(ratio, 3), marker=match,
                passed=bool(len(path) == 6 and travel > 4 and worst < 32 and
                            float(trace[1]) < .1 and trace[2] == trace[3] == "1" and
                            float(trace[4]) >= 4 and trace[5] == "1" and min(areas)>5000 and
                            .45 < ratio < 2.1 and match["passed"]))


def observe(folder, backend, log):
    grab = lambda stage: read(folder / f"{backend}-{stage}.png")
    model = grab("model")
    front, rear = grab("front"), grab("rear")
    require(model.shape == front.shape == rear.shape, "different comparison canvases")
    # A free-view original is intentionally not a depth projection. Check
    # parallax on the strict image at the exact same moved camera instead.
    anchor = landmark(model, grab("strict"))
    source = grab("source")
    fidelity = {stage: intact(grab(stage), source)
                for stage in ("drag-18", "drag-38", "drag-65", "front", "decorated")}
    fidelity["held"] = intact(grab("held"), grab("held-source"))
    portrait = grab("portrait-source")
    require(portrait.shape[:2] == (640, 512), "missing portrait source")
    fidelity["portrait"] = intact(grab("portrait"), portrait)
    state = re.search(r"ORBIT_QA "+backend+r" DEFAULT opaque=([01])", log)
    require(state, "missing default opacity observation")
    default = state[1] == "1"
    m = patch(model, True)
    kept = int((m & (np.abs(model - rear).max(axis=2) <= 16)).sum())
    occlusion = kept >= 8 and 2 * kept >= int(m.sum())
    checks = {name: edges(grab(name)) for name in ("drag-18", "drag-38", "drag-65", "front", "rear")}
    match = re.search(r"ORBIT_QA "+backend+r" FOLLOW before=12 after=(-?\d+) stable=(\d+)", log)
    require(match, "missing held-button observation")
    selected = int(match[1])
    dock = grab("dock")
    held = grab("held")
    rgb = dock[0, 0].tolist()
    def badge(i):
        return [32 + 60 * (i % 4), 45 + 72 * ((i // 4) % 3), 46 + 110 * (i // 12)]
    count = int(near(held, rgb, 1).sum())
    previous = int(near(held, badge(12), 1).sum())
    # The prescribed 94 px rightward orbit from camera 12 turns towards
    # the negative-azimuth sector. Allow the neighbouring ray on either ring,
    # not an arbitrary different photo with matching UI labels.
    followed = selected in (10, 11, 22, 23) and rgb == badge(selected) and count >= 15 and previous < 15
    locked = all(near(grab(tag), badge(12), 1).sum() >= 15 for tag in ("drag-18", "drag-38", "drag-65", "front"))
    lower = int(near(grab("lower"), badge(3), 1).sum()) >= 15
    require(near(grab("source"), badge(12), 0).sum() >= 100, "wrong source reference")
    return dict(control=control(grab, log, backend), registration=registration(grab, log, backend), intact=fidelity, defaultOpaque=default, camera=selected, dock=rgb, badgePixels=count, previousBadgePixels=previous,
                stable=match[2] == "1", followsWhileHeld=followed, locked=bool(locked),
                lowerRing=lower, edges=checks, landmark=anchor, rearKeepsModel=occlusion, retainedPixels=kept)


def main(exe, out, case):
    require(os.environ.get("GITHUB_ACTIONS") == "true" and case in ("witness", "candidate"),
            "This acceptance runs only on the hosted Windows runner")
    command = [str(exe), "--smoke-test-photo-orbit", "--theme", "light", "--language", "en_US"]
    process = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=175)
    (out / "real-window.log").write_bytes(process.stdout)
    log = process.stdout.decode("utf-8", "replace")
    print("\n".join(s for s in log.splitlines() if "ORBIT_QA " in s), flush=True)
    evidence = {b: observe(out / "frames", b, log) for b in ("3dgs", "2dgs")}
    report = dict(case=case, exitCode=process.returncode, backends=evidence)
    (out / "measurement.json").write_text(json.dumps(report, indent=2), encoding="utf8")
    print(json.dumps(report), flush=True)
    require(process.returncode == 0, "real window probe failed")
    for b, m in evidence.items():
        require(m["followsWhileHeld"] and m["stable"] and m["locked"] and m["lowerRing"],
                b + ": actual selected photo, dock, lock or free pose disagreed")
        require(m["landmark"]["passed"] and m["rearKeepsModel"], b + ": strict marker drift, smear or occlusion")
        require(all(r["passed"] for r in m["edges"].values()), b + ": bent background edge")
        require(m["defaultOpaque"] and all(r["passed"] for r in m["intact"].values()),
                b + ": standalone whole image has changed shape, pixels, corners or opacity")
        reg = m["registration"]
        if case == "witness":
            require(reg["default"] and reg["orbit"]["marker"]["passed"] and
                    not m["control"]["passed"] and m["control"]["roll"] > 10,
                    b + ": original lateral drag did not reproduce the tilted horizon")
        else:
            require(m["control"]["passed"], b + ": motion, horizon, pivot, explicit roll or settling failed")
            require(reg["default"] and reg["beforeFill"]["passed"], b + ": frame to photo jumps")
            require(reg["wirePixels"] >= 250 and reg["borderMatches"] >= .8*reg["wirePixels"],
                    b + ": outline disagrees with the actual photo")
            require(all(reg[k]["marker"]["passed"] for k in ("orbit", "pan", "zoom", "roll", "follow")),
                    b + ": photo not registered to the scene")
            require(abs(reg["roll"]["slope"] - reg["zoom"]["slope"]) > .04 and reg["delta"][0] > 12 and
                    .60 < reg["zoomRatio"] < .94, b + ": photo fixed to screen or wrong zoom")
    print("PHOTO_ORBIT_REPRODUCED" if case == "witness" else "PHOTO_ORBIT_ACCEPTED")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
