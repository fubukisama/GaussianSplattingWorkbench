"""Synthetic PLY identity checks. Run without -O, passing the checkout root."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch

import numpy as np
from plyfile import PlyData, PlyElement


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fixture(path, dims=0, *, layout="plain", sh=0, mesh=False, encoding="ascii", z=0.):
    names = ["x", "y", "z", "red", "green", "blue", "label"]
    if dims:
        names += ["opacity"] + [f"scale_{i}" for i in range(dims)]
        names += [f"rot_{i}" for i in range(3 if layout == "partial" else 4)]
        if layout != "rgb":
            names += [f"f_dc_{i}" for i in range(3)] + [f"f_rest_{i}" for i in range(sh)]
    if layout == "survey":
        names += ["Opacity", "scale_0", "rot_0", "rot_error", "scale_confidence", "f_rest_residual"]
    rows = np.zeros(3, dtype=[(k, "u1" if k in ("label", "red", "green", "blue") else "f4") for k in names])
    rows["x"], rows["y"], rows["z"] = [0, 1, 0], [0, 0, 1], z
    rows["red"], rows["green"], rows["blue"], rows["label"] = 120, 60, 200, [1, 2, 3]
    if dims:
        rows["opacity"], rows["rot_0"] = 2., 1.
        for i in range(dims):
            rows[f"scale_{i}"] = -2. - i
        if sh:
            rows["f_rest_0"] = .125
        if layout == "opacity":
            rows.dtype.names = tuple("Opacity" if k == "opacity" else k for k in names)
        if layout in ("mixed", "rgb"):
            rows.dtype.names = tuple(k.upper() if k.startswith(("opacity", "scale_", "rot_", "f_")) else k for k in names)
    elements = [PlyElement.describe(rows, "vertex")]
    if mesh:
        faces = np.empty(1, dtype=[("vertex_indices", "O")])
        faces[0][0] = np.array([0, 1, 2], dtype=np.int32)
        elements.append(PlyElement.describe(faces, "face"))
    PlyData(elements, text=encoding == "ascii", byte_order=">" if encoding == "be" else "<").write(path)
    assert len(PlyData.read(path, mmap=False)["vertex"].data) == 3


def inspect(root, model, path, dims):
    from native.backend import compute, gs_geometry, model_scale_version
    env = model_scale_version.inspect_model_scale_input(path)
    summary = model_scale_version.model_scale_input_summary(env)
    assert summary["modelSha256"] == sha(path)
    state = {"dimensions": summary["gaussianDimensions"], "faces": summary["faceCount"]}
    with patch.object(compute, "OUTPUT_DIR", root):
        state["trainingCandidate"] = compute.training_point_cloud(model.name) is not None
        if dims:
            state["fallback"] = compute.scene_backend(model.name)
            declared = "3dgs" if dims == 2 else "2dgs"
            marker = model / "training_backend.json"
            marker.write_text(json.dumps({"backend": declared}), encoding="utf-8")
            before = sha(marker)
            assert compute.scene_backend(model.name) == declared and sha(marker) == before
            state["explicitBackend"] = declared
    if dims:
        for axis in (2, 3):
            backend = f"{axis}dgs"
            try:
                state[backend] = gs_geometry._validate_gaussian_ply(path, backend)["sh_degree"]
            except gs_geometry.GsGeometryError as error:
                state[backend] = error.code
    return state


def worker(checkout, base, role, path, control, kind):
    from native.backend.tests.test_geometry_evaluation import GeometryEvaluationTests
    request = GeometryEvaluationTests._review_request(control, control)
    request[role]["path"] = str(path)
    if kind:
        request[role]["kind"] = kind
    config, out = base / "request.json", base / "out"
    config.write_text(json.dumps(request), encoding="utf-8")
    before = [sha(p) for p in (path, control, config)]
    run = subprocess.run([sys.executable, "-B", str(checkout / "native/worker/geometry_evaluation.py"),
                          "--config", str(config), "--output-directory", str(out)],
                         cwd=checkout, input=b"", capture_output=True, timeout=30)
    assert before == [sha(p) for p in (path, control, config)]
    receipt = json.loads(run.stdout)
    if run.returncode:
        assert run.returncode == 2 and not receipt["success"] and not out.exists(), receipt
        return receipt["code"]
    report = json.loads((out / "report.json").read_text(encoding="utf-8"))
    assert receipt["success"] and report[role]["sha256"] == before[0] and report["status"] == "measured"
    return report[role]["kind"]


def main(checkout):
    sys.path.insert(0, str(checkout))
    raw = "geometry_gaussian_centres_not_surface"
    mismatch = "geometry_declared_input_kind_mismatch"
    cases = [
        ("2d", 2, {}, raw),
        ("3d", 3, dict(sh=9, encoding="le"), raw),
        ("2d-opacity", 2, dict(layout="opacity"), raw),
        ("3d-opacity", 3, dict(layout="opacity", sh=9, encoding="le"), raw),
        ("2d-rgb", 2, dict(layout="rgb", encoding="le"), raw),
        ("3d-mixed", 3, dict(layout="mixed", sh=9, encoding="be"), raw),
        ("2d-missing-rot3", 2, dict(layout="partial"), raw),
        ("3d-incomplete-sh", 3, dict(sh=8), raw),
        ("xyz-rgb", 0, {}, "points"),
        ("survey", 0, dict(layout="survey"), "points"),
        ("triangle", 0, dict(layout="survey", mesh=True, encoding="le"), "mesh"),
        ("indexed-extra", 3, dict(layout="mixed", mesh=True), "mesh"),
    ]
    failed, total = [], 0
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory).resolve()
        control = root / "control.ply"
        fixture(control, z=.125)
        for label, dims, options, expected in cases:
            model = root / label
            path = model / "point_cloud/iteration_7/point_cloud.ply"
            path.parent.mkdir(parents=True)
            fixture(path, dims, **options)
            before = sha(path)
            evidence = inspect(root, model, path, dims)
            calls = [("candidate", None, expected), ("reference", "points" if expected == raw else expected, expected)]
            if label in ("xyz-rgb", "triangle"):
                calls.append(("candidate", "mesh" if expected == "points" else "points", mismatch))
            evidence["worker"] = []
            for role, kind, wanted in calls:
                with tempfile.TemporaryDirectory(dir=root) as job:
                    actual = worker(checkout, Path(job), role, path, control, kind)
                    evidence["worker"].append(actual)
                    total += 1
                    if actual != wanted:
                        failed.append((label, role, wanted, actual))
            assert before == sha(path)
            print(json.dumps({"case": label, **evidence}, sort_keys=True))
    print(json.dumps({"checks": total, "passed": total - len(failed), "failures": failed}))
    return int(bool(failed))


if __name__ == "__main__":
    if len(sys.argv) != 2 or not __debug__:
        raise SystemExit("Usage: python3 -B rc40-model-kind-2026-12-27.py CHECKOUT")
    sys.exit(main(Path(sys.argv[1]).resolve()))
