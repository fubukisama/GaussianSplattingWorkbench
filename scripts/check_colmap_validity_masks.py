"""Read-only check of an explicitly mapped COLMAP pixel grid. No training entry point."""
import argparse
from hashlib import sha256
from io import BytesIO, StringIO
import json
from pathlib import Path
import sys

from PIL import Image

from native.backend import camera_dataset as cameras
from native.backend.camera_admission import admit_locked_dataset
from native.worker import camera_import
from native.worker.image_quality_measurement import MAX_IMAGE_PIXELS, _verify_png_snapshot


SCHEMA = "gsw.colmap_validity_masks/1"
HOLD = {
    "en": "Mapping checked. Keep training and scoring on hold. The import does not apply these masks.",
    "zh-CN": "映射核对完成。普通导入不会应用这些掩膜，请暂缓训练与计分。",
    "ja": "対応を照合しました。通常のインポートではマスクが適用されません。学習と採点は保留してください。",
}
REJECT = {
    "en": "Check the error code and the original export. No mask was applied.",
    "zh-CN": "请按错误代码核对原始导出文件。未应用掩膜。",
    "ja": "エラーコードと元の出力を確認してください。マスクは適用されていません。",
}


class Invalid(ValueError):
    pass


def require(condition, code):
    if not condition:
        raise Invalid(code)


def selected(root, name):
    require(isinstance(name, str) and Path(name).as_posix() == name, "invalid_path")
    path = camera_import._reference(root, name)
    for part in Path(name).parts:
        root = root / part
        require(not camera_import._reparse(root), "linked_input")
    require(path.is_file(), "missing_file")
    return path


def read_map(path):
    require(path.is_file() and not camera_import._reparse(path), "missing_mapping")
    length = path.stat().st_size
    require(length <= 16 * 1024 * 1024, "mapping_too_large")
    with path.open("rb") as stream:
        raw = stream.read(length + 1)
    require(len(raw) == length, "mapping_changed")
    mapping = cameras._read_json(path, text_source=StringIO(raw.decode("utf-8-sig")))
    require(set(mapping) == {"schema", "alignment", "model", "cameras_sha256", "images_sha256", "views"}
            and mapping["schema"] == SCHEMA and mapping["alignment"] == "same_decoded_grid"
            and isinstance(mapping["views"], list) and mapping["views"], "invalid_mapping")
    return mapping, sha256(raw).hexdigest()


def check_pixels(path, digest, size, *, mask):
    # Decode exactly the bytes hashed. No alpha composition, resampling or EXIF rotation.
    length = path.stat().st_size
    require(length <= 128 * 1024 * 1024, "image_too_large")
    with path.open("rb") as stream:
        raw = stream.read(length + 1)
    require(len(raw) == length, "image_changed")
    require(sha256(raw).hexdigest() == digest, "mask_hash" if mask else "photo_hash")
    snapshot = BytesIO(raw)
    _verify_png_snapshot(snapshot, None)
    snapshot.seek(0)
    with Image.open(snapshot) as image:
        require(image.size == size, "wrong_size")
        require(image.width * image.height <= MAX_IMAGE_PIXELS, "image_too_large")
        require(getattr(image, "n_frames", 1) == 1 and "transparency" not in image.info
                and image.getexif().get(274, 1) == 1, "ambiguous_grid")
        if mask:
            require(image.format == "PNG" and image.mode == "L" and raw[24:26] == bytes((8, 0)),
                    "expected_gray8_png")
            histogram = image.histogram()
            require(histogram[0] + histogram[255] == image.width * image.height, "nonbinary_mask")
            require(histogram[255] > 0, "no_valid_pixels")
            return histogram[255]
        require(image.mode == "RGB" and ((image.format == "JPEG" and image.bits == 8)
                or (image.format == "PNG" and raw[24:26] == bytes((8, 2)))), "expected_rgb8")
        image.load()


def check_managed(root, data):
    # Only inspect this explicitly selected copy. Never dereference historical source paths.
    path = selected(root, cameras.MANIFEST_NAME)
    original = cameras._read_json(path)
    require(original == data, "managed_dataset_mismatch")
    identity = data["data_identity"]
    for view in data["views"]:
        selected(root, view["image_path"])
    if data["initialization"].get("path"):
        selected(root, data["initialization"]["path"])
    admit_locked_dataset(path, expected_identity=identity)
    metadata = cameras._read_json(selected(root, "source/metadata_manifest.json"))
    require(metadata.get("kind") == "fixed_camera_dataset" and metadata.get("dataIdentity") == identity
            and metadata.get("posePolicy") == "locked", "managed_receipt_mismatch")
    info = cameras._read_json(selected(root, "camera_dataset_info.json"))
    require(info == metadata.get("cameraDatasetInfo") and info.get("dataIdentity") == identity
            and info.get("splits") == data["splits"] and info.get("posePolicy") == "locked",
            "managed_summary_mismatch")
    files = metadata.get("files")
    require(isinstance(files, list) and len(files) == len(data["views"]), "managed_receipt_mismatch")
    for row, view in zip(files, data["views"]):
        require(isinstance(row, dict) and row.get("kind") == "image" and row.get("archiveMode") == "copy"
                and row.get("relativePath") == row.get("trainingPath") == view["image_path"]
                and row.get("viewId") == view["view_id"] and row.get("split") == view["split"]
                and row.get("sha256") == view["sha256"], "managed_receipt_mismatch")
    for item in data["source"]["files"]:
        archived = "source/camera_input/" + item["path"]
        sources = metadata.get("cameraSources")
        require(isinstance(sources, list) and all(isinstance(s, dict) for s in sources)
                and [s for s in sources if s.get("path") == item["path"]] == [dict(item, archivePath=archived)],
                "managed_receipt_mismatch")
        require(cameras._hash(selected(root, archived)) == item["sha256"], "managed_calibration_mismatch")
    return cameras._hash(path)


def check(root, mapping, expected_version=None, managed_root=None):
    root, mapping = Path(root), Path(mapping)
    require(root.is_dir() and not camera_import._reparse(root), "invalid_root")
    root = root.resolve()
    if managed_root is not None:
        require(expected_version is not None, "expected_version_required")
        managed = Path(managed_root)
        require(managed.is_dir() and not camera_import._reparse(managed), "invalid_managed_root")
        managed = managed.resolve()
        require(not (root.is_relative_to(managed) or managed.is_relative_to(root)
                     or mapping.resolve().is_relative_to(managed)), "source_copy_overlap")
    spec, map_hash = read_map(mapping)
    model = selected(root, spec["model"])
    require(model.name in ("cameras.txt", "cameras.bin"), "select_cameras_file")
    require(cameras.camera_dataset_root(model, "colmap") == root, "wrong_model_root")
    poses = selected(root, model.with_name("images" + model.suffix).relative_to(root).as_posix())
    require(cameras._hash(model) == spec["cameras_sha256"]
            and cameras._hash(poses) == spec["images_sha256"], "calibration_hash")
    entries, claims, identities = {}, {}, set()
    for row in spec["views"]:
        require(isinstance(row, dict) and set(row) == {"image_path", "source_image_id", "image_sha256",
                "split", "mask_path", "mask_sha256"}, "invalid_view")
        name, mask_name = row["image_path"], row["mask_path"]
        require(isinstance(name, str) and name.startswith("images/") and isinstance(mask_name, str)
                and row["split"] in ("train", "val", "test"), "invalid_view")
        for relative in (name, mask_name):
            camera_import._claim_output(claims, relative, "duplicate_or_ambiguous_path")
            stat = selected(root, relative).stat()
            if stat.st_ino:
                key = (stat.st_dev, stat.st_ino)
                require(key not in identities, "duplicate_file")
                identities.add(key)
        entries[name] = row

    data = cameras.load_camera_dataset(model, adapter="colmap", options={
        "pose_policy": "locked", "split_by_path": {key: v["split"] for key, v in entries.items()}})
    require([item["sha256"] for item in data["source"]["files"]]
            == [spec["cameras_sha256"], spec["images_sha256"]], "calibration_hash")
    require(set(entries) == {v["image_path"] for v in data["views"]}, "view_set_mismatch")
    require(not any(w["code"] == "camera_cross_split_duplicate_content" for w in data["warnings"]),
            "cross_split_duplicate")
    results = []
    for view in data["views"]:
        row = entries[view["image_path"]]
        require(row["source_image_id"] == view["source_image_id"] and row["split"] == view["split"],
                "view_binding")
        require(row["image_sha256"] == view["sha256"], "photo_hash")
        size = view["width"], view["height"]
        check_pixels(root / view["image_path"], view["sha256"], size, mask=False)
        count = check_pixels(root / row["mask_path"], row["mask_sha256"], size, mask=True)
        results.append(dict(view_id=view["view_id"], source_image_id=view["source_image_id"],
                            split=view["split"], width=size[0], height=size[1],
                            image_sha256=view["sha256"], mask_sha256=row["mask_sha256"],
                            valid_pixels=count, invalid_pixels=size[0]*size[1]-count))

    evidence = dict(schema="gsw.colmap_validity_check/1", data_identity=data["data_identity"],
                    mapping_sha256=map_hash, cameras_sha256=spec["cameras_sha256"],
                    images_sha256=spec["images_sha256"], alignment=spec["alignment"], views=results)
    version = sha256(json.dumps(evidence, sort_keys=True, separators=(",", ":")).encode()).hexdigest()
    require(expected_version is None or expected_version == version, "version_mismatch")
    manifest_hash = check_managed(managed, data) if managed_root is not None else None
    require(cameras._hash(mapping) == map_hash, "mapping_changed")
    for row in entries.values():
        for key in ("image", "mask"):
            require(cameras._hash(selected(root, row[key + "_path"])) == row[key + "_sha256"],
                    "input_changed")
    return dict(evidence, version=version, managed_manifest_sha256=manifest_hash)


class Parser(argparse.ArgumentParser):
    def error(self, message):
        raise Invalid("invalid_arguments")


def main(argv=None):
    parser = Parser(allow_abbrev=False,
        description="Read-only / 只读核对 / 読み取り専用",
        epilog="3 = HOLD (checked / 核对通过，暂缓 / 照合済み、保留), 2 = rejected / 拒绝 / 却下")
    parser.add_argument("--root", action="append", required=True, type=Path, metavar="COLMAP_ROOT")
    parser.add_argument("--mapping", action="append", required=True, type=Path, metavar="JSON")
    parser.add_argument("--expected-version", action="append", metavar="SHA256")
    parser.add_argument("--managed-root", action="append", type=Path, metavar="EXISTING_COPY")
    common = dict(training_admitted=False, fair_scoring_admitted=False, masks_applied=False)
    try:
        args = parser.parse_args(argv)
        require(all(len(v) == 1 for v in vars(args).values() if v), "repeated_option")
        selected_args = {k: v[0] if v else None for k, v in vars(args).items()}
        report = dict(check(**selected_args), **common, status="hold", message=HOLD)
        code = 3
    except (OSError, ValueError, RuntimeError, Image.DecompressionBombError, SyntaxError, OverflowError) as exc:
        reason = str(exc) if isinstance(exc, Invalid) else getattr(exc, "code", "invalid_input")
        report = dict(common, status="rejected", code=reason, message=REJECT)
        code = 2
    sys.stdout.buffer.write((json.dumps(report, ensure_ascii=False, sort_keys=True) + "\n").encode("utf-8"))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
