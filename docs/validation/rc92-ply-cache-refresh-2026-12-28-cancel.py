"""RC92 Linux CPU. Use only with the RC90 synthetic 262147-point text fixture."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
import time


def sha(p):
    with p.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def require(cond, name):
    if not cond:
        raise RuntimeError(name)


def run(exe, fixture):
    expected = "c62c5405cf12a5ee205e5b990e3efd72801f434998f843dbc51f60e453fdff4a"
    require(sha(fixture) == expected, "expected RC90 synthetic text.ply")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        source = root / "計測 交換.PLY"
        shutil.copyfile(fixture, source)
        cache = root / ".gsw-cache"
        cancel = root / "stop.request"
        cmd = [exe, "--rebuild-point-cache", source, "--cancel-file", cancel]
        first = json.loads(subprocess.check_output(cmd))
        require(first["status"] == "rebuilt" and first["points"] == 262147, "initial")
        before = {p.name: sha(p) for p in cache.iterdir()}
        require(len(before) == 2, "one index and one payload expected")
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE)
        seen = False
        while proc.poll() is None:
            if any(cache.glob("*-build-*")):
                seen = True
                cancel.touch(exist_ok=False)
                break
            time.sleep(0.001)
        out, _ = proc.communicate()
        require(seen and proc.returncode == 3 and json.loads(out)["status"] == "cancelled",
                "did not observe cooperative cancellation")
        require(before == {p.name: sha(p) for p in cache.iterdir()}, "cache changed")
        require(sha(source) == expected and cancel.is_file(), "source / cancellation file")
        # Leave the first signal alone. Choose a new path for the retry.
        cmd[-1] = root / "next.request"
        again = json.loads(subprocess.check_output(cmd))
        require(first == again and cancel.exists() and sha(source) == expected, "retry")
        payloads = list(cache.glob("*.bin"))
        require(len(payloads) == 2 and sha(payloads[0]) == sha(payloads[1]), "payload mismatch")
        return dict(build_seen=seen, cancelled_exit=proc.returncode, old_files_intact=len(before),
                    retry=again["status"], points=again["points"], payload_sha256=sha(payloads[0]),
                    source_sha256=expected)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("command-probe RC90/262147/text.ply")
    print(json.dumps(run(*(Path(p).resolve(strict=True) for p in sys.argv[1:]))))
