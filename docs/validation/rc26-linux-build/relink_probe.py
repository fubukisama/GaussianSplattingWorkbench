#!/usr/bin/env python3
"""Relink one opt-in QA executable from a clean, trusted RC26 Ninja build.

Use a fresh output directory for each case. No file in the RC26 checkout
or its build directory is modified by this script. The compiler and linker
arguments come from the existing GCC/Ninja build, which must be trusted.
"""
import argparse
import hashlib
from pathlib import Path
import shlex
import subprocess

BASE = "a31f9bbcc05b48abb639d8768d6861ca0ab2be2f"
PHOTO = "98760b703c7c58805d5b7328331f48f34a392405"
REVIEW = "native/src/ReconstructionReviewSmokeTest.cpp"


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=("photo", "scan"))
    parser.add_argument("source", type=Path)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--e57-include", type=Path, help="directory with E57SimpleWriter.h for the scan driver")
    args = parser.parse_args()
    root, build, out = (p.resolve() for p in (args.source, args.build, args.output))

    def git(*command):
        return subprocess.check_output(["git", "-C", root, *command])

    require(git("rev-parse", "HEAD").decode().strip() == BASE, "Expected the original RC26 commit")
    require(not git("status", "--porcelain"), "Source checkout has edits")
    require(not any(out.is_relative_to(p) for p in (root, build)), "Use a separate QA directory")
    executable = build / "Gaussian Scene Workbench"
    digest = hashlib.sha256(executable.read_bytes()).digest()
    commands = subprocess.check_output(
        ["ninja", "-C", build, "-t", "commands", "GaussianSceneWorkbench"], text=True
    ).splitlines()
    original = root / (REVIEW if args.case == "photo" else "native/src/main.cpp")
    compile_cmd, = [shlex.split(c) for c in commands if c.endswith(" -c " + str(original))]
    link = shlex.split(commands[-1])
    require(link[:2] == [":", "&&"] and link[-2:] == ["&&", ":"], "Unexpected Ninja link rule")
    link = link[2:-2]
    require(link[0] == compile_cmd[0] and Path(link[0]).name == "c++", "Expected GCC C++ commands")
    require(link[link.index("-o") + 1] == executable.name, "Unexpected link target")
    old_obj = compile_cmd[compile_cmd.index("-o") + 1]
    require(link.count(old_obj) == 1, "Expected one original object")
    if args.case == "photo":
        require(git("rev-parse", PHOTO + "^").decode().strip() == BASE, "Wrong test parent")
        changed = git("diff", "--name-only", BASE, PHOTO, "--", "native").decode().splitlines()
        require(changed == [REVIEW], "Unexpected native diff")
        test_source = out / "ReconstructionReviewSmokeTest.cpp"
        test_data = git("show", PHOTO + ":" + REVIEW)
    else:
        test_source = root / "native/tests/ScanImportUiTests.cpp"
        include = args.e57_include
        require(include and (include / "E57SimpleWriter.h").is_file(), "Supply --e57-include")
        compile_cmd[1:1] = ["-isystem", str(include.resolve())]
        require(any("libE57Format.so" in x for x in link), "Expected E57Format on the link line")
    out.mkdir(parents=True, exist_ok=False)
    if args.case == "photo":
        test_source.write_bytes(test_data)
    new_obj = str(out / "probe.o")
    for flag, value in (("-c", str(test_source)), ("-o", new_obj), ("-MT", new_obj), ("-MF", new_obj + ".d")):
        compile_cmd[compile_cmd.index(flag) + 1] = value
    link[link.index(old_obj)] = new_obj
    link[link.index("-o") + 1] = str(out / "probe")
    link = [("-Wl,--dependency-file=" + str(out / "link.d"))
            if arg.startswith("-Wl,--dependency-file=") else arg for arg in link]
    for command in (compile_cmd, link):
        subprocess.run(command, cwd=build, check=True, timeout=90)
    require(hashlib.sha256(executable.read_bytes()).digest() == digest, "Original executable changed")
    print("One-object QA relink complete. Original executable SHA-256 unchanged.")


if __name__ == "__main__":
    main()
