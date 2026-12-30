# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Read-only per-view diagnostics for an entire pinned RC95 split. No admission or ranking."""
from hashlib import sha256
from io import StringIO
import json
from pathlib import Path
import re
import sys

from PIL import Image

from native.backend import camera_dataset
from native.worker import camera_import, image_quality_measurement as quality
from scripts import check_colmap_validity_masks as masks
from scripts.check_colmap_validity_masks import Invalid, require


HOLD = {
    "en": "Check the fixed plan and missing rows. Training independence is unverified. No ranking.",
    "zh-CN": "请检查固定计划和缺测行。训练独立性未核实，不排名。",
    "ja": "固定計画の照合です。対象数と欠測行を確認してください。学習からの独立性は未確認で、順位は付けません。",
}
REJECT = {
    "en": "Check the input and the pinned plan. No scores issued.",
    "zh-CN": "请核对输入和固定计划。未出具分数。",
    "ja": "入力と固定計画を確認してください。スコアは出力されていません。",
}
SCOPES = ("whole", "masked")
ERRORS = (OSError, ValueError, RuntimeError, Image.DecompressionBombError, SyntaxError, OverflowError, ImportError)


def file_key(path):
    info = path.stat()
    return (info.st_dev, info.st_ino) if info.st_ino else path.resolve()


def read_predictions(path, plan_sha, methods, ids):
    require(path.is_file() and not camera_import._reparse(path), "missing_predictions")
    with path.open("rb") as stream:
        raw = stream.read(quality.MAX_REPORT_BYTES + 1)
    require(len(raw) <= quality.MAX_REPORT_BYTES, "predictions_too_large")
    data = camera_dataset._read_json(path, text_source=StringIO(raw.decode("utf-8-sig")))
    require(set(data) == {"schema", "plan_sha256", "rows"} and data["schema"] == "gsw.masked_predictions/1"
            and isinstance(data["rows"], list), "invalid_predictions")
    require(data["plan_sha256"] == plan_sha, "plan_mismatch")
    rows, claims = {}, {}
    for row in data["rows"]:
        require(isinstance(row, dict) and set(row) == {"method", "source_image_id", "split", "image_sha256",
                "mask_sha256", "prediction_path", "prediction_sha256"} and all(
                isinstance(v, str) for v in row.values()), "invalid_prediction")
        key = row["method"], row["source_image_id"]
        require(key[0] in methods and key[1] in ids, "unplanned_prediction")
        require(key not in rows, "duplicate_prediction")
        camera_import._claim_output(claims, row["prediction_path"], "duplicate_or_ambiguous_prediction_path")
        rows[key] = row
    return rows, sha256(raw).hexdigest()


def measure(view, reference, prediction, mask, digest):
    pair = dict(id=view["view_id"], reference=str(reference), render=str(prediction))
    if mask is not None:
        pair["mask"] = str(mask)
    report = quality.measure_image_quality(dict(version=1, split="unverified", views=[pair]))
    evidence = report["evidence"]
    row, = evidence["views"]
    pixels = view["valid_pixels"] if mask else view["width"] * view["height"]
    require(row["reference_sha256"] == view["image_sha256"] and row["render_sha256"] == digest
            and row["mask_sha256"] == (view["mask_sha256"] if mask else None)
            and (row["width"], row["height"]) == (view["width"], view["height"])
            and row["valid_pixels"] == pixels and row["valid_channels"] == 3 * pixels
            and not evidence["held_out_verified"], "measurement_binding")
    # The original measurement includes absolute paths. Export only the bounded numerical evidence.
    return {k: row[k] for k in ("valid_pixels", "valid_channels", "ssim_windows", "metrics")}, evidence["protocol"]


def score(row, view, source, root, directory, used, result):
    """Keep a missing row in place. A shared file or a changed measurement invalidates the whole run."""
    entry = dict(whole=None, masked=None, reason=None)
    if row is None:
        return dict(entry, reason="missing_prediction")
    for key in ("split", "image_sha256", "mask_sha256"):
        if row[key] != view[key]:
            return dict(entry, reason=key + "_mismatch")
    digest = row["prediction_sha256"]
    if not quality._valid_digest(digest):
        return dict(entry, reason="invalid_prediction_sha256")
    entry["prediction_sha256"] = digest
    try:
        prediction = masks.selected(directory, row["prediction_path"])
        key = file_key(prediction)
        require(key not in used, "shared_file")
        used.add(key)
        size = view["width"], view["height"]
        masks.check_pixels(prediction, digest, size, mask=False)
        if min(size) < 11:
            return dict(entry, reason="below_ssim_minimum")
        reference = masks.selected(root, source["image_path"])
        mask = masks.selected(root, source["mask_path"])
        for scope, selected in zip(SCOPES, (None, mask)):
            values, protocol = measure(view, reference, prediction, selected, digest)
            require(result.setdefault("protocol", protocol) == protocol, "protocol_changed")
            entry[scope] = values
    except Invalid as error:
        if str(error) in ("shared_file", "measurement_binding", "protocol_changed"):
            raise
        entry["reason"] = "prediction_sha256_mismatch" if str(error) == "photo_hash" else str(error)
    except ERRORS as error:
        if str(error) == "Image mask has no valid pixels or no complete valid 11x11 SSIM windows":
            entry["reason"] = "no_complete_ssim_window"
        else:
            entry["reason"] = "measurement_failed" if entry["whole"] else "unreadable_or_unsupported_pair"
    return entry


def coverage(rows):
    counts = {}
    for scope in SCOPES:
        n = sum(all(entry[scope] is not None for entry in entries) for entries in rows)
        counts[scope] = dict(planned=len(rows), evaluable=n, complete=n == len(rows))
    return counts


def check(root, mapping, expected_version, split, methods, predictions=None):
    require(2 <= len(methods) and len(set(s.lower() for s in methods)) == len(methods)
            and all(re.fullmatch(r"[A-Za-z][A-Za-z0-9_-]{0,47}", s) for s in methods), "invalid_methods")
    require(split in ("val", "test"), "invalid_split")
    require(quality._valid_digest(expected_version), "expected_version_required")
    evidence = masks.check(root, mapping, expected_version)
    root = root.resolve()
    views = [v for v in evidence["views"] if v["split"] == split]
    require(views, "empty_split")
    require(len(views) * len(methods) <= 4096, "too_many_pairs")
    plan = dict(schema="gsw.masked_view_plan/1", version=evidence["version"], split=split, methods=methods,
                views=views, mapping_sha256=evidence["mapping_sha256"], data_identity=evidence["data_identity"],
                bridge_sha256=camera_dataset._hash(Path(__file__)),
                evaluator_sha256=camera_dataset._hash(Path(quality.__file__)),
                preflight_sha256=camera_dataset._hash(Path(masks.__file__)))
    pin = sha256(json.dumps(plan, sort_keys=True, separators=(",", ":")).encode()).hexdigest()
    result = dict(plan=plan, plan_sha256=pin, planned_views=len(views), planned_pairs=len(views)*len(methods))
    if predictions is None:
        return dict(result, phase="plan")
    spec, mapping_sha = masks.read_map(mapping)
    require(mapping_sha == plan["mapping_sha256"], "mapping_changed")
    sources = {v["source_image_id"]: v for v in spec["views"]}
    used = {file_key(masks.selected(root, v[key])) for v in sources.values() for key in ("image_path", "mask_path")}
    rows, digest = read_predictions(predictions, pin, methods, {v["source_image_id"] for v in views})
    per_method = {}
    for method in methods:
        scores = []
        for view in views:
            sid = view["source_image_id"]
            item = score(rows.get((method, sid)), view, sources[sid], root, predictions.parent.resolve(), used, result)
            scores.append(dict(item, source_image_id=sid))
        per_method[method] = dict(views=scores, coverage=coverage([[r] for r in scores]))
    aligned = list(zip(*(v["views"] for v in per_method.values())))
    common = coverage(aligned)
    common["views"] = [
        dict(source_image_id=view["source_image_id"],
             whole=all(entry["whole"] is not None for entry in entries),
             masked=all(entry["masked"] is not None for entry in entries),
             missing={name: entry["reason"] for name, entry in zip(methods, entries) if entry["reason"]})
        for view, entries in zip(views, aligned)
    ]
    require(camera_dataset._hash(predictions) == digest and camera_dataset._hash(mapping) == mapping_sha,
            "manifest_changed")
    return dict(result, phase="diagnostics", predictions_sha256=digest, methods=per_method, common=common)


def main(argv=None):
    parser = masks.Parser(allow_abbrev=False, description="Read-only / 只读核对 / 読み取り専用",
        epilog="3 = HOLD / 暂缓 / 保留, 2 = rejected / 拒绝 / 却下")
    for option in ("root", "mapping", "predictions"):
        parser.add_argument("--" + option, action="append", type=Path, required=option != "predictions")
    parser.add_argument("--expected-version", action="append", required=True, metavar="RC95_SHA256")
    parser.add_argument("--split", action="append", required=True, choices=("val", "test"))
    parser.add_argument("--method", action="append", required=True, dest="methods", metavar="ID")
    flags = dict(schema="gsw.masked_image_evidence/1", held_out_verified=False, training_admitted=False,
                 fair_scoring_admitted=False, camera_crop="unverified", lpips=None)
    try:
        args = vars(parser.parse_args(argv))
        methods = args.pop("methods")
        require(all(len(v) == 1 for v in args.values() if v), "repeated_option")
        result = check(methods=methods, **{k: v[0] for k, v in args.items() if v})
        report = dict(flags, **result, status="hold", message=HOLD)
        code = 3
    except ERRORS as exc:
        reason = str(exc) if isinstance(exc, Invalid) else getattr(exc, "code", "invalid_input")
        report = dict(flags, status="rejected", code=reason, message=REJECT)
        code = 2
    sys.stdout.buffer.write((json.dumps(report, ensure_ascii=False, sort_keys=True, allow_nan=False) + "\n").encode())
    return code


if __name__ == "__main__":
    raise SystemExit(main())
