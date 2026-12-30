# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Pool one complete RC100 method and scope offline. Exit 3 = hold, 2 = refused."""
import argparse
from hashlib import sha256
import json
import math
from pathlib import Path

from native.worker import image_quality_measurement as quality
from scripts.compare_training_quality import _read


HOLD = {"en": "Single-method diagnostic only. Review the mask and views independently.",
        "zh-CN": "仅供单个方法诊断，请独立复核掩码和视图。",
        "ja": "単一手法の診断用です。マスクとビューを別途確認してください。"}
REJECT = {"en": "Check the pinned plan, protocol and complete per-view measurements.",
          "zh-CN": "请核对固定计划、指标协议和完整的逐视图测量记录。",
          "ja": "固定した計画、評価条件、各ビューの測定記録が揃っているか確認してください。"}


class Invalid(ValueError):
    pass


def require(condition, reason):
    if not condition:
        raise Invalid(reason)


def summarize(report, expected_plan, method, scope):
    plan = report["plan"]
    require(quality._valid_digest(expected_plan) and report["plan_sha256"] == expected_plan
            == sha256(quality._json_bytes(plan)).hexdigest(), "plan_mismatch")
    require(report["schema"] == "gsw.masked_metric_availability/1" and report["status"] == "hold"
            and all(report[k] is False for k in ("held_out_verified", "training_admitted", "fair_scoring_admitted"))
            and plan["schema"] == "gsw.masked_view_plan/1" and plan["split"] in ("test", "val")
            and type(report["peak"]) is int and report["peak"] == 1
            and all(report[k] == quality.PROTOCOL[k] for k in ("input", "color_transform", "icc_conversion")),
            "protocol_mismatch")
    # Use only installed source paths. A plan pin does not authenticate the reported measurements.
    require(plan["evaluator_sha256"] == quality._hash(Path(quality.__file__))
            and report["supplement_sha256"] == quality._hash(Path(__file__).with_name(
                "check_masked_metric_availability.py")), "producer_mismatch")
    views, methods = plan["views"], plan["methods"]
    require(scope in ("whole", "masked") and type(views) is list and type(methods) is list
            and method in methods and len(set(methods)) == len(methods) >= 2
            and set(report["methods"]) == set(methods) and 0 < len(views) * len(methods) <= 4096
            and type(report["planned_views"]) is int and type(report["planned_pairs"]) is int
            and report["planned_views"] == len(views) and report["planned_pairs"] == len(views) * len(methods)
            and quality._valid_digest(report["predictions_sha256"]), "incomplete_plan")
    group = report["methods"][method]
    seen, errors, total = set(), [], 0
    for view, row in zip(views, group["views"], strict=True):
        sid = view["source_image_id"]
        require(isinstance(sid, str) and sid and sid not in seen and sid == row["source_image_id"]
                and set(row) == {"whole", "masked", "reason", "source_image_id", "prediction_sha256"}
                and view["split"] == plan["split"] and row["reason"] is None
                and quality._valid_digest(row["prediction_sha256"])
                and all(quality._valid_digest(view[k]) for k in ("mask_sha256", "image_sha256")),
                "missing_or_mismatched_view")
        seen.add(sid)
        w, h, valid = view["width"], view["height"], view["valid_pixels"]
        require(all(type(v) is int for v in (w, h, valid)) and min(w, h) > 0 and max(w, h) <= 32768
                and 0 < valid <= w * h <= quality.MAX_IMAGE_PIXELS and view["invalid_pixels"] == w * h - valid,
                "invalid_view_counts")
        pair = row[scope]
        pixels = valid if scope == "masked" else w * h
        n = pair["valid_channels"]
        require(type(n) is int and type(pair["valid_pixels"]) is int and n == 3 * pixels
                and pair["valid_pixels"] == pixels, "invalid_scalar_count")
        metrics = pair["metrics"]
        mse = metrics["mse"]
        require(set(pair) <= {"valid_pixels", "valid_channels", "metrics", "ssim_windows", "ssim_reason"}
                and set(metrics) == {"mse", "psnr", "ssim"} and type(mse) in (int, float) and 0 <= mse <= 1
                and quality._matches_metric(metrics["psnr"], quality._psnr(mse)), "invalid_view_metrics")
        errors.append(mse * n)
        total += n
    counts = dict(planned=len(views), evaluable=len(views), complete=True,
                  planned_channels=total, valid_channels=total)
    require(all(quality._json_bytes(group["coverage"][scope][k]) == quality._json_bytes(counts)
                for k in ("mse", "psnr")), "incomplete_coverage")
    pooled = math.fsum(errors) / total
    return dict(plan_sha256=expected_plan, predictions_sha256=report["predictions_sha256"],
                split=plan["split"], method=method, scope=scope, views=len(views), valid_channels=total,
                peak=1, protocol=quality.PROTOCOL["psnr"], mse=pooled, psnr=quality._psnr(pooled))


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False,
                                     epilog="3 = hold / 暂缓 / 保留, 2 = refused / 拒绝 / 却下")
    for key in ("report", "expected-plan", "method", "scope"):
        parser.add_argument("--" + key, required=True, action="append")
    args = vars(parser.parse_args())
    result = dict(schema="gsw.pooled_psnr_diagnostic/1", held_out_verified=False,
                  training_admitted=False, fair_scoring_admitted=False)
    try:
        require(all(len(x) == 1 for x in args.values()), "repeated_option")
        result.update(summarize(_read(args["report"][0]), args["expected_plan"][0],
                                args["method"][0], args["scope"][0]), status="hold", message=HOLD)
    except (OSError, ValueError, TypeError, KeyError, OverflowError, RecursionError) as exc:
        result.update(status="rejected", message=REJECT, code=str(exc) if isinstance(exc, Invalid) else "invalid_report")
    print(json.dumps(result, sort_keys=True, allow_nan=False))
    return 3 if result["status"] == "hold" else 2


if __name__ == "__main__":
    raise SystemExit(main())
