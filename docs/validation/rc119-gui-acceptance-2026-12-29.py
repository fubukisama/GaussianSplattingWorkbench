"""Linux RC117 QA only. Run in a fresh folder with an existing, trusted CTest JSON manifest.
Use a verified release candidate executable, isolated Qt runtime and temporary files only.
"""
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def save(path, data):
    with path.open("x", encoding="utf-8") as out:
        json.dump(data, out, ensure_ascii=False, indent=2)
        out.write("\n")

def main():
    manifest, original, sdk, plugin, dest = map(lambda p: Path(p).resolve(strict=True), sys.argv[1:6])
    expected = sys.argv[6]
    if sys.platform != "linux" or original.name != "Gaussian Scene Workbench" or digest(original) != expected:
        raise ValueError("Require the exact trusted Linux application digest")
    tests = json.loads(manifest.read_bytes())["tests"]
    wanted = {}
    for suffix in ["", "_persistence", "_ranking", "_filter", "_guard"]:
        wanted["native_file_dialog_history"+suffix] = ["--smoke-test-file-dialog-history"+suffix.replace("_","-"), "--language", "zh_CN"]
    for language in ["zh_CN","en_US","ja_JP"]:
        wanted["native_file_dialog_history_ui_"+language] = ["--smoke-test-file-dialog-history-ui","--language",language]
        wanted["native_multi_model_export_"+language] = ["--smoke-test-multi-model-export","--language",language]
    selection = []
    for idx, item in enumerate(tests, 1):
        name = item["name"]
        if not name.startswith(("native_file_dialog_history","native_multi_model_export")):
            continue
        props = {x["name"]:x["value"] for x in item["properties"]}
        cmd = item["command"]
        if Path(cmd[0]).resolve(strict=True) != original or cmd[1:] != wanted[name]:
            raise ValueError("Unexpected command for "+name)
        if not {"QT_OPENGL=desktop","QT_QPA_PLATFORM=windows"} <= set(props["ENVIRONMENT"]):
            raise ValueError("Unexpected registration for "+name)
        limit = props["TIMEOUT"]
        if not 1 <= limit <= 90:
            raise ValueError("Unexpected timeout")
        selection.append(dict(ordinal=idx,name=name,args=cmd[1:],timeout_seconds=limit))
    if len(tests)!=190 or len(selection)!=11 or {s["name"] for s in selection} != set(wanted):
        raise ValueError("Unexpected selection")
    root = dest / "offscreen"
    root.mkdir(mode=0o700)
    save(root/"plan.json",selection)
    appdir=root/"app"
    appdir.mkdir()
    binary=appdir/original.name
    shutil.copy2(original,binary)
    if digest(binary)!=expected:
        raise ValueError("Application copy changed")
    for test in selection:
        work = root / str(test["ordinal"])
        work.mkdir()
        for p in ["home","home/Desktop","home/Documents","tmp","config","cache","data","state","runtime","projects"]:
            (work/p).mkdir(mode=0o700)
        env = dict(PATH="/usr/bin:/bin",LANG="C.UTF-8",HOME=str(work/"home"),
                   TMPDIR=str(work/"tmp"),TMP=str(work/"tmp"),TEMP=str(work/"tmp"),
                   XDG_CONFIG_HOME=str(work/"config"),XDG_DATA_HOME=str(work/"data"),
                   XDG_STATE_HOME=str(work/"state"),XDG_CACHE_HOME=str(work/"cache"),
                   XDG_RUNTIME_DIR=str(work/"runtime"),GSW_UNTITLED_ROOT=str(work/"projects"),
                   QT_PLUGIN_PATH=str(plugin),QT_QPA_PLATFORM="offscreen",QT_QPA_PLATFORM_PLUGIN_PATH="",
                   QT_OPENGL="desktop",LIBGL_ALWAYS_SOFTWARE="1",GALLIUM_DRIVER="llvmpipe",
                   LP_NUM_THREADS="2",LD_LIBRARY_PATH=str(sdk))
        log = work/"application.log"
        started = time.monotonic()
        with log.open("xb") as out:
            try:
                code = subprocess.run([binary,*test["args"]], cwd=work, env=env, timeout=test["timeout_seconds"],
                                      stdin=subprocess.DEVNULL,stdout=out,stderr=subprocess.STDOUT).returncode
            except subprocess.TimeoutExpired:
                code = None
        elapsed=round(time.monotonic()-started,3)
        counts=Counter()
        with log.open("r",encoding="utf-8",errors="replace") as src:
            for line in src:
                clean=line.rstrip("\n").replace(str(root),"<run>")
                clean=re.sub(r"(session|ranking|restart|ui|guard|filter)-[a-zA-Z0-9]{6}(?=[/\" ])",r"\1-<id>",clean)
                counts[clean]+=1
        result=dict(**test,exit=code,timeout=code is None,elapsed_seconds=elapsed,
                    bytes=log.stat().st_size,sha256=digest(log),lines=sum(counts.values()),
                    log_lines_with_counts=[[s,n] for s,n in counts.items()])
        save(work/"result.json",result)
        print(test["ordinal"], test["name"], "exit", code, elapsed,"seconds",result["lines"],"lines",
              len(counts),"unique",flush=True)
    if digest(binary)!=expected or digest(original)!=expected:
        raise ValueError("Application changed")
    print("Application unchanged",expected)

if __name__=="__main__":
    main()

