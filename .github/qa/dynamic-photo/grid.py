"""Verify the actual registered-photo draws and the matching fallback frames."""
import json
import os
from pathlib import Path
import struct
import sys

import numpy as np
from PIL import Image


BACKENDS = ("3dgs", "2dgs")
PASSES = ("mask", "matches", "direct")


def check_indices(token):
    # Decode the submitted GL_UNSIGNED_SHORT element buffer from Windows x64.
    # Independently reproduce the original unindexed GLSL cell and corner order.
    ids = struct.unpack("<9600H", bytes.fromhex(token))
    corners = ((0, 0), (1, 0), (1, 1), (0, 0), (1, 1), (0, 1))

    def position(vertex):
        cell, corner = divmod(vertex, 6)
        row, col = divmod(cell, 40)
        dx, dy = corners[corner]
        return col + dx, row + dy

    for old, new in enumerate(ids):
        if new >= len(ids) or position(new) != position(old):
            raise ValueError(f"Changed photo triangle at slot {old}: {new}")
    if len(set(ids)) != 41 * 41:
        raise ValueError("The grid did not share exactly one ID per corner")


def draws(root, expected):
    seen = set()
    for line in (root / "cover.log").read_bytes().splitlines():
        if not line.startswith(b"PHOTO_GRID_QA "):
            continue
        _, backend, stage, path, error, restored, token = line.decode("ascii").split()
        if (path, error, restored) != (expected, "0", "1"):
            raise ValueError(f"{backend} {stage}: {path}, GL error {error}, state restored {restored}")
        if path == "indexed":
            check_indices(token)
        elif token != "-":
            raise ValueError("Unexpected buffer on the fallback path")
        seen.add((backend, stage))
    if not seen:
        raise ValueError("PHOTO_GRID_NO_DRAW_EVIDENCE")
    if seen != {(backend, stage) for backend in BACKENDS for stage in PASSES}:
        raise ValueError(f"Missing or unexpected {expected} draw evidence: {sorted(seen)}")


def pixels(root, name):
    with Image.open(root / "cover" / name) as frame:
        if frame.format != "PNG" or frame.size != (900, 570):
            raise ValueError(f"Unexpected photo test frame: {name}")
        # Fixed wide region from cover.py, independent of either render's mask.
        return np.asarray(frame.convert("RGBA"))[98:-66, 87:-124]


def main(indexed, fallback):
    if os.getenv("GITHUB_ACTIONS") != "true" or sys.platform != "win32":
        raise RuntimeError("Hosted Windows photo evidence only")
    draws(indexed, "indexed")
    if fallback is None:
        print("PHOTO_GRID_INDEXED_ONLY")
        return
    draws(fallback, "lost-vao")
    differences = {}
    for backend in BACKENDS:
        for palette in ("red", "green"):
            for view in ("held", "orbit", "zoom", "half", "rear", "returned"):
                name = f"{backend}-{palette}-{view}.png"
                changed = np.any(pixels(indexed, name) != pixels(fallback, name), axis=2)
                differences[name] = int(changed.sum())
    print(json.dumps({"slots": 9600, "unique_ids": 1681, "changed_pixels": differences}), flush=True)
    if any(differences.values()):
        raise ValueError("Indexed photo and original draw differ in the fixed image region")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: grid.py INDEXED LOST_VAO | grid.py --indexed-only INDEXED")
    if sys.argv[1] == "--indexed-only":
        main(Path(sys.argv[2]), None)
    else:
        main(Path(sys.argv[1]), Path(sys.argv[2]))
