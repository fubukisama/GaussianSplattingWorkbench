# SPDX-License-Identifier: MIT
"""Generate a recorded fixture and run the companion Linux CPU probe in private scratch."""
from pathlib import Path
import runpy
import subprocess
import sys
from tempfile import TemporaryDirectory


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Supply the compiled RC170 mixed-project probe")
    probe = Path(sys.argv[1]).resolve(strict=True)
    helpers = runpy.run_path(str(Path(__file__).with_name("rc166-recorded-roundtrip-2026-12-29.py")))
    with TemporaryDirectory(prefix="gsw-mixed-") as root:
        folder = Path(root).resolve()
        model = helpers["fixture"](folder, "3dgs", "A")
        before = {p: helpers["sha"](p) for p in folder.rglob("*") if p.is_file()}
        result = subprocess.run([probe, model], cwd=folder, timeout=60)
        if not all(helpers["sha"](p) == digest for p, digest in before.items()):
            raise RuntimeError("A synthetic input changed")
        result.check_returncode()
        print(f"Unchanged fixture files: {len(before)}")


if __name__ == "__main__":
    main()
