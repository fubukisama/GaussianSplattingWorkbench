"""Compare the reviewed RC190 projector and the integration in separate processes.

Synthetic grid adapted from the RC137 coverage controls (45ca5d4). This is a
CPU geometry comparison, not evidence for training convergence or a GPU.
"""
import json
from pathlib import Path
import sys


def grid():
    """Differential cases including held out views, off-axis poses, and the cancel callback."""
    from native.backend.initialization import check_initialization_visibility as query, InitializationError
    import numpy as np
    import math
    rng = np.random.RandomState(81)
    norm = {"s": .875, "R": [[0., -1., 0.], [1., 0., 0.], [0., 0., 1.]], "t": [.3, -.2, .04]}
    views = []
    for i in range(10):
        angle, tilt = i * .24 - 1., i * .09
        c, s, t, u = math.cos(angle), math.sin(angle), math.cos(tilt), math.sin(tilt)
        views.append({"view_id": str(i), "width": 63, "height": 47, "split": ("val" if i == 4 else
                      "test" if i == 0 else "train"), "K": [[37., 0., 30.25], [0., 40., 23.5], [0., 0., 1.]],
                      "c2w_opencv": [[c, s*u, s*t, i*.041], [0., t, -u, .036], [-s, c*u, c*t, -.25],
                                     [0., 0., 0., 1.]]})
    data = {"views": views}
    for n in (1, 3, 4, 7, 8, 15, 16, 17, 32, 127, 1024, 4097, 65536):
        xyz = rng.normal(size=(n, 3))
        for res in (-1, 1, 2, 4, 8, 53):
            result = query(data, xyz, norm, res)
            assert len(result["per_view"]) == 8
            print(json.dumps(result, sort_keys=True, allow_nan=False))
    polls = []
    def stop():
        polls.append(True)
        return len(polls) == 7
    try:
        query(data, xyz, norm, 1, stop)
    except InitializationError as ex:
        assert ex.code == "camera_import_cancelled" and len(polls) == 7
    else:
        raise AssertionError("cancel ignored")


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit("One verified source root is required")
    root = Path(sys.argv[1]).resolve(strict=True)
    sys.path.insert(0, str(root))
    from native.backend import initialization
    from native.worker import canonical_training
    for module in (initialization, canonical_training):
        Path(module.__file__).resolve(strict=True).relative_to(root)
    grid()
