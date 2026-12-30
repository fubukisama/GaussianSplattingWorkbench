"""Run with the trusted QA interpreter itself: python -I -B -S check_isolated_python.py.

Only use a trusted environment, including its installed packages and site hooks.
No repository import, interpreter discovery, package installation or GPU checks.
"""
import sys

if __name__ == "__main__" and not (
        sys.flags.isolated and sys.flags.dont_write_bytecode and sys.flags.no_site):
    print('{"error":"require_isolated_launcher_I_B_S"}')
    raise SystemExit(2)

import json
import os
import re
import subprocess


CORE = {"numpy": "numpy", "Pillow": "PIL.Image", "plyfile": "plyfile"}
# Additional entries in requirements-native-checks.txt, outside the core photo probe.
EXTRA = {"trimesh": "trimesh", "moderngl": "moderngl", "glcontext": "glcontext"}

# Start with site enabled in the selected interpreter, but without user site,
# repository, working directory, or inherited Python search paths.
PROBE = r"""
import importlib
from importlib import metadata, util
import json
import site
import sys


def probe(package, module):
    if not sys.flags.isolated or site.ENABLE_USER_SITE:
        return "isolation_failed", None
    root = module.split(".")[0]
    if util.find_spec(root) is None:
        return "missing", None
    try:
        dist = metadata.distribution(package)
    except metadata.PackageNotFoundError:
        return "unrecorded", None
    # Don't import a loose same-named module in place of the installed package.
    files = {str(dist.locate_file(f)) for f in dist.files or ()}
    for name in dict.fromkeys((root, module)):
        spec = util.find_spec(name)
        if spec is None or spec.origin not in files:
            return "unrecorded", None
    try:
        importlib.import_module(module)
    except Exception:
        return "import_failed", dist.version
    return "imported", dist.version


print(json.dumps(probe(*sys.argv[1:])))
"""


def check(package, module):
    # Preserve the venv executable path, even when it is a symlink to base Python.
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("PYTHON")}
    try:
        child = subprocess.run(
            [sys.executable, "-I", "-B", "-c", PROBE, package, module],
            cwd=os.path.dirname(sys.executable), env=env, timeout=20, check=True,
            stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        status, version = json.loads(child.stdout)
        if status not in ("imported", "missing", "unrecorded", "import_failed", "isolation_failed"):
            raise ValueError
        # Never echo diagnostics, paths or arbitrary version strings from the child.
        if not isinstance(version, str) or not re.fullmatch(r"[0-9]{1,8}(?:\.[0-9]{1,8}){1,3}", version):
            version = None
    except subprocess.TimeoutExpired:
        status, version = "timeout", None
    except (OSError, ValueError, TypeError, subprocess.SubprocessError):
        status, version = "probe_failed", None
    return {"module": module, "status": status, "version": version}


def main():
    if len(sys.argv) != 1 or not os.path.isabs(sys.executable):
        print('{"error":"run_with_selected_python_and_no_arguments"}')
        return 2
    core = {k: check(k, v) for k, v in CORE.items()}
    extra = {k: check(k, v) for k, v in EXTRA.items()}
    passed = all(entry["status"] == "imported" for entry in core.values())
    print(json.dumps({
        "schema": "gsw.isolated_python_imports/1",
        "python": ".".join(map(str, sys.version_info[:3])),
        "core": core, "additional_qa": extra, "core_imports_ok": passed,
    }, sort_keys=True))
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
