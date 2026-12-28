"""Offline source and path inventory before manual Workbench handoff. No build or update."""
import argparse
import json
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import sys

# A file is a clue only. No package import, DLL load, setup script or compiler invocation.
QT = {name: (f"lib/cmake/Qt6{name}/Qt6{name}Config.cmake",)
      for name in ("", "Core", "Gui", "Widgets", "Concurrent", "OpenGL", "OpenGLWidgets", "Svg", "LinguistTools")}
QT["Qt6"] = QT.pop("")
QT.update(ninja=("bin/ninja.exe",), qwindows=("plugins/platforms/qwindows.dll",
          "lib/qt6/plugins/platforms/qwindows.dll"), deploy=("bin/windeployqt.exe",
          "bin/windeployqt6.exe", "lib/qt6/bin/windeployqt.exe"))
MARKERS = {
    "cmake": {"cmake": ("bin/cmake.exe", "cmake.exe"), "ctest": ("bin/ctest.exe", "ctest.exe")},
    "qt": QT,
    "codec": {
        "zlib": ("include/zlib.h",),
        "zlib_lib": ("lib/zlib.lib", "lib/zlibstatic.lib", "lib/z.lib"),
        "zstd": ("lib/cmake/zstd/zstdConfig.cmake", "lib/cmake/zstd/zstd-config.cmake",
                 "share/zstd/zstdConfig.cmake", "share/zstd/zstd-config.cmake"),
        "e57": ("lib/cmake/E57Format/E57FormatConfig.cmake", "share/libe57format/E57FormatConfig.cmake",
                "share/e57format/E57FormatConfig.cmake", "share/libe57format/e57format-config.cmake"),
    },
    "msvc": {"cl": ("cl.exe",), "link": ("link.exe",)},
    "vs_tools": {"developer_shell": ("VsDevCmd.bat",)},
    "python": {"python": ("python.exe",), **{
        name: ("Lib/site-packages/" + name + "/__init__.py", "Lib/site-packages/" + name + ".py")
        for name in ("numpy", "PIL", "plyfile", "trimesh", "moderngl", "glcontext")}},
}
NOTICES = {
    "zh_CN": "遇到阻塞请保留原件并停止更新。文件存在仅供手动核对。构建、安装和日常快捷方式启动均未验证。",
    "ja_JP": "保留時は原本を残し、更新を止めてください。ファイルの存在は確認の手掛かりです。ビルド、インストール、普段のショートカットからの起動は未確認です。",
    "en_US": "On hold, keep originals and stop the update. File presence is a clue only. Build, installation and normal shortcut launch remain unverified.",
}
MANUAL = [
    "Keep the originals. Verify backups and a rollback plan on this PC before any separate change.",
    "In the intended trusted x64 developer shell check: cmake --version, ctest --version, ninja --version, cl",
    "Check Qt >= 6.8, CMake >= 3.24, E57Format >= 3.2, ZLIB and zstd with a separate clean configure.",
    "Check the intended QA interpreter with python -I -B --version and scripts/requirements-native-checks.txt.",
    "After a separately approved isolated build: ctest --test-dir <new-build> -N, then review and run selected tests.",
    "After authorized deployment compare shortcut, running EXE path and Get-FileHash -Algorithm SHA256 <exe>.",
    "Test viewport, multi-model loading, Ctrl+E, desktop paste, cancel/retry and reopen on disposable copies.",
]


class Parser(argparse.ArgumentParser):
    def error(self, message):
        self.exit(2, "Invalid arguments. See --help.\n")


def plain(path, directory):
    try:
        info = path.lstat()
    except OSError:
        return False
    return not (getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT) and (
        stat.S_ISDIR(info.st_mode) if directory else stat.S_ISREG(info.st_mode))


def local_root(path):
    return (path.is_absolute() and not str(path).startswith(("//", "\\\\")) and ".." not in path.parts
            and all(plain(p, True) for p in (*reversed(path.parents), path)))


def marker(root, relative):
    for part in Path(relative).parts[:-1]:
        root /= part
        if not plain(root, True):
            return False
    return plain(root / Path(relative).name, False)


def inspect_source(args, result):
    root, git = args.repo, args.git
    if not local_root(root) or not plain(root / ".git", True):
        raise ValueError("ordinary_root_required")
    if not local_root(git.parent) or git.name.lower() not in ("git", "git.exe") or not plain(git, False):
        raise ValueError("explicit_git_required")
    env = {k: os.environ[k] for k in ("SYSTEMROOT", "WINDIR", "PATH") if k in os.environ}
    env.update(GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull, GIT_TERMINAL_PROMPT="0",
               GIT_ALLOW_PROTOCOL="", GIT_ATTR_NOSYSTEM="1", LC_ALL="C")
    cmd = [str(git), "--no-optional-locks", "--no-lazy-fetch", "--no-replace-objects", "--no-pager",
           "-c", "core.fsmonitor=false", "-c", "core.untrackedCache=false", "-c", "gc.auto=0",
           "-c", "core.hooksPath=" + os.devnull, "-C", str(root)]

    def read(*parts, config=False):
        p = subprocess.run([*cmd, *parts], env=env, cwd=git.parent, timeout=30,
                           stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if config and p.returncode == 1:
            return b""
        if p.returncode or p.stderr:
            raise ValueError("git_check_incomplete")
        return p.stdout

    # Only ordinary trusted local repositories. Unsupported layouts remain unverified.
    if any(os.path.lexists(root / ".git" / f) for f in (
            "MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "rebase-apply", "rebase-merge",
            "sequencer", "index.lock", "shallow", "objects/info/alternates", "info/grafts")):
        raise ValueError("incomplete_history_or_operation")
    if read("config", "--local", "--no-includes", "--name-only", "--get-regexp",
            r"^(include(if)?\.|filter\.|core\.(worktree|attributesfile|excludesfile|sparsecheckout)$|extensions\.)",
            config=True):
        raise ValueError("nonstandard_git_configuration")
    if read("rev-parse", "--show-prefix").strip():
        raise ValueError("ordinary_root_required")
    version = re.fullmatch(rb"git version ([0-9][a-zA-Z0-9.-]+)", read("version").strip())
    if not version:
        raise ValueError("git_version_unknown")
    result["git_version"] = version[1].decode("ascii")

    def head():
        ids = read("rev-parse", "--verify", "HEAD^{commit}").strip(), read(
            "rev-parse", "--verify", "HEAD^{tree}").strip()
        if not all(re.fullmatch(b"[0-9a-f]{40}", v) for v in ids):
            raise ValueError("unknown_head")
        return [v.decode("ascii") for v in ids]

    commit, tree = head()
    result.update(commit=commit, tree=tree)
    flags = result["blockers"]
    if commit != args.commit:
        flags.append("commit_mismatch")
    if tree != args.tree:
        flags.append("tree_mismatch")
    entries = read("ls-files", "--stage", "-v", "-z").split(b"\0")
    if any(line and (line[:1].islower() or line.startswith((b"S ", b"H 160000 "))) for line in entries):
        raise ValueError("incomplete_index_visibility")
    status = read("status", "--porcelain=v2", "--branch", "--ahead-behind", "--no-renames",
                  "--ignore-submodules=all", "--untracked-files=normal", "-z").split(b"\0")
    headers = [s for s in status if s.startswith(b"# ")]
    if head() != [commit, tree] or b"# branch.oid " + commit.encode() not in headers:
        raise ValueError("head_changed")
    state = "detached" if b"# branch.head (detached)" in headers else "no_upstream"
    if any(s.startswith(b"# branch.upstream ") for s in headers):
        state = "upstream_unknown"
        for s in headers:
            m = re.fullmatch(rb"# branch.ab \+([0-9]+) -([0-9]+)", s)
            if m:
                ahead, behind = map(int, m.groups())
                result.update(ahead=ahead, behind=behind)
                state = ("diverged" if ahead and behind else "ahead" if ahead else
                         "behind" if behind else "aligned_local_snapshot")
        if state != "aligned_local_snapshot":
            flags.append(state)
    dirty = any(s and not s.startswith(b"# ") for s in status)
    result.update(tracking=state, worktree="dirty" if dirty else "clean")
    if dirty:
        flags.append("local_changes")
    if not all(marker(root, p) for p in ("native/CMakeLists.txt", "scripts/build_native.ps1",
                                          "scripts/requirements-native-checks.txt")):
        flags.append("missing_native_inputs")


def main():
    ap = Parser(description=__doc__, allow_abbrev=False)
    ap.add_argument("--slot", required=True, choices=("A", "B"))
    ap.add_argument("--repo", required=True, type=Path, help="Absolute trusted checkout root")
    ap.add_argument("--git", required=True, type=Path, help="Absolute trusted Git executable")
    for key in ("commit", "tree"):
        ap.add_argument("--" + key, required=True, help="Full expected 40-digit hex ID")
    for key in MARKERS:
        ap.add_argument("--" + key.replace("_", "-"), type=Path, help="Absolute local prefix, markers only")
    args = ap.parse_args()
    result = dict(schema="gsw.windows_handoff_preflight/1", slot=args.slot, platform=sys.platform,
                  runner_python=".".join(map(str, sys.version_info[:3])), runner_bits=8*struct.calcsize("P"),
                  automatic_update=False, deployment="not_verified", build="not_verified",
                  gui_gpu_training="not_verified", remote_checked=False, worktree="unknown",
                  tracking="unknown", blockers=[], file_markers={}, notices=NOTICES, manual_checks=MANUAL)
    if not all(re.fullmatch("[0-9a-fA-F]{40}", s) for s in (args.commit, args.tree)):
        result["blockers"].append("invalid_pin")
    else:
        args.commit, args.tree = args.commit.lower(), args.tree.lower()
        result.update(expected_commit=args.commit, expected_tree=args.tree)
        try:
            inspect_source(args, result)
        except ValueError as exc:
            reason = str(exc)
            result["blockers"].append(reason if re.fullmatch("[a-z_]+", reason) else "source_unknown")
        except (OSError, subprocess.SubprocessError):
            result["blockers"].append("git_unavailable_or_timeout")
    for name, group in MARKERS.items():
        prefix = getattr(args, name)
        if prefix is None:
            values = "not_supplied"
        elif not local_root(prefix):
            values = "missing_or_unsupported"
        else:
            values = {k: ("file_only" if any(marker(prefix, f) for f in paths)
                          else "missing_or_unreadable") for k, paths in group.items()}
        result["file_markers"][name] = values
    result["missing_groups"] = [k for k, v in result["file_markers"].items()
                                if not isinstance(v, dict) or set(v.values()) != {"file_only"}]
    code = 2 if result["blockers"] else 3 if result["missing_groups"] else 0
    result["status"] = {0: "manual_review_only", 2: "source_hold", 3: "dependency_hold"}[code]
    print(json.dumps(result, ensure_ascii=True, sort_keys=True))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
