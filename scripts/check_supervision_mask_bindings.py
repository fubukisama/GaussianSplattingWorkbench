# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Compare original-grid training masks to a separately reviewed, pinned receipt."""
import argparse
from hashlib import sha256
import json
import math
from pathlib import Path
import re
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PIL import Image
from native.backend.camera_admission import admit_locked_dataset
from native.backend.camera_dataset import CameraDatasetError
from native.worker import quality_supervision as qs


HOLD = {
    "en": "Bindings match the supplied declaration. Keep training and scoring on hold.",
    "zh-CN": "绑定与所给声明一致。请暂缓训练与计分。",
    "ja": "指定された申告と対応が一致しました。学習と採点は保留してください。",
}
REJECT = {
    "en": "Review the original export and independent receipt. No mask was applied.",
    "zh-CN": "请核对原始导出和独立保存的记录。未应用掩膜。",
    "ja": "元の出力と別途保存した記録を確認してください。マスクは適用されていません。",
}
LIMITS = {
    "en": "Verify receipt origin, crop, resize, pixel alignment and the source of invalid labels manually.",
    "zh-CN": "请人工核实记录来源、裁剪、缩放、像素对齐和无效标签的依据。",
    "ja": "記録の出所、切り抜き、拡縮、画素の対応と無効ラベルの根拠を人手で確認してください。",
}
JSON_LIMIT = 16 * 1024 * 1024
PIN_FIELDS = {"view_id", "image_sha256", "width", "height", "K", "mask_sha256", "labels"}


class Rejected(ValueError):
    def __init__(self, code, **details):
        super().__init__(code)
        self.code, self.details = code, details


def require(condition, code, **details):
    if not condition:
        raise Rejected(code, **details)


def digest(value):
    return isinstance(value, str) and re.fullmatch(r"[0-9a-f]{64}", value) is not None


def read_json(path, expected=None):
    data = qs._read_bytes(path, JSON_LIMIT, None)
    actual = sha256(data).hexdigest()
    require(expected is None or actual == expected, "receipt_hash_mismatch")
    obj = json.loads(data.decode("utf-8"), object_pairs_hook=qs._json_object)
    require(isinstance(obj, dict) and isinstance(obj.get("views"), list), "invalid_document")
    return obj, actual


def reviewed_views(receipt):
    require(set(receipt) == {"schema", "dataset_identity", "pixel_coordinates", "views"}
            and receipt["schema"] == "gsw.reviewed_mask_bindings/1"
            and receipt["pixel_coordinates"] == "pixel_border"
            and digest(receipt["dataset_identity"]) and receipt["views"], "invalid_receipt")
    reviewed = {}
    for i, pin in enumerate(receipt["views"]):
        require(isinstance(pin, dict) and set(pin) == PIN_FIELDS, "invalid_receipt_view", index=i)
        key, k, labels = pin["view_id"], pin["K"], pin["labels"]
        require(isinstance(key, str) and 0 < len(key) <= 256 and key not in reviewed
                and digest(pin["image_sha256"]) and digest(pin["mask_sha256"])
                and all(type(n) is int and n > 0 for n in (pin["width"], pin["height"]))
                and isinstance(k, list) and len(k) == 3
                and all(isinstance(row, list) and len(row) == 3
                        and all(type(x) in (int, float) and math.isfinite(x) for x in row) for row in k)
                and isinstance(labels, dict) and set(labels) == {"foreground", "background", "invalid"}
                and all(type(v) is int and 0 <= v <= 255 for v in labels.values())
                and len(set(labels.values())) == 3, "invalid_receipt_view", index=i)
        reviewed[key] = pin
    return reviewed


def check(dataset, supervision, receipt, expected_receipt_sha256):
    require(digest(expected_receipt_sha256), "expected_receipt_hash_required")
    review, receipt_hash = read_json(receipt, expected_receipt_sha256)
    pins = reviewed_views(review)
    identity = review["dataset_identity"]
    data = admit_locked_dataset(dataset, expected_identity=identity)["dataset"]
    train = {v["view_id"]: v for v in data["views"] if v["split"] == "train"}
    require(pins.keys() == train.keys(), "receipt_members_mismatch",
            missing=sorted(train.keys() - pins.keys()), extra=sorted(pins.keys() - train.keys()))

    # Deliberately use only the original grid. No resolution selection, pose solve or training startup.
    keys = ("view_id", "split", "sha256", "width", "height", "K")
    contract = {"input_data_identity": identity, "splits": data["splits"],
                "views": [{k: view[k] for k in keys} for view in data["views"]]}
    manifest, manifest_hash = read_json(supervision)
    for i, row in enumerate(manifest["views"]):
        require(isinstance(row, dict) and isinstance(row.get("mask"), dict), "mask_required", index=i)
        require("registration" not in row and "weights" not in row["mask"],
                "unreviewed_registration_or_weights", index=i)

    # Use the real decoder, including all of its image, membership, geometry and mask guards.
    provider = qs.load_supervision(supervision, contract, kind="mask")
    # Bind this separate JSON read to exactly what the provider decoded.
    require(provider.identity == qs._digest(dict(manifest=manifest, camera_contract=contract,
            kind="mask", unit_to_training_scale=None, scale_evidence_identity=None)), "manifest_changed")
    differences = []
    for row in manifest["views"]:
        key = row["view_id"]
        camera, mask = train[key], row["mask"]
        _, k = qs._geometry(row, camera)
        actual = dict(image_sha256=row["image_sha256"], width=camera["width"], height=camera["height"],
                      K=k.tolist(), mask_sha256=mask["sha256"], labels=mask["labels"])
        fields = {field for field in actual if pins[key][field] != actual[field]}
        if actual["K"] != camera["K"]:
            fields.add("K")
        if fields:
            differences.append(dict(view_id=key, fields=sorted(fields)))
    require(not differences, "binding_mismatch", differences=differences)

    # Detect stale input on a second read. This cannot make the filesystem an atomic snapshot.
    admit_locked_dataset(dataset, expected_identity=identity)
    for row in manifest["views"]:
        qs._verify_assets(supervision.parent, row["mask"], None)
    require(sha256(qs._read_bytes(supervision, JSON_LIMIT, None)).hexdigest() == manifest_hash,
            "manifest_changed")
    require(sha256(qs._read_bytes(receipt, JSON_LIMIT, None)).hexdigest() == receipt_hash,
            "receipt_changed")
    return dict(dataset_identity=identity, receipt_sha256=receipt_hash, supervision_sha256=manifest_hash,
                train_views=len(train), counts=provider.report["counts"])


class Parser(argparse.ArgumentParser):
    def error(self, message):
        raise Rejected("invalid_arguments")


def main(argv=None):
    parser = Parser(allow_abbrev=False, description="Read only / 只读核对 / 読み取り専用",
                    epilog="3 = HOLD / 暂缓 / 保留, 2 = rejected / 拒绝 / 却下")
    for name in ("dataset", "supervision", "receipt"):
        parser.add_argument("--" + name, type=Path, action="append", required=True, metavar="ABSOLUTE_PATH")
    parser.add_argument("--expected-receipt-sha256", action="append", required=True, metavar="SHA256")
    common = dict(schema="gsw.mask_binding_check/1", scope="original_grid_train_masks",
                  training_admitted=False, fair_scoring_admitted=False, masks_applied=False,
                  depth_checked=False, provenance_verified=False, manual_review=LIMITS)
    try:
        parsed = vars(parser.parse_args(argv))
        require(all(len(v) == 1 for v in parsed.values()), "repeated_option")
        args = {k: v[0] for k, v in parsed.items()}
        require(all(v.is_absolute() for v in args.values() if isinstance(v, Path)), "absolute_path_required")
        report = dict(common, **check(**args), status="hold", bindings_match=True, message=HOLD)
        code = 3
    except (Rejected, CameraDatasetError, qs.SupervisionError) as exc:
        report = dict(common, status="rejected", code=exc.code, message=REJECT, **getattr(exc, "details", {}))
        code = 2
    except (ValueError, OSError, TypeError, KeyError, OverflowError, RuntimeError,
            Image.DecompressionBombError, SyntaxError):
        report = dict(common, status="rejected", code="invalid_input", message=REJECT)
        code = 2
    sys.stdout.buffer.write((json.dumps(report, ensure_ascii=False, sort_keys=True) + "\n").encode("utf-8"))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
