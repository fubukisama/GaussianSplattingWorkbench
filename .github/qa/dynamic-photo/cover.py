"""Observe real GS renderings. Only the splat colors differ between each pair."""
import json
import os
from pathlib import Path
import subprocess
import sys

import numpy as np
from PIL import Image


def capture(directory, backend):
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
    return results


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
    samples = {key: capture(folder, key) for key in ("3dgs", "2dgs")}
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
                if result["leak"] or max(result["nonPhoto"]) or min(result["redRange"]) < 45:
                    raise ValueError(f"{key}: model, holes or missing detail in {label}")
    print("PHOTO_COVER_WITNESS" if mode == "cover-witness" else "PHOTO_COVER_VERIFIED")


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]), sys.argv[3])
