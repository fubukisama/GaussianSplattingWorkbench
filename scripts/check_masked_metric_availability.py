# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Optional per-metric diagnostics for a pinned RC97 plan. Never issue a comparison score."""
from contextlib import ExitStack
import json
import os
from pathlib import Path
import sys
import tempfile

from PIL import Image

from native.backend import camera_dataset
from native.worker import image_quality_measurement as quality
from scripts import check_colmap_validity_masks as masks
from scripts import check_masked_image_evidence as fixed
from scripts.check_colmap_validity_masks import Invalid, require


HOLD = {
    "en": "Check coverage by metric. Null SSIM is unknown. Training independence is unverified. No ranking.",
    "zh-CN": "请逐项核对可测数。SSIM 为空表示未知。训练独立性未核实，不排名。",
    "ja": "指標ごとの測定件数を確認してください。SSIM の null は不明です。学習からの独立性は未確認で、順位は付けません。",
}
MISSING_WINDOW = ("no_complete_ssim_window", "below_ssim_minimum")


def _snapshot(stack, path, digest, size, mode):
    # RC95 has already checked this exact digest, encoding, orientation and grid.
    directory = os.environ.get("TMPDIR") or os.environ.get("TEMP") or os.environ.get("TMP")
    stream = stack.enter_context(tempfile.TemporaryFile(mode="w+b", dir=directory))
    require(quality._hash(path, copy_to=stream) == digest, "measurement_binding")
    stream.seek(0)
    image = stack.enter_context(Image.open(stream))
    require(image.mode == mode and image.size == size and max(size) <= 32768
            and image.getexif().get(274, 1) == 1, "measurement_grid")
    return image


def _pixels(ref, pred, mask, expected, reason):
    """The v1 evaluator's tile order and channel normalization, only for absent SSIM support."""
    import numpy as np
    w, h = ref.size
    dx, dy = quality.TILE_WIDTH, quality.TILE_HEIGHT
    error, count = 0.0, 0
    for y in range(0, h, dy):
        for x in range(0, w, dx):
            box = (x, y, min(w, x+dx), min(h, y+dy))
            delta = (quality._rgb_tile(ref, box, np) - quality._rgb_tile(pred, box, np)) ** 2
            if mask is not None:
                delta = delta[np.asarray(mask.crop(box)) > 0]
            error += float(delta.sum(dtype=np.float64))
            count += delta.size // 3
    require(count == expected and count > 0, "invalid_pixel_count")
    mse = error / (3 * count)
    return dict(valid_pixels=count, valid_channels=3*count, ssim_windows=0, ssim_reason=reason,
                metrics=dict(mse=mse, psnr=quality._psnr(mse), ssim=None))


def _supplement(item, view, source, row, root, directory):
    """Rebind every file. Do not recover general measurement errors or guess any missing row."""
    import numpy as np
    sid = view["source_image_id"]
    require(all(row[k] == view[k] for k in ("source_image_id", "split", "image_sha256", "mask_sha256"))
            and row["prediction_sha256"] == item["prediction_sha256"], "measurement_binding")
    files = [(masks.selected(root, source["image_path"]), view["image_sha256"], "RGB"),
             (masks.selected(directory, row["prediction_path"]), item["prediction_sha256"], "RGB"),
             (masks.selected(root, source["mask_path"]), view["mask_sha256"], "L")]
    require(len({fixed.file_key(p) for p, _, _ in files}) == 3, "shared_file")
    w, h = size = view["width"], view["height"]
    reason = item["reason"]
    with ExitStack() as stack:
        ref, pred, mask = [_snapshot(stack, p, digest, size, mode) for p, digest, mode in files]
        whole = item["whole"]
        if min(size) < 11:
            require(reason == "below_ssim_minimum" and whole is None, "unexpected_support")
            whole = _pixels(ref, pred, None, w*h, reason)
        else:
            require(reason == "no_complete_ssim_window" and whole is not None, "unexpected_support")
            # Recheck the pinned mask, including windows crossing a tile boundary.
            for y in range(0, h-10, quality.TILE_HEIGHT):
                for x in range(0, w-10, quality.TILE_WIDTH):
                    box = (x, y, min(w, x+quality.TILE_WIDTH+10), min(h, y+quality.TILE_HEIGHT+10))
                    valid = np.asarray(mask.crop(box)) > 0
                    require(not quality._valid_ssim_windows(valid, np).any(), "unexpected_support")
        masked = _pixels(ref, pred, mask, view["valid_pixels"], reason)
    require(all(quality._hash(p) == digest for p, digest, _ in files), "input_changed")
    return dict(source_image_id=sid, prediction_sha256=item["prediction_sha256"],
                whole=whole, masked=masked, reason=None)


def _coverage(rows, views):
    """Count each planned view once even when checking several methods together."""
    result = {}
    for scope in fixed.SCOPES:
        planned_channels = 3 * sum(v["valid_pixels"] if scope == "masked" else v["width"]*v["height"]
                                   for v in views)
        result[scope] = {}
        for key in ("mse", "psnr", "ssim"):
            denominator = "ssim_windows" if key == "ssim" else "valid_channels"
            units = []
            for group in rows:
                if all(r[scope] and r[scope]["metrics"][key] is not None for r in group):
                    counts = {r[scope][denominator] for r in group}
                    require(len(counts) == 1, "different_support")
                    units.append(counts.pop())
            count = dict(planned=len(views), evaluable=len(units), complete=len(units) == len(views))
            count[denominator] = sum(units)
            if key != "ssim":
                count["planned_channels"] = planned_channels
            result[scope][key] = count
    return result


def check(root, mapping, expected_version, split, methods, predictions):
    import numpy as np
    import PIL
    base = fixed.check(root, mapping, expected_version, split, methods, predictions)
    plan, pin = base["plan"], base["plan_sha256"]
    views = plan["views"]
    spec, mapping_hash = masks.read_map(mapping)
    rows, pred_hash = fixed.read_predictions(predictions, pin, methods, {v["source_image_id"] for v in views})
    require(mapping_hash == plan["mapping_sha256"] and pred_hash == base["predictions_sha256"], "manifest_changed")
    sources = {s["source_image_id"]: s for s in spec["views"]}
    output = {}
    for method in methods:
        scored = []
        for view, item in zip(views, base["methods"][method]["views"], strict=True):
            sid = view["source_image_id"]
            require(sid == item["source_image_id"], "measurement_binding")
            if item["reason"] in MISSING_WINDOW:
                item = _supplement(item, view, sources[sid], rows[method, sid], root.resolve(),
                                   predictions.parent.resolve())
            scored.append(item)
        output[method] = dict(views=scored, coverage=_coverage([[r] for r in scored], views))
    common = _coverage(list(zip(*(m["views"] for m in output.values()), strict=True)), views)
    require(camera_dataset._hash(predictions) == pred_hash and camera_dataset._hash(mapping) == mapping_hash,
            "manifest_changed")
    return dict(plan=plan, plan_sha256=pin, predictions_sha256=pred_hash, planned_views=len(views),
                planned_pairs=base["planned_pairs"], supplement_sha256=camera_dataset._hash(Path(__file__)),
                input=quality.PROTOCOL["input"], peak=1, color_transform=quality.PROTOCOL["color_transform"],
                icc_conversion=quality.PROTOCOL["icc_conversion"], runtime=dict(numpy=np.__version__, pillow=PIL.__version__),
                methods=output, common=common)


def main(argv=None):
    parser = masks.Parser(allow_abbrev=False, description="Read-only / 只读核对 / 読み取り専用",
        epilog="3 = HOLD / 暂缓 / 保留, 2 = rejected / 拒绝 / 却下")
    for option in ("root", "mapping", "predictions"):
        parser.add_argument("--" + option, action="append", type=Path, required=True)
    parser.add_argument("--expected-version", action="append", required=True, metavar="RC95_SHA256")
    parser.add_argument("--split", action="append", required=True, choices=("val", "test"))
    parser.add_argument("--method", action="append", required=True, dest="methods", metavar="ID")
    flags = dict(schema="gsw.masked_metric_availability/1", held_out_verified=False, training_admitted=False,
                 fair_scoring_admitted=False, camera_crop="unverified", lpips=None)
    try:
        args = vars(parser.parse_args(argv))
        methods = args.pop("methods")
        require(all(len(v) == 1 for v in args.values()), "repeated_option")
        data = check(methods=methods, **{k: v[0] for k, v in args.items()})
        report = dict(flags, **data, status="hold", message=HOLD)
        code = 3
    except fixed.ERRORS as exc:
        reason = str(exc) if isinstance(exc, Invalid) else getattr(exc, "code", "invalid_input")
        report = dict(flags, status="rejected", code=reason, message=fixed.REJECT)
        code = 2
    sys.stdout.buffer.write((json.dumps(report, ensure_ascii=False, sort_keys=True, allow_nan=False) + "\n").encode())
    return code


if __name__ == "__main__":
    raise SystemExit(main())
