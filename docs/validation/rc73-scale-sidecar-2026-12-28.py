"""Synthetic model-only versioning through the scale CLI and coordinate metadata reader."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path.cwd()))
from native.backend import camera_scale_export
from native.backend.tests.test_model_scale_version import ModelScaleVersionTests


def snapshot(folder):
    return {str(p.relative_to(folder)): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in folder.rglob("*") if p.is_file()}


def exercise(kind, collision):
    fixture = ModelScaleVersionTests()
    fixture.setUp()
    try:
        model = fixture.metric_package(kind)
        root = fixture.root
        quality = model.with_suffix(".quality.json")
        info = camera_scale_export.inspect_coordinate_metadata(model)
        status, receipt, log = fixture.cli("inspect", model)
        if status != 0:
            raise RuntimeError(log)
        identity = receipt["inputDataIdentity"]
        request = {"schema": "gsw.scale_constraints/1", "input_data_identity": identity,
                   "input_frame": "source", "mode": "scale_only", "fit_tolerance_m": 1e-8,
                   "constraints": [{"id": "span", "kind": "distance", "role": "fit",
                                    "source_a": [0, 0, 0], "source_b": [2, 0, 0], "reference_distance": 6,
                                    "reference_unit": "m", "reference_id": "scale-A",
                                    "provenance": {"source": "generated"}}]}
        request_path = root / "length.json"
        request_path.write_text(json.dumps(request), encoding="utf-8")
        original = snapshot(root)
        operation = "create-version" if collision == "directory" else collision
        report = root / "result.json" if collision == "directory" else quality
        dest = quality if collision == "directory" else root / "version"
        args = [sys.executable, "-B", str(fixture.repository / "native/worker/scale_constraints.py"),
                "--model", str(model), "--operation", operation, "--report", str(report)]
        if operation != "inspect":
            args.extend(["--request", str(request_path), "--expected-identity", identity])
        if operation == "create-version":
            args.extend(["--output-directory", str(dest)])
        proc = subprocess.run(args, input=b"", cwd=root, capture_output=True, timeout=30)
        result = json.loads(proc.stdout.splitlines()[-1])
        after = snapshot(root)
        if any(after.get(p) != h for p, h in original.items()):
            raise AssertionError("original changed")
        try:
            if camera_scale_export.inspect_coordinate_metadata(model) != info:
                raise AssertionError("model metadata changed")
            reopened = "verified"
        except camera_scale_export.CameraScaleExportError as exc:
            reopened = exc.code
        retry_dest = root / "version"
        retry_status, retry_receipt, _ = fixture.cli("create-version", model, identity, retry_dest, request=request)
        if retry_status == 0:
            if not retry_receipt["success"] or (retry_dest / "source/original.ply").read_bytes() != model.read_bytes():
                raise AssertionError("incorrect retry")
            if camera_scale_export.inspect_coordinate_metadata(retry_dest / "source/original.ply")["model_sha256"] != info["model_sha256"]:
                raise AssertionError("archived input mismatch")
        final = snapshot(root)
        if any(final.get(p) != h for p, h in original.items()):
            raise AssertionError("changed after retry")
        return dict(kind=kind, collision=collision, exit=proc.returncode, success=result["success"],
                    code=result.get("code"), original_files=len(original), new_file_count=len(after)-len(original),
                    reserved="file" if quality.is_file() else "directory" if quality.is_dir() else "free",
                    reopen=reopened, retry_exit=retry_status, retry_code=retry_receipt.get("code"))
    finally:
        fixture.doCleanups()


if __name__ == "__main__":
    print(json.dumps([exercise(kind, action) for kind in ("points", "2dgs", "3dgs")
                      for action in ("inspect", "solve", "create-version", "directory")], indent=2))
