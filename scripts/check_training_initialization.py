"""Read-only point-center diagnostics for an admitted, fixed-camera dataset."""
import argparse
import json
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native.backend.camera_admission import admit_locked_dataset
from native.backend.camera_dataset import CameraDatasetError


TEXT = {
    "en_US": {
        "fast": "Read-only. Recheck the first view and failures in full, and a visible point for each other view.",
        "mismatch": "Cannot confirm this projection. Retry without --fast-diagnostic.",
        "cancelled": "Inspection cancelled.",
        "not_checked": "Cannot check this dataset. Verify the input, identity and dependencies.",
        "needs_input": "Initialization bounds are missing. Visibility was not evaluated.",
        "geometry_pass_only": "Every training view contains a point center. Training readiness is unverified.",
        "rejected": "Check the listed training images, poses, intrinsics and initial points.",
        "depth": "Camera Z must exceed {near} in training units, with a float32 safety margin.",
        "outside": "All centers past the near plane project outside the image.",
        "near": "No positive-depth center safely clears the near plane.",
        "behind": "All centers are on or behind the camera plane.",
        "limits": "Geometry only. Masks are not used. Black alone cannot establish whether RGB was measured.",
    },
    "zh_CN": {
        "fast": "只读。完整复核首个训练视图和所有失败视图，对其余视图逐一复核一个图内点。",
        "mismatch": "无法确认投影结果。请移除 --fast-diagnostic 后重试。",
        "cancelled": "检查已取消。",
        "not_checked": "无法检查，请核对输入、数据身份和依赖。",
        "needs_input": "缺少初始化范围，未计算可见性。",
        "geometry_pass_only": "每个训练视图内都有初始点中心。尚未验证训练就绪状态。",
        "rejected": "请核对下列训练图像、位姿、内参与初始点。",
        "depth": "相机 Z 深度须大于 {near}（训练坐标单位），并留出 float32 舍入余量。",
        "outside": "通过近裁剪检查的点中心全部落在画幅外。",
        "near": "有正深度点，但没有点中心安全越过近裁剪面。",
        "behind": "所有点中心都在相机平面上或后方。",
        "limits": "仅检查几何。未使用掩码，不能凭黑色判断 RGB 是否实测。",
    },
    "ja_JP": {
        "fast": "読み取り専用。最初の学習ビューとすべての不合格ビューは全点で、その他の各ビューは画像内の一点で再確認します。",
        "mismatch": "投影結果を確認できません。--fast-diagnostic を外して再試行してください。",
        "cancelled": "確認をキャンセルしました。",
        "not_checked": "確認できません。入力、データの識別子、依存関係を確認してください。",
        "needs_input": "初期化範囲が未指定のため、可視性を評価していません。",
        "geometry_pass_only": "すべての学習ビューに初期点の中心があります。学習の準備状況は未確認です。",
        "rejected": "次の学習画像、カメラ姿勢、内部パラメーター、初期点を確認してください。",
        "depth": "カメラの Z 深度は学習座標の単位で {near} を超え、float32 の丸め誤差分の余裕が必要です。",
        "outside": "近クリップ面の判定を通過した点の中心はすべて画像の外にあります。",
        "near": "正の深度の点はありますが、近クリップ面の判定を通過した点はありません。",
        "behind": "すべての点の中心がカメラ平面上またはその後方にあります。",
        "limits": "幾何学的な確認のみです。マスクは使用しません。黒色だけでは RGB の実測の有無を判断できません。",
    },
}


def color_basis(recipe):
    if recipe.get("materialization") is not None:
        return "materialized_color_array"
    if recipe["kind"] == "random":
        return "synthetic_neutral_gray"
    if recipe.get("format") in ("colmap_txt", "colmap_bin"):
        return "colmap_rgb_fields"
    return "source_rgb_or_neutral_gray"


def diagnose(args, text, cancelled=None):
    from native.backend.initialization import REQUEST_SCHEMA, inspect_initialization

    admission = admit_locked_dataset(args.dataset, args.expected_identity)
    data = admission["dataset"]
    request = dict(schema=REQUEST_SCHEMA, input_data_identity=data["data_identity"],
                   initialization=data["initialization"], backend=args.backend, resolution=args.resolution)
    if getattr(args, "fast_diagnostic", False):
        from scripts.initialization_projection import inspect_diagnostic
        report = inspect_diagnostic(data, Path(admission["root"]), request, cancelled)
    else:
        report = inspect_initialization(data, Path(admission["root"]), request)
    result = dict(data_identity=data["data_identity"], backend=args.backend, resolution=args.resolution,
                  errors=report["errors"], geometry_only=True, training_verified=False)
    if report["status"] == "needs_input":
        return dict(result, status="needs_input"), 2

    train = [v for v in data["views"] if v["split"] == "train"]
    coverage = report["coverage"]
    rejected = []
    for view, row in zip(train, coverage["per_view"], strict=True):
        if row["view_id"] != view["view_id"]:
            raise ValueError("view order")
        if row["inside_image"]:
            continue
        # The original check already excludes its float32 boundary band.
        # The uncertain count overlaps other counts and is never subtracted again.
        positive, safe = row["positive_depth"], row["forward_past_backend_near"]
        reason = "outside" if safe else "near" if positive else "behind"
        rejected.append(dict(view_id=view["view_id"], image_path=view["image_path"],
                             code="camera_no_visible_initialization" if safe else "camera_no_forward_initialization",
                             reason=reason, explanation=text[reason],
                             nonpositive_depth=row["initial_points"] - positive,
                             positive_excluded_by_near=positive - safe,
                             near_boundary_uncertain=row["near_boundary_uncertain"],
                             outside_after_near=safe, inside_image=0))
    if "fast_diagnostic" in report:
        result["fast_diagnostic"] = dict(report["fast_diagnostic"], scope=text["fast"])
    positive_status = "geometry_pass_only" if "fast_diagnostic" in report else "ready"
    if not train or report["status"] != ("invalid" if rejected else positive_status):
        raise ValueError("unrecognized inspection result")
    near = report["clipping"]["minimum_positive_view_z"]
    result.update(status="rejected" if rejected else "geometry_pass_only", training_views=len(train),
                  rejected_views=rejected, rejected_count=len(rejected), point_count=report["point_count"],
                  point_sha256=report["point_sha256"], any_training_view=coverage["any_training_view"],
                  near=near, depth_unit=report["frames"]["training_unit"],
                  canonical_to_training_scale=report["transforms"]["canonical_to_training"]["s"],
                  depth_rule=text["depth"].format(near=near), limits=text["limits"],
                  masks="not_used_by_visibility_check", rgb_basis=color_basis(report["initialization"]),
                  measured_rgb="not_verified")
    return result, 2 if rejected else 0


def main():
    # argparse can print multilingual help before any diagnostic runs.
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--dataset", required=True, type=Path, help="Absolute managed directory or manifest")
    parser.add_argument("--expected-identity", required=True, help="Pinned dataIdentity")
    parser.add_argument("--backend", required=True, choices=("3dgs", "2dgs"))
    parser.add_argument("--resolution", required=True, type=int, help="1 to preserve, or the job resolution")
    parser.add_argument("--language", choices=TEXT, default="en_US")
    parser.add_argument("--fast-diagnostic", action="store_true",
                        help=" ".join(t["fast"] for t in TEXT.values()))
    args = parser.parse_args()
    text = TEXT[args.language]
    try:
        cancelled = None
        if args.fast_diagnostic and sys.stdin is not None and not sys.stdin.isatty():
            from native.worker.camera_import import _InputCancellation
            cancelled = _InputCancellation()
            if cancelled():
                raise CameraDatasetError("camera_import_cancelled")
        result, code = diagnose(args, text, cancelled)
        payload = json.dumps(dict(result, message=text[result["status"]]), ensure_ascii=False, allow_nan=False)
        if cancelled and cancelled():
            raise CameraDatasetError("camera_import_cancelled")
    except (ValueError, OSError, ImportError, KeyError, TypeError, ArithmeticError, KeyboardInterrupt) as exc:
        error = exc.code if isinstance(exc, CameraDatasetError) else "initialization_check_failed"
        if isinstance(exc, KeyboardInterrupt):
            if not args.fast_diagnostic:
                raise
            error = "camera_import_cancelled"
        reason = {"camera_import_cancelled": "cancelled", "initialization_reference_mismatch": "mismatch"}
        message = text[reason.get(error, "not_checked")]
        payload = json.dumps(dict(status="not_checked", error=error, message=message), ensure_ascii=False)
        code = 130 if error == "camera_import_cancelled" else 3
    print(payload)
    return code


if __name__ == "__main__":
    raise SystemExit(main())
