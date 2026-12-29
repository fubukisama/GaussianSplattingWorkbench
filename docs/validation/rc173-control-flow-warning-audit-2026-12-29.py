"""Internal LAS import worker smoke only. Run with the reviewed Linux application."""
import datetime
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

import laspy
import numpy as np


def digest(data):
    return hashlib.sha256(data).hexdigest()


def exercise(exe, root, extension):
    model = laspy.create(point_format=6, file_version="1.4")
    model.header.creation_date = datetime.date(2026, 1, 1)
    model.x = np.array([1., -1., 3.])
    model.y = np.array([2., 4., 1.])
    model.z = np.array([3., 5., -2.])
    model.intensity = np.array([0, 65535, 31], dtype=np.uint16)
    model.return_number = [1, 1, 1]
    model.number_of_returns = [1, 1, 1]
    source = root / ("scan." + extension)
    model.write(source)
    original = source.read_bytes()
    events = []
    for cancelled in (True, False):
        job = Path(tempfile.mkdtemp(prefix="las-points-", dir=root))
        request = {"schema": "gsw.las_worker/1", "language": "en_US",
                   "method": "import", "source": str(source)}
        (job / "request.json").write_text(json.dumps(request), encoding="utf-8")
        if cancelled:
            (job / "cancel").write_bytes(b"1")
        proc = subprocess.run([exe, "--internal-las-transaction", job], cwd=job, timeout=30)
        events.append(proc.returncode)
        assert proc.returncode == (2 if cancelled else 0)
        assert source.read_bytes() == original
        result = json.loads((job / "result.json").read_bytes())
        assert result["ok"] is (not cancelled) and result["method"] == "import"
        ply, blob = job / "points.ply", job / "source.lasblob"
        if cancelled:
            assert not ply.exists() and not blob.exists()
            continue
        meta = result["metadata"]
        assert meta["pointCount"] == 3 and meta["intensityRange"] == [0, 65535]
        assert meta["sourceSha256"] == digest(original) and blob.read_bytes() == original
        assert meta["workingSha256"] == digest(ply.read_bytes())
        return dict(format=extension, exits=events, original=meta["sourceSha256"],
                    work=meta["workingSha256"])


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions must be enabled")
    with tempfile.TemporaryDirectory() as tmp:
        print(json.dumps([exercise(Path(sys.argv[1]).resolve(strict=True), Path(tmp), ext)
                          for ext in ("las", "laz")]))
