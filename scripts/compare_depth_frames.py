"""Opt-in, non-destructive comparison of two native rendered-depth products.

Preview only by default. Apply or restore the original pair in a fresh
directory with the reviewed plan SHA-256. See GENERAL_RECONSTRUCTION.md.
默认仅预览。核对计划摘要后，在新目录应用变换或恢复原件。
既定はプレビューのみ。計画のハッシュを確認後、新規フォルダーに変換結果または元の点群を保存します。
"""

import argparse
import hashlib
import io
import json
import math
import os
from pathlib import Path
import re
import shutil
import sys
import uuid

import numpy as np

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native.backend import camera_dataset, camera_scale_export as export
from native.backend.atomic_file import atomic_sibling_directory
from native.backend.gs_geometry import (GsGeometryError, MAXIMUM_METADATA_BYTES, _no_links,
                                        file_sha256, geometry_coordinates, json_sha256)

_FRAMES = ("source", "canonical", "training")
_SEMANTICS = "appearance_proxy_not_material_boundary"
_DEFINITIONS = {"3dgs": "expected_camera_z_gaussian_center_attribute_alpha_compositing",
                "2dgs": "expected_camera_z_surfel_ray_intersection_alpha_compositing"}


def require(condition, code):
    if not condition:
        raise GsGeometryError("depth_pair_" + code)


def metadata(path):
    _no_links(path)
    require(path.is_file(), "metadata_missing")
    # Parse exactly the bytes bound to the plan, including on a racing change.
    with path.open("rb") as stream:
        data = stream.read(MAXIMUM_METADATA_BYTES + 1)
    require(len(data) <= MAXIMUM_METADATA_BYTES, "metadata_size")
    value = camera_dataset._read_json(path, text_source=io.StringIO(data.decode("utf-8-sig")))
    return value, hashlib.sha256(data).hexdigest()


def check_xyz(path, count, expected):
    # The worker has one specific layout. Reject additional attributes, elements,
    # auxiliary material references, partial records and nonfinite coordinates.
    _no_links(path)
    require(type(count) is int and 0 < count <= 2**32 - 1, "bad_point_count")
    header = ("ply\nformat binary_little_endian 1.0\ncomment gsw rendered_depth_appearance_proxy\n"
              "element vertex %d\nproperty double x\nproperty double y\nproperty double z\nend_header\n"
              % count).encode("ascii")
    require(path.is_file() and path.stat().st_size == len(header) + 24 * count, "xyz_size")
    digest = hashlib.sha256(header)
    first = None
    with path.open("rb") as stream:
        require(stream.read(len(header)) == header, "xyz_only")
        for block in iter(lambda: stream.read(24 * 65536), b""):
            require(len(block) % 24 == 0 and np.isfinite(np.frombuffer(block, "<f8")).all(), "bad_xyz")
            if first is None:
                first = np.frombuffer(block, "<f8", count=3).tolist()
            digest.update(block)
    require(first is not None and digest.hexdigest() == expected, "ply_hash")
    return first


def read_product(path):
    require(path.is_absolute() and path.name == "manifest.json" and ".." not in path.parts, "manifest_path")
    manifest, manifest_hash = metadata(path)
    for suffix in (".prj", ".quality.json", ".cameras.json"):
        extra = path.with_name("point_cloud" + suffix)
        _no_links(extra)
        require(not extra.exists(), "additional_metadata")
    require(manifest["schema"] == "gsw.gs_geometry/1" and manifest["status"] == "completed" and
            manifest["surface_semantics"] == _SEMANTICS and manifest["model_geometry_accuracy"] == "not_measured",
            "incomplete_product")
    source, geometry = manifest["source"], manifest["geometry"]
    contract, identity = source["training_camera_contract"], source["input_data_identity"]
    backend, hashes = source["backend"], source["hashes"]
    require(backend in _DEFINITIONS and backend == contract["backend"] and
            identity == contract["input_data_identity"] and re.fullmatch("[0-9a-f]{64}", identity) and
            type(source["iteration"]) is int and source["iteration"] > 0 and
            all(re.fullmatch("[0-9a-f]{64}", hashes[k]) for k in
                ("ply", "sidecar", "training_camera_contract", "prepared_manifest")) and
            contract["views"] and contract["splits"]["train"] and
            source["split_sha256"] == json_sha256(contract["splits"]), "identity")
    frame = geometry["frame"]
    require(frame in _FRAMES and manifest["request"]["coordinate_mode"] == frame and
            manifest["request"]["schema"] == "gsw.gs_geometry_request/1" and
            manifest["request"]["iteration"] == source["iteration"] and
            source["config_sha256"] == json_sha256(manifest["request"]), "request")
    scale = contract["scale"]
    require(scale["status"] == "source_declared" and scale["source_unit"] in ("mm", "cm", "m") and
            scale["meters_per_unit"] is not None and scale["canonical_unit"] == "m" and
            bool(scale["evidence"]), "declared_metric_required")
    camera_dataset._scale(scale)
    for name in ("source_to_canonical", "canonical_to_training"):
        transform = contract["transforms"][name]
        # The general camera reader permits some omitted identity defaults.
        # This command accepts only a complete, explicitly executed chain.
        require(type(transform["version"]) is int and transform["version"] == 1 and
                {"s", "R", "t", "inverse"} <= transform.keys() and
                isinstance(transform["inverse"], dict) and transform["applied"] is True, "incomplete_chain")
        camera_dataset.invert_sim3(transform)
        r = np.asarray(transform["R"], dtype=np.float64)
        require(np.allclose(r.T @ r, np.eye(3), rtol=0, atol=1e-12) and
                abs(np.linalg.det(r) - 1.) <= 1e-12, "rotation")
    # Rebuild the actual worker frame id, forward/inverse, units and applied
    # state. Exact JSON digests distinguish boolean flags from 0/1.
    expected = geometry_coordinates(contract, frame)
    expected["transform"]["applied"] = True
    require(json_sha256(manifest["frames"]) == json_sha256(expected), "coordinate_chain")
    train_views = [v for v in contract["views"] if v["split"] == "train"]
    executed = {v["view_id"]: v for v in contract["loaded_cameras"]}
    require(len(train_views) == len(manifest["views"]) and
            [v["view_id"] for v in train_views] == contract["splits"]["train"], "view_ids")
    for view, actual in zip(train_views, manifest["views"]):
        require(actual["split"] == "train" and actual["view_id"] == view["view_id"] and
                actual["training_c2w_opencv"] == view["training_c2w_opencv"] and
                actual["K"] == view["training_K"] and actual["image_size"] == view["training_size"] and
                actual["executed_camera"] == executed[view["view_id"]] and
                actual["depth_definition"] == _DEFINITIONS[backend], "view_contract")
    fields = {k: expected[k] for k in ("frame", "frame_id", "unit", "meters_per_unit", "scale_status")}
    require(all(geometry[k] == v and type(geometry[k]) is type(v) for k, v in fields.items()), "frame")
    require(set(geometry) == set(fields) | {"path", "kind", "surface_semantics", "fusion", "coordinate_sidecar",
                                             "point_count", "sha256"}, "geometry_schema")
    require(geometry["path"] == "point_cloud.ply" and geometry["kind"] == "depth_point_cloud" and
            geometry["surface_semantics"] == _SEMANTICS and geometry["fusion"] == "none", "not_depth_xyz")
    side, side_hash = metadata(path.with_name("point_cloud.camera-scale.json"))
    require(geometry["coordinate_sidecar"] == {"path": "point_cloud.camera-scale.json", "sha256": side_hash},
            "sidecar_hash")
    count, digest = geometry["point_count"], geometry["sha256"]
    # This is deliberately the *original* depth format only. A previously
    # derived v2/v3 export or a sidecar with conflicting overrides cannot enter.
    original = dict(schema="gsw.coordinate_export/1", success=True, coordinate_mode=frame,
                    input_frame="training", output_frame=frame, output_unit=expected["unit"],
                    meters_per_unit=expected["meters_per_unit"], scale_status=scale["status"],
                    scale_evidence=scale["evidence"], input_sha256=hashes["ply"],
                    input_metadata_sha256=hashes["sidecar"], ply_sha256=digest, output_sha256=digest,
                    vertex_count=count, gaussian_dimensions=0, applied_transform=expected["transform"],
                    input_data_identity=identity, training_contract=contract, geometry_kind="depth_point_cloud",
                    depth_definition=_DEFINITIONS[backend], fusion="none", surface_semantics=_SEMANTICS,
                    model_geometry_accuracy="not_measured", original_training_model_retained=True)
    require(json_sha256(side) == json_sha256(original), "sidecar_contract")
    # A very large origin can expose a binary64 disagreement between the
    # extraction and v3 export calculations. Require both unmodified checks at
    # preview time, including for the reference, without relaxing tolerances.
    export._geometry_provenance(side, contract, digest, side_hash, frame, expected["unit"])
    first = check_xyz(path.with_name("point_cloud.ply"), count, digest)
    fields.update(first_xyz=first, manifest_sha256=manifest_hash, metadata_sha256=side_hash, ply_sha256=digest,
                  point_count=count, extraction_applied=True)
    return fields, side, hashes, source["iteration"]


def preview(layer, reference, target):
    a, record, hashes, iteration = read_product(layer)
    b, other, other_hashes, other_iteration = read_product(reference)
    require(b["frame"] == target, "wrong_target")
    require(a["frame"] != target, "already_in_target")
    contract = record["training_contract"]
    require(record["input_data_identity"] == other["input_data_identity"], "different_data")
    require(json_sha256(contract) == json_sha256(other["training_contract"]) and
            hashes == other_hashes and iteration == other_iteration, "different_contract")
    # Compute from the current file frame, not from training or a viewport TRS.
    transform, unit, frame = export._output_transform(record, target)
    require((unit, frame) == (b["unit"], target) and
            math.isclose(transform["s"], a["meters_per_unit"] / b["meters_per_unit"], rel_tol=1e-12),
            "unit_mismatch")
    camera_dataset.invert_sim3(transform)
    # The underlying exporter treats an isolated sub-threshold rotation as
    # identity. Never advertise a non-identity transform it would skip.
    rotation = np.asarray(transform["R"])
    require(transform["s"] != 1. or any(transform["t"]) or np.array_equal(rotation, np.eye(3)) or
            not np.allclose(rotation, np.eye(3), rtol=0., atol=1e-12), "rotation_below_export_threshold")
    transform["applied"] = False
    mapped = camera_dataset.apply_sim3(transform, [a["first_xyz"]])[0]
    return dict(schema="gsw.depth_pair_plan/1", layer=a, reference=b, transform=transform,
                first_mapped_xyz=mapped, backend=contract["backend"],
                input_data_identity=record["input_data_identity"],
                training_contract_sha256=json_sha256(contract), training_files=hashes, iteration=iteration,
                chain=contract["transforms"], scale_evidence=contract["scale"]["evidence"],
                surface_semantics=_SEMANTICS, model_geometry_accuracy="not_measured")


def project(plan, paths):
    # The first and active object is the chosen reference. The existing viewport
    # already maps verified frames. Keep edits independent and never add a TRS.
    identity = dict(translation=[0, 0, 0], rotation=[1, 0, 0, 0], scale=[1, 1, 1])
    key = "gsw:depth_pair:" + json_sha256(plan) + ":"
    objects = [dict(id=str(uuid.uuid5(uuid.NAMESPACE_URL, key + role)), path=path.name,
                    visible=role != "original" or "mapped" not in paths,
                    vertexCount=plan["reference" if role == "reference" else "layer"]["point_count"],
                    transform=identity) for role, path in paths.items()]
    return dict(application="Gaussian Scene Workbench", schemaVersion=1, projectName="comparison",
                rootPath="comparison.files", scenePath=objects[0]["path"], sceneTransform=identity,
                sceneCollection=dict(activeId=objects[0]["id"], objects=objects))


def write_json(path, value):
    with path.open("x", encoding="utf-8") as stream:
        json.dump(value, stream, ensure_ascii=False, allow_nan=False, indent=2)
        stream.write("\n")


def publish(plan, layer, reference, output, restore):
    require(output.is_absolute() and ".." not in output.parts, "output_path")
    _no_links(output)
    require(not output.exists() and output.parent.is_dir(), "fresh_output_required")
    require(all(p.parent.resolve() not in output.resolve().parents for p in (layer, reference)), "source_overlap")
    target = plan["reference"]["frame"]
    with atomic_sibling_directory(output) as stage:
        data = stage / "comparison.files"
        data.mkdir()
        paths = {"reference": data / ("reference-" + target + ".ply"),
                 "original": data / ("original-" + plan["layer"]["frame"] + ".ply")}
        files = {}
        for role, manifest, spec in (("reference", reference, plan["reference"]), ("original", layer, plan["layer"])):
            files[manifest] = spec["manifest_sha256"]
            for suffix, key in ((".ply", "ply_sha256"), (".camera-scale.json", "metadata_sha256")):
                source = manifest.with_name("point_cloud" + suffix)
                destination = paths[role].with_suffix(suffix)
                _no_links(source)
                shutil.copyfile(source, destination)
                require(file_sha256(destination) == spec[key], "source_changed")
                files[source] = spec[key]
        result = dict(restored_original=restore, applied=not restore)
        if not restore:
            paths["mapped"] = data / ("mapped-" + target + ".ply")
            report = export.export_recorded_ply(paths["original"], paths["mapped"], mode=target,
                                                representation="point_cloud")
            checked = export.inspect_coordinate_metadata(paths["mapped"])
            require(checked["current_frame"] == target and checked["current_unit"] == plan["reference"]["unit"] and
                    checked["model_sha256"] == report["ply_sha256"] and
                    report["applied_transform"] == dict(plan["transform"], applied=True) and
                    report["vertex_count"] == plan["layer"]["point_count"] and
                    len(report["export_operations"]) == 1 and not report["physical_scale_modified"], "export_mismatch")
            result.update(applied_transform=report["applied_transform"], mapped_sha256=checked["model_sha256"],
                          mapped_metadata_sha256=checked["metadata_sha256"])
        write_json(data / "application.json", dict(plan=plan, plan_sha256=json_sha256(plan), **result))
        write_json(stage / "comparison.gsw.json", project(plan, paths))
        for path, digest in files.items():
            _no_links(path)
            require(file_sha256(path) == digest, "source_changed")
        _no_links(output)
        require(not output.exists(), "fresh_output_required")
        os.rename(stage, output)
    return dict(project=str(output / "comparison.gsw.json"), **result)


def main():
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--layer", type=Path, required=True, metavar="manifest.json")
    parser.add_argument("--reference", type=Path, required=True, metavar="manifest.json")
    parser.add_argument("--target-frame", required=True, choices=_FRAMES)
    operation = parser.add_mutually_exclusive_group()
    operation.add_argument("--apply", metavar="PLAN_SHA256")
    operation.add_argument("--restore-original", metavar="PLAN_SHA256")
    parser.add_argument("--output-directory", type=Path)
    args = parser.parse_args()
    try:
        confirmed = args.apply if args.apply is not None else args.restore_original
        require((confirmed is None) == (args.output_directory is None), "operation_and_output_required")
        plan = preview(args.layer, args.reference, args.target_frame)
        digest = json_sha256(plan)
        result = dict(success=True, applied=False, plan_sha256=digest, plan=plan)
        if confirmed is not None:
            require(confirmed == digest, "plan_changed")
            result.update(publish(plan, args.layer, args.reference, args.output_directory,
                                  restore=args.restore_original is not None))
        print(json.dumps(result, ensure_ascii=False, allow_nan=False, indent=2))
        return 0
    except (ValueError, OSError, KeyError, TypeError, AttributeError, ArithmeticError, RecursionError, MemoryError) as exc:
        print(json.dumps(dict(success=False, applied=False, code=getattr(exc, "code", "depth_pair_unavailable"),
                              field=str(exc) if isinstance(exc, KeyError) else None)))
        return 2


if __name__ == "__main__":
    sys.exit(main())
