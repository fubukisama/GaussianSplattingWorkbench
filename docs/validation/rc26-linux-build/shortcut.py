#!/usr/bin/env python3
"""Check File > Import Model, Ctrl+E and the default PLY export on private Xvfb."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import time


def command(*args, check=True):
    return subprocess.run(args, text=True, capture_output=True, check=check, timeout=6).stdout.strip()


def wait_for(label, test, limit=8):
    deadline = time.monotonic() + limit
    while time.monotonic() < deadline:
        value = test()
        if value:
            return value
        time.sleep(.12)
    raise RuntimeError("Timed out waiting for " + label)


def check_window(app, work):
    model = work / "units.ply"
    # Same four points as the unit-conflict reproduction in the repository.
    data = b"""ply
format ascii 1.0
comment units cm
obj_info units m
element vertex 4
property double x
property double y
property double z
end_header
0 0 0
100 0 0
0 200 0
0 0 300
"""
    las_sample = os.environ.get("RC26_SYNTHETIC_LAS")
    if las_sample:
        # Use the format-3 synthetic file retained by the LAS driver.
        sample = Path(las_sample)
        if sample.name != "points-3.las" or sample.stat().st_size > 65536:
            raise ValueError("Expected the small LAS test fixture")
        model = work / "truncated.las"
        data = sample.read_bytes()[:-5]
    model.write_bytes(data)
    output = work / "units-exported.ply"
    with (work / "app.log").open("wb") as log:
        proc = subprocess.Popen([app, "--language", "en_US", "--theme", "light"],
                                 cwd=work, stdout=log, stderr=subprocess.STDOUT)
        def window(pattern):
            ids = command("xdotool", "search", "--onlyvisible", "--name", pattern, check=False)
            return ids.splitlines()[0] if ids else None
        def focus(w):
            command("xdotool", "windowfocus", "--sync", w)
        def keys(*seq):
            command("xdotool", "key", "--delay", "110", *seq)
        try:
            main = wait_for("Workbench", lambda: window("Untitled Project"))
            time.sleep(1)
            focus(main)
            keys("F10", "Down", "End", "Up", "Up", "Up", "Up", "Return")
            chooser = wait_for("Import Model", lambda: window("Import Model"))
            print("Import Model dialog visible", flush=True)
            focus(chooser)
            keys("ctrl+a")
            command("xdotool", "type", "--delay", "8", str(model))
            keys("Return")
            wait_for("file chooser to close", lambda: not window("Import Model"))
            time.sleep(1.4)
            if las_sample:
                alert = wait_for("malformed LAS prompt", lambda: window("^Cannot Import LAS/LAZ"))
                if os.environ.get("RC26_WAIT_ON_ALERT") == "1":
                    time.sleep(6)
                progress = window("^Import LAS/LAZ")
                print("Error visible, progress also visible", bool(progress), flush=True)
                for handle in (alert, progress):
                    if handle:
                        state = command("xprop", "-id", handle, "_NET_WM_STATE")
                        print(command("xdotool", "getwindowname", handle), state, flush=True)
                focus(alert)
                keys("Return")
                time.sleep(1)
                blocked = bool(window("^Cannot Import LAS/LAZ") and window("^Import LAS/LAZ"))
                print("Both still visible after Return on error", blocked, flush=True)
                if blocked:
                    focus(progress)
                    keys("Escape")
                    time.sleep(.6)
                    if window("^Cannot Import LAS/LAZ"):
                        focus(alert)
                        keys("Return")
                    wait_for("prompt to close", lambda: not window("^Cannot Import LAS/LAZ"))
                    print("Recovered via Esc on progress and dismissal of error", flush=True)
                    raise SystemExit(3)
                wait_for("prompt to close", lambda: not window("^Cannot Import LAS/LAZ"))
                print("PASS dismissed the error without extra intervention")
                return
            focus(main)
            keys("ctrl+e")
            export = wait_for("Export Model", lambda: window("Export Model"))
            print("Ctrl+E opened Export Model", flush=True)
            focus(export)
            time.sleep(.4)
            keys("Return")
            wait_for("exported PLY", lambda: output.exists() and output.stat().st_size > 120)
            contents = output.read_bytes()
            header, boundary, vertices = contents.partition(b"end_header\n")
            if (not boundary or not header.startswith(b"ply\n") or not vertices
                    or b"element vertex 4\n" not in header or model.read_bytes() != data or contents != data):
                raise RuntimeError("Exported PLY or source integrity check failed")
            print("PASS four vertices in header, identical export, input unchanged",
                  "size", len(contents), "SHA-256", hashlib.sha256(contents).hexdigest())
        except Exception:
            print(command("xwininfo", "-root", "-tree", check=False)[:1500], flush=True)
            if os.environ.get("CAPTURE_FAILURE") == "1":
                command("import", "-window", "root", str(work / "failure.png"), check=False)
            raise
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()


if __name__ == "__main__":
    app = Path(sys.argv[1]).resolve(strict=True)
    work = Path(sys.argv[2]).resolve()
    if len(sys.argv) == 3:
        work.mkdir(parents=True, exist_ok=False)
        env = {k: v for k, v in os.environ.items() if not k.startswith("GSW_")}
        for name in ("HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "TMPDIR",
                     "XDG_RUNTIME_DIR", "GSW_UNTITLED_ROOT"):
            directory = work / name
            directory.mkdir(mode=0o700)
            env[name] = str(directory)
        env.update(QT_QPA_PLATFORM="xcb", LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe",
                   GSW_USE_NON_NATIVE_DIALOGS="1")
        sys.exit(subprocess.call(["timeout", "-k", "3s", "55s", "xvfb-run", "-a",
                                  "-s", "-screen 0 1366x768x24 -nolisten tcp",
                                  sys.executable, __file__, app, work, "--private-display"], env=env))
    if len(sys.argv) == 4 and sys.argv[3] == "--private-display" and os.environ.get("XAUTHORITY","").startswith(str(work / "TMPDIR") + "/"):
        check_window(app, work)
    else:
        sys.exit("Use the two-argument form to start an isolated Xvfb display")
