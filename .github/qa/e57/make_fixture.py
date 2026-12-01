"""Create a genuine multi-station E57 using a separate writer; no user data."""
from pathlib import Path
import math
import sys
import numpy as np
import pye57

path = Path(sys.argv[1]).resolve()
path.parent.mkdir(exist_ok=True, parents=True)
col, row = np.meshgrid(np.arange(49), np.arange(33))
x, y = col.ravel() / 16.0 + 1.0, row.ravel() / 16.0 + 2.0
q = math.sqrt(0.5)
with pye57.E57(str(path), mode="w") as out:
    for name, rot, translation, color in (
        ("West", (1, 0, 0, 0), (650000.125, 4500000.25, 101.5), (229, 43, 27)),
        ("東站", (q, 0, 0, q), (650008.125, 4500001.25, 101.5), (32, 78, 229)),
    ):
        data = {"cartesianX": x, "cartesianY": y, "cartesianZ": np.full(x.size, 0.5),
                "intensity": (col.ravel() * 0.5 + 12.125).astype(np.float32)}
        for k, c in zip(("colorRed", "colorGreen", "colorBlue"), color):
            data[k] = np.full(x.size, c, dtype=np.uint8)
        out.write_scan_raw(data, name=name, rotation=np.array(rot, dtype=float),
                           translation=np.array(translation, dtype=float))
with pye57.E57(str(path)) as check:
    assert check.scan_count == 2
    for i, name in enumerate(("West", "東站")):
        hdr = check.get_header(i)
        assert hdr["name"].value() == name and hdr.point_count == 1617
        raw = check.read_scan_raw(i)
        assert float(raw["intensity"][0]) == 12.125
        assert float(raw["intensity"][48]) == 36.125
print("E57_FIXTURE stations=2 points=1617+1617 rotated=90deg surveyed-origin=true")
