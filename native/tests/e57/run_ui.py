"""Materialize the independent known-answer E57, then run the actual Qt window."""
import base64
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zlib

with tempfile.TemporaryDirectory(prefix="gsw-e57-ui-") as root:
    sample = Path(root, "測量.e57")
    if len(sys.argv) == 3:
        shutil.copyfile(sys.argv[2], sample)
    else:
        data = zlib.decompress(base64.b64decode(Path(__file__).with_name("stations.e57.zlib.b64").read_bytes()))
        if len(data) != 69632 or hashlib.sha256(data).hexdigest() != "a9c8555d074b7d7d5fb95b3568b927de41f07d14eece74d9ea01c9adbe3916ae":
            raise SystemExit("independent E57 fixture changed")
        sample.write_bytes(data)
    env = dict(os.environ, GSW_UNTITLED_ROOT=str(Path(root, "workspaces")))
    Path(env["GSW_UNTITLED_ROOT"]).mkdir()
    raise SystemExit(subprocess.run([sys.argv[1], "--smoke-test-e57-stations", str(sample),
                        "--language", "en_US", "--theme", "dark"], env=env, timeout=100).returncode)
