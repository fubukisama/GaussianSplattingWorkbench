"""Linux CPU control for scale JSON consumers and geometry replay. Use python -B, without -O."""
import json
from pathlib import Path
import runpy
import sys
import tempfile
from types import SimpleNamespace

casefile = Path(__file__).with_name("rc44-unicode-input-2026-12-27.py")
checks = SimpleNamespace(**runpy.run_path(str(casefile)))


def replay_legacy(root, model):
    # Make a separate synthetic pre-by_role document. Never rewrite the current report.
    numbers = checks.geometry(root, model)
    report = root / "結果 01/report.json"
    saved = checks.sha(report)
    data = checks.read(report)
    details = data["sampling"].pop("by_role")
    assert all(details[side]["method"] == "all_point_rows" and details[side]["seed_used"] is None
               for side in ("candidate", "reference"))
    legacy = checks.save(root / "旧报告 01.json", data)
    expected = checks.sha(legacy)
    for enc in ("utf-8", "cp932"):
        out = root / ("再計算 " + enc)
        proc = checks.invoke(root, enc, "geometry_evaluation.py", "--replay-report", legacy,
                             "--report-sha256", expected, "--candidate-input", model,
                             "--reference-input", root / ("ref " + model.name), "--output-directory", out)
        assert proc.returncode == 0, proc.stdout
        response = json.loads(proc.stdout.decode("utf-8"))
        assert response["success"] and response["replayInputsVerified"]
        assert response["reportPath"] == str(out / "report.json")
        assert response["distancesPath"] == str(out / "distances.npz")
        assert checks.sha(out / "report.json") == saved
        assert checks.sha(out / "distances.npz") == numbers["distances"]
        assert checks.sha(report) == saved and checks.sha(legacy) == expected
    return numbers


def shape(value):
    if isinstance(value, dict):
        return {key: shape(v) for key, v in value.items()}
    if isinstance(value, list):
        return [shape(item) for item in value]
    return type(value).__name__


def scale(root, name, kind, source):
    statuses, schemas, utf8 = {}, {}, {}
    for enc in ("utf-8", "cp932"):
        out = root / (kind + "-" + enc)
        out.mkdir()
        dest = out / name
        statuses[enc] = {}
        args = []
        for op in ("inspect", "solve", "create-version"):
            report = out / (name + " " + op + ".json")
            result = checks.invoke(root, enc, "scale_constraints.py", "--operation", op, "--" + kind, source,
                                   "--report", report, *args)
            assert report.is_file(), result.stdout
            record = checks.read(report)
            if op == "inspect":
                inspection = record
                uid = record["data_identity"]
                expected = dict(inputDataIdentity=uid)
                if kind == "model":
                    assert record["model"]["path"] == str(source) and record["model"]["sha256"] == checks.sha(source)
                else:
                    assert record == checks.cd.load_camera_dataset(source)
                length = dict(id="length", kind="distance", role="fit", source_a=[0., 0., 0.], source_b=[2., 0., 0.],
                              reference_distance=6., reference_unit="m", reference_id="ruler",
                              provenance=dict(source="generated"))
                request = checks.save(out / "scale request.json", dict(schema="gsw.scale_constraints/1",
                                      input_data_identity=uid, input_frame="source", mode="scale_only",
                                      fit_tolerance_m=1e-8, constraints=[length]))
                args = ["--request", request, "--expected-identity", uid]
            elif op == "solve":
                solution = record
                assert solution["source_to_metric"]["s"] == 3
                args += ["--output-directory", dest, "--expected-solution-sha256", solution["solution_sha256"]]
                expected = dict(modelPath="", versionPath="") if kind == "model" else dict(datasetPath="")
            else:
                assert record == solution
                if kind == "model":
                    manifest, output = checks.verify_model(dest, inspection, solution)
                    expected = dict(versionPath=str(dest), modelPath=str(dest / "scaled.ply"),
                                    transformSha256=checks.sha(dest / "transform.json"),
                                    sidecarSha256=checks.sha(dest / "scaled.camera-scale.json"))
                else:
                    manifest, output = checks.verify_dataset(dest, inspection, solution)
                    expected = dict(datasetPath=str(dest))
                expected["manifestSha256"] = checks.sha(manifest)
            status = checks.receipt(result, report, expected, source if kind == "model" else None)
            statuses[enc][op] = status
            if status == "ok":
                response = json.loads(result.stdout.decode("utf-8").splitlines()[-1])
                assert set(response) == {"success", "summary", "reportPath", "reportSha256", *expected}
                if kind == "model" and op == "create-version":
                    assert response["summary"]["modelPath"] == str(dest / "scaled.ply")
                # Paths have been checked against their precise targets. Compare every field after
                # replacing only the per-encoding output directory in the in-memory receipt.
                normalized = json.dumps(response, ensure_ascii=False, sort_keys=True).replace(str(out), "<OUTPUT>")
                if enc == "utf-8":
                    utf8[op] = normalized
                    schemas[op] = checks.digest(json.dumps(shape(response), sort_keys=True).encode())
                else:
                    assert normalized == utf8[op]
            else:
                assert enc == "cp932"
        current = dict(identity=uid, solution=solution["solution_sha256"], output=output)
        if enc == "utf-8":
            control = current
        assert current == control
    return control, statuses, schemas


def refusal(result, report):
    if result.returncode == 1:
        assert b"UnicodeEncodeError" in result.stderr and b"cp932" in result.stderr and not result.stdout
        return "exception"
    assert result.returncode == 2
    try:
        response = json.loads(result.stdout.decode("utf-8"))
    except UnicodeDecodeError:
        return "invalid_utf8"
    assert response == dict(success=False, code="camera_scale_output_exists", detail=str(report), diagnostics={})
    return "ok"


def check_case(case):
    label, parent, calibration, relative, filename = case
    with tempfile.TemporaryDirectory() as tmp:
        if not str(Path(tmp).resolve()).isascii():
            raise RuntimeError("Use an ASCII temporary directory for these controls.")
        root = Path(tmp).resolve() / parent
        root.mkdir()
        dataset, photo = checks.camera(root, calibration, relative)
        model = root / filename
        model.write_bytes(checks.PLY)
        geometry = replay_legacy(root, model)
        outcomes, objects, fields, rejected = {}, {}, {}, {}
        for kind, source in (("model", model), ("dataset", dataset)):
            objects[kind], outcomes[kind], fields[kind] = scale(root, model.stem, kind, source)
            # Re-open the published reports and check refusal to replace them.
            for encoding in ("utf-8", "cp932"):
                out = root / (kind + "-" + encoding)
                report = out / (model.stem + " inspect.json")
                original = checks.sha(report)
                result = checks.invoke(root, encoding, "scale_constraints.py", "--operation", "inspect",
                                       "--" + kind, source, "--report", report)
                assert checks.sha(report) == original
                rejected[kind + "-" + encoding] = refusal(result, report)
        assert objects["dataset"]["identity"] == photo["camera"] and model.read_bytes() == checks.PLY
        assert checks.sha(root / "input" / relative) == photo["png"]
        assert checks.sha(root / "input" / calibration) == photo["calibration"]
        return dict(case=label, photo=photo, geometry=geometry, model=objects["model"], dataset=objects["dataset"],
                    receipts=outcomes, refusal=rejected, schemas=fields)


def main():
    if not __debug__:
        raise RuntimeError("Run without -O.")
    cases = [check_case(case) for case in checks.CASES if case[0] in ("ascii", "japanese", "chinese")]
    previous = checks.read(casefile.with_suffix(".json"))["shared_results"]
    for row in cases:
        archived, = [c for c in previous["cases"] if c["case"] == row["case"]]
        assert row["geometry"] == previous["geometry"] and row["model"] == previous["model"]
        assert row["photo"] == archived["photo"] and row["dataset"] == archived["dataset"]
    all_results = [v for row in cases for kind in row["receipts"].values()
                   for group in kind.values() for v in group.values()]
    assert len(all_results) == 36
    refusal_results = [v for row in cases for v in row["refusal"].values()]
    assert len(refusal_results) == 12
    print(json.dumps(dict(cases=cases, passed=all_results.count("ok"), total=len(all_results),
                     refusals=refusal_results.count("ok")), sort_keys=True))
    return int(set(all_results + refusal_results) != {"ok"})


if __name__ == "__main__":
    sys.exit(main())
