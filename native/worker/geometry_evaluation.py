"""Independent geometry evaluation CLI; never starts training or a renderer."""
import argparse
import hashlib
import json
import re
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from native.backend.geometry_evaluation import SCHEMA, GeometryEvaluationError, evaluate_geometry
from native.worker.camera_import import _InputCancellation


def _replay_request(report, selections):
    """Use only explicit replacement paths. Never follow old report paths."""
    def unknown():
        raise GeometryEvaluationError("geometry_replay_identity_unknown")

    def digest(value):
        if not isinstance(value, str) or not re.fullmatch("[0-9a-f]{64}", value):
            unknown()
        return value

    if not isinstance(report, dict) or report.get("schema") != "gsw.geometry_evaluation/1":
        unknown()
    request = report.get("request")
    if not isinstance(request, dict) or request.get("schema") != SCHEMA:
        unknown()
    request = request.copy()
    identities = {}
    for role in ("candidate", "reference"):
        source, original = report.get(role), request.get(role)
        if not isinstance(source, dict) or not isinstance(original, dict):
            unknown()
        selected = selections[role]
        files = {"path", "manifest_path"}.intersection(original)
        if original.get("kind") == "plane_patch":
            if (files or selected is not None or source.get("kind") != "bounded_analytic_plane"
                    or original != source.get("definition")):
                unknown()
            continue
        if len(files) != 1:
            unknown()
        key = files.pop()
        expected = digest(source.get("sha256"))
        manifest = None
        if key == "manifest_path":
            product = source.get("geometry_manifest")
            if (not isinstance(product, dict) or not isinstance(product.get("geometry"), dict)
                    or product["geometry"].get("sha256") != expected):
                unknown()
            manifest = digest(product.get("sha256"))
        elif original.get("sha256", expected) != expected or "geometry_manifest" in source:
            unknown()
        if not selected:
            raise GeometryEvaluationError("geometry_replay_input_unavailable", role)
        identities[role] = (expected, manifest)
        request[role] = dict(original, **{key: str(Path(selected).absolute())})
        if key == "path":
            request[role]["sha256"] = expected
    indexed = any(report.get(direction, {}).get("definition") == "point_to_triangle_surface_unsigned_float64_bvh_v1"
                  for direction in ("candidate_to_reference", "reference_to_candidate"))
    return request, identities, "bvh" if indexed else "numpy"


def main(argv=None):
    # Machine-readable pipes are always UTF-8, independent of Windows locale
    # or an inherited PYTHONIOENCODING (including cp932).
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", line_buffering=True)
        except (AttributeError, ValueError, OSError):
            pass
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--config")
    source.add_argument("--replay-report", help="Replay report / 按报告复算 / レポートから再計算")
    parser.add_argument("--report-sha256")
    parser.add_argument("--candidate-input", help="Candidate PLY or manifest / 候选 PLY 或清单 / 候補 PLY またはマニフェスト")
    parser.add_argument("--reference-input", help="Reference PLY or manifest / 参考 PLY 或清单 / 参照 PLY またはマニフェスト")
    parser.add_argument("--output-directory", required=True)
    parser.add_argument("--mesh-search", metavar="{numpy,bvh}",
                        help="Mesh search / 网格检索 / メッシュ探索 (default: numpy)")
    args = parser.parse_args(argv)
    cancelled = _InputCancellation()
    try:
        if cancelled():
            raise GeometryEvaluationError("geometry_evaluation_cancelled")
        replay = args.replay_report is not None
        if (replay and args.mesh_search is not None) or (not replay and any(
                item is not None for item in (args.report_sha256, args.candidate_input, args.reference_input))):
            raise GeometryEvaluationError("geometry_replay_option_conflict")
        path = Path(args.replay_report if replay else args.config).resolve()
        if not path.is_file() or path.stat().st_size > 16 * 1024 * 1024:
            raise GeometryEvaluationError("geometry_evaluation_request_missing_or_too_large")

        def object_pairs(pairs):
            result = {}
            for key, value in pairs:
                if key in result:
                    raise GeometryEvaluationError("geometry_duplicate_json_key", key)
                result[key] = value
            return result

        def constant(value):
            raise GeometryEvaluationError("geometry_nonfinite_request", value)

        identities = None
        mesh_search = args.mesh_search if args.mesh_search is not None else "numpy"
        if replay:
            raw = path.read_bytes()
            if args.report_sha256 is not None and hashlib.sha256(raw).hexdigest() != args.report_sha256:
                raise GeometryEvaluationError("geometry_replay_report_changed")
            report = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=object_pairs, parse_constant=constant)
            request, identities, mesh_search = _replay_request(
                report, {"candidate": args.candidate_input, "reference": args.reference_input})
        else:
            with path.open(encoding="utf-8-sig") as stream:
                request = json.load(stream, object_pairs_hook=object_pairs, parse_constant=constant)
        result = evaluate_geometry(request, args.output_directory, base_directory=path.parent,
                                   cancelled=cancelled, mesh_search=mesh_search, replay_identities=identities)
        if replay:
            result["replayInputsVerified"] = True
        print(json.dumps(result, ensure_ascii=False, allow_nan=False), flush=True)
        return 0
    except Exception as error:
        code = getattr(error, "code", "geometry_evaluation_failed")
        detail = getattr(error, "detail", str(error))
        if args.replay_report is not None and detail not in ("candidate", "reference"):
            detail = ""
        print(json.dumps({"success": False, "code": code, "detail": detail},
                         ensure_ascii=False, allow_nan=False), flush=True)
        return 130 if code == "geometry_evaluation_cancelled" else 2


if __name__ == "__main__":
    sys.exit(main())
