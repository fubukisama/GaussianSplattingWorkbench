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


def observe(folder, backend, log):
    grab = lambda stage: read(folder / f"{backend}-{stage}.png")
    model = grab("model")
    front, rear = grab("front"), grab("rear")
    require(model.shape == front.shape == rear.shape, "different comparison canvases")
    anchor = landmark(model, front)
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
    return dict(camera=selected, dock=rgb, badgePixels=count, previousBadgePixels=previous,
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
    if case == "witness":
        require(process.returncode == 2, "original failure not reproduced")
        for b, m in evidence.items():
            require(m["camera"] == -1 and m["dock"] == [32,45,156] and m["stable"] and
                    f"ORBIT_QA {b} FAIL automatic selection" in log, "wrong negative control")
            require(all("FAIL automatic selection" in line for line in log.splitlines()
                        if "ORBIT_QA " in line and " FAIL " in line), "unrelated witness failure")
    else:
        require(process.returncode == 0, "real window probe failed")
        for b, m in evidence.items():
            require(m["followsWhileHeld"] and m["stable"] and m["locked"] and m["lowerRing"],
                    b + ": actual selected photo, dock, lock or free pose disagreed")
            require(m["landmark"]["passed"] and m["rearKeepsModel"], b + ": marker drift, smear or occlusion")
            require(all(r["passed"] for r in m["edges"].values()), b + ": bent background edge")
    print("PHOTO_ORBIT_REPRODUCED" if case == "witness" else "PHOTO_ORBIT_ACCEPTED")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
