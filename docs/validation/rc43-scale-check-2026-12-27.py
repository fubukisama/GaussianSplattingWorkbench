"""Small CPU comparison of the public model scaling CLI. See the RC43 report."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np
from plyfile import PlyData, PlyElement


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def sample(path, dim, style, bad=None):
    names = ["x", "y", "z", "opacity"] + [f"scale_{i}" for i in range(dim)] + [f"rot_{i}" for i in range(4)]
    if style == "points":
        names = names[:3]
    elif style == "survey":
        names = names[:3] + ["Opacity", "scale_0", "rot_error"]
    elif style == "opacity":
        names[3] = "Opacity"
    elif style == "upper":
        names[3:] = [k.upper() for k in names[3:]]
    elif style == "third":
        names[6] = "SCALE_2"
    fields = [(k, "f8" if k == "scale_1" else "f4") for k in names]
    if bad in ("integer", "list"):
        fields[4] = ("scale_0", "i4" if bad == "integer" else "O")
    v = np.zeros(3, dtype=fields + [("red", "u1"), ("label", "i4")])
    v["x"], v["y"], v["z"] = [1, 2, 1], [2, 2, 3], 3
    v["red"], v["label"] = [1, 97, 255], [41, 42, 43]
    for k in names[3:]:
        if k.lower().startswith("scale_"):
            if bad == "list" and k == "scale_0":
                for i in range(len(v)):
                    v[k][i] = np.array([-2], dtype=np.int32)
            else:
                v[k] = -2 - int(k[-1])
        elif k.lower() in ("opacity", "rot_0"):
            v[k] = 0.75 if k.lower() == "opacity" else 1
    if bad == "nonfinite":
        v["scale_0"][1] = np.nan
    elements = [PlyElement.describe(v, "vertex")]
    if style == "mesh":
        face = np.empty(1, dtype=[("vertex_indices", "O")])
        face[0][0] = np.array([0, 1, 2], dtype=np.int32)
        elements.append(PlyElement.describe(face, "face"))
    PlyData(elements).write(path)
    return v


def run(worker, dest, dim, style, legacy, bad=None):
    with tempfile.TemporaryDirectory(dir=dest.parent) as job:
        root = Path(job)
        model = root / "input.ply"
        v = sample(model, dim, style, bad)
        digest = sha(model)

        def cli(operation, *args, error=None):
            report = root / (operation + ".json")
            proc = subprocess.run([sys.executable, "-B", str(worker), "--operation", operation,
                                   "--model", str(model), "--report", str(report), *args],
                                  cwd=root, input="", capture_output=True, encoding="utf-8", timeout=30)
            result = json.loads(proc.stdout.splitlines()[-1])
            assert sha(model) == digest
            if error:
                assert proc.returncode == 2 and result.get("code") == error and not dest.exists(), result
                return error
            assert proc.returncode == 0 and result["success"] and sha(report) == result["reportSha256"], result
            return json.loads(report.read_bytes()), result

        raw, inspected = cli("inspect")
        identity = inspected["inputDataIdentity"]
        assert raw["model"]["sha256"] == digest and identity == raw["data_identity"]
        request = root / "request.json"
        request.write_text(json.dumps({
            "schema": "gsw.scale_constraints/1", "input_data_identity": identity,
            "input_frame": "source", "mode": "scale_only", "fit_tolerance_m": 1e-8,
            "constraints": [{"id": "length", "kind": "distance", "role": "fit",
                             "source_a": [0, 0, 0], "source_b": [2, 0, 0], "reference_distance": 6,
                             "reference_unit": "m", "reference_id": "ruler", "provenance": {"source": "generated"}}]
        }), encoding="utf-8")
        args = ["--request", str(request), "--expected-identity", identity]
        solution, _ = cli("solve", *args)
        error = None
        if bad:
            error = "model_scale_nonfinite_gaussian" if bad == "nonfinite" else "model_scale_invalid_gaussian_scales"
        created = cli("create-version", *args, "--expected-solution-sha256", solution["solution_sha256"],
                      "--output-directory", str(dest), error=error)
        if bad:
            return created
        replay, result = created
        assert replay == solution and (dest / "source/original.ply").read_bytes() == model.read_bytes()
        output = Path(result["modelPath"])
        ply = PlyData.read(output, mmap=False)
        data = ply["vertex"].data
        assert data.dtype.names == v.dtype.names
        if dim and style != "mesh":
            assert inspected["summary"]["gaussianDimensions"] == dim
            if not legacy:
                assert result["summary"]["gaussianDimensions"] == dim
        if style == "mesh":
            np.testing.assert_array_equal(ply["face"]["vertex_indices"][0], [0, 1, 2])
        for k in v.dtype.names:
            if k in ("x", "y", "z"):
                np.testing.assert_array_equal(data[k], 3 * v[k])
                continue
            assert data.dtype[k] == v.dtype[k]
            scaled = dim and k.lower().startswith("scale_")
            omitted = style in ("opacity", "upper") or k == "SCALE_2"
            expected = (v[k].astype(float) + math.log(3)).astype(v.dtype[k]) if scaled else v[k]
            np.testing.assert_array_equal(data[k], v[k] if legacy and scaled and omitted else expected)
            if scaled and omitted:
                data[k] = expected
        normalized = root / "expected.ply"
        ply.write(normalized)
        return dict(source=digest, identity=identity, solution=solution["solution_sha256"],
                    output=sha(output), expected=sha(normalized))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--legacy", action="store_true", help="expect the 158cb1ea export omissions")
    mode.add_argument("--compare", type=Path, help="JSON from --legacy")
    options = parser.parse_args()
    worker = options.repo.resolve() / "native/worker/scale_constraints.py"
    old = json.loads(options.compare.read_bytes())["exports"] if options.compare else None
    cases = [(2, "opacity"), (3, "opacity"), (2, "upper"), (3, "upper"), (3, "third"),
             (2, "lower"), (3, "lower"), (0, "points"), (0, "survey"), (0, "mesh"),
             (2, "mesh"), (3, "mesh")]
    if old is not None:
        assert set(old) == {f"{style}-{dim}" for dim, style in cases}
    exports, rejected, retried = {}, [], 0
    for i, (dim, style) in enumerate(cases):
        name = f"{style}-{dim}"
        with tempfile.TemporaryDirectory() as tmp:
            row = run(worker, Path(tmp).resolve() / "out", dim, style, options.legacy)
        exports[name] = row
        assert (row["output"] != row["expected"]) == (options.legacy and i < 5), name
        if old is not None:
            assert {**old[name], "output": old[name]["expected"]} == row, name
            assert (old[name]["output"] != row["output"]) == (i < 5), name
    if not options.legacy:
        for dim in (2, 3):
            for bad in ("integer", "list", "nonfinite"):
                with tempfile.TemporaryDirectory() as tmp:
                    dest = Path(tmp).resolve() / "same-target"
                    rejected.append(run(worker, dest, dim, "opacity", False, bad))
                    retry = run(worker, dest, dim, "opacity", False)
                    assert retry == exports[f"opacity-{dim}"]
                    retried += 1
    print(json.dumps(dict(exports=exports, rejections=rejected, retries=retried), sort_keys=True))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    main()
