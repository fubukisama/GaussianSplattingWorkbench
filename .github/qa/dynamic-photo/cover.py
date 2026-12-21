"""Observe real GS renderings. Only the splat colors differ between each pair."""
import json
import os
from pathlib import Path
import subprocess
import sys

import numpy as np
from PIL import Image


def side_banding(image, stage):
    # The newly revealed side has no high-contrast fine bars in this fixture.
    # Count horizontal jumps and single-pixel reversals, not palette leakage:
    # the latter is already checked independently against two actual models.
    box = np.s_[205:334, 333:385] if stage == "orbit" else np.s_[156:386, 236:306]
    delta = np.diff(image[box][:, :, 0], axis=1)
    edge = np.abs(delta) >= 32
    opposite = np.sign(delta[:, 1:]) != np.sign(delta[:, :-1])
    return dict(p95Jumps=float(np.percentile(edge.sum(axis=1), 95)),
                reversals=int((edge[:, 1:] & edge[:, :-1] & opposite).sum()))


def capture(directory, backend, verify_detail):
    def image(palette, view):
        with Image.open(directory / f"{backend}-{palette}-{view}.png") as im:
            if im.format != "PNG" or im.width > 4096 or im.height > 4096:
                raise ValueError("Unexpected framebuffer")
            return np.asarray(im.convert("RGBA"), dtype=np.int16)

    source = image("red", "source")
    if not np.array_equal(source, image("green", "source")) or not (source[:, :, 3] == 0).any():
        raise ValueError("The two photographs must be identical and include a real alpha hole")
    results = {}
    for view in ("located", "held", "orbit", "zoom", "half", "rear", "strict", "returned", "off"):
        red, green = [image(p, view) for p in ("red", "green")]
        if red.shape != green.shape or red.shape[:2] != (570, 900):
            raise ValueError("Unexpected viewport size")
        # Fixed interior of the calibrated field, including the depth notch,
        # silhouette, uncovered side, disk and alpha hole. No mask from the app.
        crop = np.s_[185:385, 330:570, :3]
        different = np.abs(red[crop] - green[crop]).max(axis=-1) > 1
        errors, detail = [], []
        for frame in (red[crop], green[crop]):
            # All original texels in the measured field have G=97 and B=167.
            # Substituting the clear color or an arbitrary matte fails too.
            errors.append(int((np.abs(frame[:, :, 1:] - [97, 167]).max(axis=-1) > 1).sum()))
            detail.append(int(np.ptp(frame[:, :, 0])))
        results[view] = dict(samples=int(different.size), leak=int(different.sum()),
                             nonPhoto=errors, redRange=detail)
        if view in ("orbit", "zoom"):
            results[view]["banding"] = [side_banding(im, view) for im in (red, green)]
    if verify_detail:
        for view in ("zoom", "returned"):
            results[view]["detail"] = zoom_detail(directory, backend, source, view)
    return results


def zoom_detail(directory, backend, source, view):
    # In a close-up only the cube occupies the zero-leak ROI. Compare
    # co-located supported texels with the strict frame at that same pose.
    # Keep the absolute contrast gate on a larger field including the disk.
    def read(palette, stage):
        with Image.open(directory / f"{backend}-{palette}-{stage}.png") as im:
            return np.asarray(im.convert("RGB"), dtype=np.int16)

    rows = []
    for palette in ("red", "green"):
        frame = read(palette, view)
        strict = read(palette, "strict")[185:385, 330:570]
        valid = (strict[:, :, 1:] == [97, 167]).all(axis=-1)
        target = strict[:, :, 0][valid]
        actual = frame[185:385, 330:570, 0][valid]
        wide = frame[98:-66, 87:-124]
        photo = (wide[:, :, 1:] == [97, 167]).all(axis=-1)
        if len(target) < 40000 or not photo.any():
            raise ValueError(f"{backend}: not enough strict correspondences")
        error = np.abs(target - actual)
        # Three independent, repeated ink tones of the source checkerboard.
        for tone in (81, 90, 113):
            patch = target == tone
            if (np.count_nonzero(source[:, :, 0] == tone) < 100 or patch.sum() < 500
                    or (error[patch] <= 2).mean() < .95):
                raise ValueError(f"{backend}: shifted or missing checkerboard tone {tone}")
        rows.append(dict(correspondences=len(target), meanError=float(error.mean()),
                         withinTwo=float((error <= 2).mean()), wideRange=int(np.ptp(wide[:, :, 0][photo]))))
    return rows


def main(exe, out, mode):
    if os.getenv("GITHUB_ACTIONS") != "true" or mode not in ("cover-witness", "cover"):
        raise RuntimeError("Hosted window test only")
    folder = out / "cover"
    folder.mkdir()
    env = dict(os.environ, GSW_SMOKE_OUTPUT_DIR=str(folder), GSW_PHOTO_COVER_QA="1")
    proc = subprocess.run([exe, "--smoke-test-photo-orbit", "--theme", "light", "--language", "en_US"],
                          env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=150)
    (out / "cover.log").write_bytes(proc.stdout)
    if proc.returncode:
        raise RuntimeError("Photo control failed: inspect cover.log")
    samples = {key: capture(folder, key, mode == "cover") for key in ("3dgs", "2dgs")}
    (out / "cover.json").write_text(json.dumps(samples, indent=2), encoding="utf8")
    print(json.dumps(samples), flush=True)
    for key, views in samples.items():
        for label in ("rear", "half", "strict", "off"):
            if views[label]["leak"] < 10:
                raise ValueError(f"{key}: missing expected live model in {label}")
        if views["strict"]["samples"] - max(views["strict"]["nonPhoto"]) < 100:
            raise ValueError(f"{key}: strict mode lost the measured photo")
        if mode == "cover-witness":
            if not all(views[v]["leak"] > 10 for v in ("orbit", "zoom")):
                raise ValueError(f"{key}: free view did not expose the original problem")
        else:
            for label in ("located", "held", "orbit", "zoom", "returned"):
                result = views[label]
                if result["leak"] or max(result["nonPhoto"]):
                    raise ValueError(f"{key}: model or hole in {label}")
                for band in result.get("banding", []):
                    if band["p95Jumps"] > 5 or band["reversals"] > 20:
                        raise ValueError(f"{key}: repeated stripes at the occlusion edge in {label}")
                if label in ("zoom", "returned"):
                    if any(v["wideRange"] < 45 or v["meanError"] > 1 or v["withinTwo"] < .95
                           for v in result["detail"]):
                        raise ValueError(f"{key}: zoom lost contrast or registered detail")
                elif min(result["redRange"]) < 45:
                    raise ValueError(f"{key}: lost detail in {label}")
    print("PHOTO_COVER_WITNESS" if mode == "cover-witness" else "PHOTO_COVER_VERIFIED")


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]), sys.argv[3])
