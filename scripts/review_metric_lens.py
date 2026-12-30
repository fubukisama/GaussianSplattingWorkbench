"""Read only the lens declarations in one original metric camera JSON."""
import argparse
import json
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native.backend import camera_dataset as cameras


FIELDS = ("projection_model", "undistorted", "distortion")


def describe(index, view):
    name = view.get("file_name", view.get("file_path"))
    row = {"camera_number": index, "view_id": view.get("view_id"),
           "image_name": name.replace("\\", "/").split("/")[-1] if isinstance(name, str) else None}
    missing = [key for key in FIELDS if key not in view]
    conflicts, unknown = [], []
    if "projection_model" in view:
        model = view["projection_model"]
        if not isinstance(model, str) or not model.strip():
            unknown.append("projection_model")
        elif model not in ("PINHOLE", "SIMPLE_PINHOLE"):
            conflicts.append("projection_model")
    if "undistorted" in view:
        if view["undistorted"] is False:
            conflicts.append("undistorted")
        elif view["undistorted"] is not True:
            unknown.append("undistorted")
    if "distortion" in view:
        coeffs = view["distortion"]
        if not isinstance(coeffs, list):
            unknown.append("distortion")
        else:
            for value in coeffs:
                try:
                    if cameras._number(value, "distortion") != 0.:
                        conflicts.append("distortion")
                        break
                except (cameras.CameraDatasetError, OverflowError):
                    if "distortion" not in unknown:
                        unknown.append("distortion")
    status = ("conflicting" if conflicts else "missing_or_unknown" if missing or unknown
              else "supported_declaration")
    return dict(row, status=status, missing=missing, unknown=unknown, conflicts=conflicts)


def review(path):
    result = {"file": path.name, "scope": "original_metric_json_declarations_only",
              "photo_correction": "not_verified", "status": "not_verified"}
    try:
        raw = cameras._read_json(path)
        views = raw.get("cameras")
        if ("views" in raw or str(raw.get("schema", "")).startswith("gsw.")
                or not isinstance(raw.get("conventions"), dict)
                or not isinstance(views, list) or not views
                or not all(isinstance(v, dict) for v in views)):
            return 2, dict(result, reason="original_metric_manifest_required")
        # Reuse the adapter's unit and pixel conventions only. Its normalized
        # views omit lens metadata. Never load images or infer missing flags.
        cameras._research(path)
        rows = [describe(i, v) for i, v in enumerate(views, 1)]
        result["cameras"] = rows
        common = [key for key in FIELDS if key in raw or key in raw["conventions"]]
        if common:
            result["unresolved_global_fields"] = common
        if any(row["status"] == "conflicting" for row in rows):
            return 1, dict(result, status="conflicting")
        if common or any(row["status"] != "supported_declaration" for row in rows):
            return 2, dict(result, status="missing_or_unknown")
        return 0, dict(result, status="supported_declaration")
    except (OSError, ValueError, TypeError, OverflowError, RecursionError) as error:
        return 2, dict(result, reason=getattr(error, "code", "unreadable_input"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--input", type=Path, required=True, help="one original conventions + cameras[] JSON")
    code, report = review(parser.parse_args().input)
    print(json.dumps(report, allow_nan=False))
    sys.exit(code)
