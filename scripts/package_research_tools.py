# SPDX-License-Identifier: MIT
"""Pack a fixed Git snapshot or check an unpacked research CLI source kit.
生成指定版本的科研 CLI 源码包，或核对已解压的文件与依赖。
指定した Git 版の研究用 CLI ソースをまとめるか、展開したファイルと依存関係を確認します。
"""
import argparse
from hashlib import sha256
import importlib
import io
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import zipfile


ROOT = Path(__file__).resolve().parents[1]
SCHEMA = "gsw.research_cli_source/1"
QUICK = "docs/RESEARCH_TOOLS_QUICKSTART.zh-CN.md"
# Explicit repository-relative regular files only. No worktree traversal or globs.
FILES = """
COPYING
LICENSE
THIRD_PARTY_LICENSES.md
docs/CAMERA_SCALE_P1.md
docs/E57_STATIONS.md
docs/E57_STATION_PREFLIGHT.zh-CN.md
docs/GEOMETRY_COMPARISON.zh-CN.md
docs/LAS_COORDINATE_PRECISION.zh-CN.md
docs/LAS_POINT_CLOUDS.md
docs/LICENSING.md
docs/MEASUREMENT_RECORD_PREFLIGHT.zh-CN.md
docs/PLY_COORDINATE_PRECISION.zh-CN.md
docs/PTX_SCANS.md
docs/PTX_STATION_PREFLIGHT.zh-CN.md
docs/RC26_RESEARCH_TOOLS.zh-CN.md
docs/RESEARCH_TOOLS_QUICKSTART.zh-CN.md
docs/RESOURCE_RECORD_PREFLIGHT.zh-CN.md
docs/SCAN_PREFLIGHT.zh-CN.md
docs/SNAPSHOT_IDENTITY_AUDIT.zh-CN.md
docs/TRAINING_QUALITY.md
docs/bim-identity/README.zh-CN.md
docs/bim-identity/comparison.gltf
docs/bim-identity/mapping.json
docs/bim-identity/source.gltf
docs/examples/camera-scale-p1/record-preflight/observations.csv
docs/examples/camera-scale-p1/record-preflight/solution.json
native/LICENSE.md
native/backend/__init__.py
native/backend/atomic_file.py
native/backend/camera_dataset.py
native/backend/camera_scale_export.py
native/backend/geometry_evaluation.py
native/backend/model_scale_version.py
native/backend/scale_constraints.py
native/backend/tests/__init__.py
native/backend/tests/test_geometry_evaluation.py
native/tests/e57/README.md
native/tests/e57/stations.e57.zlib.b64
native/worker/camera_import.py
native/worker/geometry_evaluation.py
native/worker/image_quality_measurement.py
native/worker/test_image_quality_measurement.py
native/worker/training_configuration.py
native/worker/training_quality.py
native/worker/training_resource_policy.py
native/worker/training_step_profile.py
scripts/audit_bim_identity.py
scripts/audit_snapshot_identity.py
scripts/compare_geometry_reports.py
scripts/compare_training_quality.py
scripts/e57_station_preflight.py
scripts/las_coordinate_precision.py
scripts/measure_image_quality.py
scripts/measurement_record_preflight.py
scripts/package_research_tools.py
scripts/ply_coordinate_precision.py
scripts/preflight_resource_records.py
scripts/ptx_station_preflight.py
scripts/scan_preflight.py
scripts/test_audit_snapshot_identity.py
scripts/test_bim_identity.py
scripts/test_compare_geometry_reports.py
scripts/test_e57_station_preflight.py
scripts/test_las_coordinate_precision.py
scripts/test_measurement_record_preflight.py
scripts/test_package_research_tools.py
scripts/test_ply_coordinate_precision.py
scripts/test_preflight_resource_records.py
scripts/test_ptx_station_preflight.py
scripts/test_rc26_research_tools.py
scripts/test_scan_preflight.py
""".split()
DEPS = {"numpy": ("numpy", ["ply", "scan_preflight_ply", "image", "geometry"]),
        "Pillow": ("PIL.Image", ["image"]), "plyfile": ("plyfile", ["ply", "scan_preflight_ply", "geometry_fixtures"])}
STANDARD = ["scan_preflight_without_ply", "las_laz_header", "ptx", "e57_declarations", "scale_records", "bim_metadata",
            "resource_records", "snapshot_identity"]


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def validate_ids(commit, tree):
    for value in (commit, tree):
        require(isinstance(value, str) and re.fullmatch("[0-9a-f]{40}", value), "full_git_ids_required")


def git(*args):
    proc = subprocess.run(["git", "--no-replace-objects", *args], cwd=ROOT, input=b"",
                          capture_output=True, timeout=20, env=dict(os.environ, GIT_NO_LAZY_FETCH="1"))
    require(proc.returncode == 0, "local_git_object_unavailable")
    return proc.stdout


def snapshot(commit, tree):
    validate_ids(commit, tree)
    require(git("cat-file", "-t", commit) == b"commit\n", "expected_commit")
    require(git("rev-parse", "--verify", commit + "^{tree}").strip() == tree.encode(), "wrong_tree")
    entries = git("ls-tree", "-z", tree, "--", *FILES)
    blobs = {}
    for row in entries.rstrip(b"\0").split(b"\0"):
        meta, name = row.decode("utf-8").split("\t")
        mode, kind, oid = meta.split()
        require(name in FILES and mode == "100644" and kind == "blob", "unexpected_entry")
        blobs[name] = oid
    require(set(blobs) == set(FILES), "missing_source_file")
    return {path: git("cat-file", "blob", oid) for path, oid in blobs.items()}


def sums(data):
    return "".join(sha256(raw).hexdigest() + "  " + name + "\n"
                   for name, raw in sorted(data.items())).encode("ascii")


def archive(commit, tree):
    data = snapshot(commit, tree)
    data["README.zh-CN.md"] = data[QUICK]
    info = dict(schema=SCHEMA, commit=commit, tree=tree, standard_library=STANDARD,
                dependencies={name: uses for name, (_, uses) in DEPS.items()}, optional=["scipy"])
    data["SOURCE.json"] = (json.dumps(info, sort_keys=True, indent=2) + "\n").encode()
    data["SHA256SUMS"] = sums(data)
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, "w") as bundle:
        for path, raw in sorted(data.items()):
            item = zipfile.ZipInfo(path, date_time=(1980, 1, 1, 0, 0, 0))
            item.create_system, item.external_attr = 3, 0o100644 << 16
            bundle.writestr(item, raw, compress_type=zipfile.ZIP_DEFLATED, compresslevel=6)
    return stream.getvalue()


def check_files(root, commit=None, tree=None):
    # Do not open arbitrary paths from a supplied checksum file.
    data = {}
    for name in [*FILES, "README.zh-CN.md", "SOURCE.json", "SHA256SUMS"]:
        file = root / name
        require(file.resolve() == file and file.is_file(), "missing_or_linked_file: " + name)
        data[name] = file.read_bytes()
    saved = data.pop("SHA256SUMS")
    require(saved == sums(data) and data[QUICK] == data["README.zh-CN.md"], "checksum_mismatch")
    source = json.loads(data["SOURCE.json"])
    require(isinstance(source, dict) and source.get("schema") == SCHEMA, "unknown_source")
    validate_ids(source.get("commit"), source.get("tree"))
    if commit is not None or tree is not None:
        validate_ids(commit, tree)
        require((commit, tree) == (source["commit"], source["tree"]), "source_id_mismatch")
    return dict(commit=source["commit"], tree=source["tree"], files_checked=len(data),
                expected_ids_checked=commit is not None)


def missing_packages():
    missing = {}
    for name, (module, uses) in DEPS.items():
        try:
            importlib.import_module(module)
        except Exception:
            missing[name] = uses
    return missing


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="action", required=True)
    for action in ("pack", "check"):
        command = commands.add_parser(action)
        command.add_argument("--commit", required=action == "pack")
        command.add_argument("--tree", required=action == "pack")
        if action == "pack":
            command.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        if args.action == "pack":
            data = archive(args.commit, args.tree)
            with args.output.open("xb") as stream:
                stream.write(data)
            print(json.dumps(dict(commit=args.commit, tree=args.tree, zip_sha256=sha256(data).hexdigest())))
            return 0
        result = check_files(ROOT, args.commit, args.tree)
        missing = missing_packages()
        result.update(standard_library=STANDARD, missing_or_unusable=missing)
        print(json.dumps(result, sort_keys=True))
        if missing:
            print("Missing or unusable / 缺失或不可用 / 未導入または使用不可: " + ", ".join(missing)
                  + ". See README.zh-CN.md. Standard-library tools remain available.", file=sys.stderr)
            return 3
        return 0
    except FileExistsError:
        reason = "new_output_required"
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        reason = str(exc) if type(exc) is ValueError else "check_local_files_or_git"
    print("Check failed / 核对失败 / 確認失敗: " + reason, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
