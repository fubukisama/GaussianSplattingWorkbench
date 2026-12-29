"""Collect the unmodified RC117 multi-model smoke outcomes with per-process accounting.
Use an isolated, trusted Linux Qt 6 environment. Exit 1 if any application run fails.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import resource
import shutil
import subprocess
import time

def sha256(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def execute(app, sdk_lib, plugins, root, locale):
    wd = root / locale
    wd.mkdir()
    for entry in ["home","home/Desktop","home/Documents","tmp","config","cache","data","state","runtime","projects"]:
        (wd / entry).mkdir(mode=0o700)
    env = dict(PATH="/usr/bin:/bin", LANG="C.UTF-8", HOME=str(wd/"home"),
               TMPDIR=str(wd/"tmp"), TEMP=str(wd/"tmp"), TMP=str(wd/"tmp"),
               XDG_CONFIG_HOME=str(wd/"config"), XDG_DATA_HOME=str(wd/"data"),
               XDG_STATE_HOME=str(wd/"state"), XDG_RUNTIME_DIR=str(wd/"runtime"),
               XDG_CACHE_HOME=str(wd/"cache"), GSW_UNTITLED_ROOT=str(wd/"projects"),
               QT_PLUGIN_PATH=str(plugins), QT_QPA_PLATFORM="offscreen", QT_QPA_PLATFORM_PLUGIN_PATH="",
               QT_OPENGL="desktop", LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe",
               LP_NUM_THREADS="2", LD_LIBRARY_PATH=str(sdk_lib))
    path = wd / "app.log"
    with path.open("xb") as stream:
        start = resource.getrusage(resource.RUSAGE_CHILDREN)
        t = time.monotonic()
        try:
            code = subprocess.run([app,"--smoke-test-multi-model-export","--language",locale],
                                  cwd=wd,env=env,stdin=subprocess.DEVNULL,timeout=90,
                                  stdout=stream,stderr=subprocess.STDOUT).returncode
        except subprocess.TimeoutExpired:
            code = None
        seconds = time.monotonic()-t
        stop = resource.getrusage(resource.RUSAGE_CHILDREN)
    counts = Counter(path.read_text(encoding="utf-8",errors="replace").splitlines())
    result = dict(language=locale,exit=code,timeout=code is None,
                  wall_seconds=round(seconds,4),cpu_user_seconds=round(stop.ru_utime-start.ru_utime,4),
                  cpu_system_seconds=round(stop.ru_stime-start.ru_stime,4),
                  cpu_seconds=round(stop.ru_utime-start.ru_utime+stop.ru_stime-start.ru_stime,4),
                  log_sha256=sha256(path),log_bytes=path.stat().st_size,lines=sum(counts.values()),
                  context_failures=counts["QOpenGLWidget: Failed to create context"],
                  log_counts=dict(counts))
    with (wd/"result.json").open("x",encoding="utf-8") as stream:
        json.dump(result,stream,ensure_ascii=False,indent=2)
    print(locale,code,result["wall_seconds"],result["cpu_seconds"],result["lines"],
          [k for k in counts if k.startswith("BATCH_EXPORT")],flush=True)
    return code

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary",type=Path)
    parser.add_argument("sha256")
    parser.add_argument("lib",type=Path)
    parser.add_argument("plugins",type=Path)
    parser.add_argument("destination",type=Path)
    parser.add_argument("language",nargs="+",choices=["zh_CN","en_US","ja_JP"])
    a=parser.parse_args()
    trusted=a.binary.resolve(strict=True)
    if trusted.name!="Gaussian Scene Workbench" or sha256(trusted)!=a.sha256:
        raise SystemExit("Unexpected Linux app")
    root=a.destination.absolute()
    root.mkdir(mode=0o700)
    app=root/trusted.name
    shutil.copy2(trusted,app)
    if sha256(app)!=a.sha256:
        raise SystemExit("Copy mismatch")
    codes=[execute(app,a.lib.resolve(strict=True),a.plugins.resolve(strict=True),root,lang) for lang in a.language]
    if sha256(app)!=a.sha256 or sha256(trusted)!=a.sha256:
        raise SystemExit("Application changed")
    raise SystemExit(0 if all(x==0 for x in codes) else 1)
