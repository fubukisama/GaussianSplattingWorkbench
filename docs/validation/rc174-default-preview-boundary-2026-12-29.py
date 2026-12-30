"""Run the five fixed Linux CPU cases serially, one private fixture per child."""
import json
import os
from pathlib import Path
import resource
import shutil
import subprocess
import sys
import tempfile
import time


def restrict_child():
    # Per-child ceilings only. No host changes or increased limits.
    for key, value in ((resource.RLIMIT_AS, 512 << 20),
                       (resource.RLIMIT_FSIZE, 32 << 20),
                       (resource.RLIMIT_CPU, 40)):
        soft, hard = resource.getrlimit(key)
        ceiling = value if soft == resource.RLIM_INFINITY else min(soft, value)
        resource.setrlimit(key, (ceiling, hard))


def available_kib():
    for line in Path("/proc/meminfo").read_text().splitlines():
        if line.startswith("MemAvailable:"):
            return int(line.split()[1])
    return 0


def run(probe):
    env = dict(os.environ)
    env.pop("GSW_FORCE_POINT_PAGING", None)
    for name in ("below", "at", "above", "fallback", "late"):
        with tempfile.TemporaryDirectory() as job:
            if available_kib() < 1024**2 or shutil.disk_usage(job).free < 128 << 20:
                raise SystemExit("Insufficient runtime headroom")
            env.update(TMPDIR=job, HOME=job, XDG_CACHE_HOME=job, XDG_CONFIG_HOME=job)
            start = time.monotonic()
            with subprocess.Popen([probe, name], stdout=subprocess.PIPE, cwd=job, env=env,
                                  preexec_fn=restrict_child) as proc:
                try:
                    _, status, usage = wait_for_child(proc, start)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                    raise
                proc.returncode = os.waitstatus_to_exitcode(status)
                if proc.returncode:
                    raise SystemExit(f"{name} failed with exit {proc.returncode}")
                data = json.loads(proc.stdout.read())
            if data["case"] != name or any(Path(job).iterdir()):
                raise SystemExit("Unexpected case or leftover temporary data")
            data.update(wallMs=round((time.monotonic()-start)*1000, 1),
                        cpuMs=round(1000*(usage.ru_utime+usage.ru_stime), 1),
                        peakRssKiB=usage.ru_maxrss, exit=proc.returncode)
            print(json.dumps(data), flush=True)


def wait_for_child(proc, start):
    while time.monotonic()-start < 60:
        result = os.wait4(proc.pid, os.WNOHANG)
        if result[0]:
            return result
        time.sleep(0.01)
    raise subprocess.TimeoutExpired(proc.args, 60)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(strict=True))
