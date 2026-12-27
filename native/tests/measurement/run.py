"""Run with python -B -m native.tests.measurement.run /path/to/RecordProbe."""
import csv
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile

from native.backend import scale_constraints as solver
from native.backend.camera_admission import camera_dataset_summary
from native.backend.camera_dataset import load_camera_dataset, write_camera_dataset
from native.worker.test_scale_constraints import ScaleVersionTests

LOCALES = ("en_US", "zh_CN", "ja_JP", "de_DE")
LABEL = '観測 01, "中", Record'
SOURCE = '手簿, "現場", Survey\nLine 2'


def dump(path, value):
    with path.open("x", encoding="utf-8") as output:
        json.dump(value, output, ensure_ascii=False, indent=2)


def load(path):
    return json.loads(path.read_bytes())


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def observations(unit, distance, status):
    # Check first, then two fit observations. The solver returns results grouped by role.
    check = dict(id='確認 02, 检核, B', role="check", kind="distance", reference_id="标尺 B",
                 source_a=[0, 0, 0], source_b=[0, 0, -2], reference_unit="mm",
                 reference_distance=1010 if status == "fail" else 1000, independent_of_fit=True,
                 provenance=dict(source=SOURCE, measurement_id="0002-乙-測定",
                                 uncertainty_notes=["測定", "检查", "Check"]))
    if status != "unverified":
        check["tolerance_m"] = .001
    fit = dict(id='量距 001, "校正", A', role="fit", kind="distance", reference_id="物差し A,尺 1",
               source_a=[4000000.125, -2, 1.25], source_b=[4000003.125, 2, 1.25],
               reference_unit=unit, reference_distance=distance, reference_sigma=distance / 1000,
               provenance=dict(source={"label": LABEL, "numbers": [0, 9007199254740993, 42.5], "empty": None},
                               measurement_id="0001-甲-測定", uncertainty_notes='m,cm,mm\n工区 "X"'))
    baseline = dict(id="基線", role="fit", kind="baseline", reference_id="Baseline C", reference_unit="cm",
                    view_a="view-0", view_b="view-1", reference_distance=200,
                    provenance=dict(measurement_id="0003"))
    return [check, fit, baseline]


def verify_row(row, original, status):
    assert len(row) == 53 and None not in row and None not in row.values()
    assert json.loads(row["row_json"]) == original
    assert row["constraint_id"] == original["id"] and row["reference_id"] == original["reference_id"]
    assert row["measurement_id"] == original["provenance"]["measurement_id"]
    assert row["role"] == original["role"] and row["kind"] == original["kind"]
    assert row["row_status"] == (status if original["role"] == "check" else "fit_accepted")
    assert row["reference_unit"] == original["reference_unit"]
    if original["kind"] == "control":
        for point in ("source", "reference"):
            assert [float(row[f"{point}_{k}"]) for k in "xyz"] == original[point + "_xyz"]
        assert row["residual_semantics"] == "maximum_incident_correlated_pair_distance_residual"
        assert row["reference_distance"] == ""
        return
    assert float(row["reference_distance"]) == original["reference_distance"]
    if original["kind"] == "baseline":
        assert (row["view_a"], row["view_b"]) == ("view-0", "view-1")
        assert float(row["predicted_distance_m"]) == 2
        assert all(row[f"source_{p}_{k}"] == "" for p in "ab" for k in "xyz")
        return
    for p in "ab":
        assert [float(row[f"source_{p}_{k}"]) for k in "xyz"] == original["source_" + p]
    if original["role"] == "fit":
        assert float(row["reference_sigma"]) == original["reference_sigma"]
        assert math.isclose(float(row["reference_sigma_m"]), .0025, rel_tol=1e-15)
        assert json.loads(row["reference_source"]) == original["provenance"]["source"]
        assert row["uncertainty_notes"] == original["provenance"]["uncertainty_notes"]
    else:
        assert row["reference_source"] == SOURCE and row["reference_sigma_m"] == row["reference_sigma"] == ""
        assert row["tolerance_m"] == ("" if status == "unverified" else "0.001")
        assert math.isclose(float(row["signed_residual_m"]), -.01 if status == "fail" else 0., abs_tol=1e-15)


def export(probe, folder, context, request, unit, ratio, status):
    identity = request["input_data_identity"]
    path = folder / "report.json"
    report = load(path)
    before = digest(path)
    header = "" if ratio is None else "units " + unit
    dump(folder / "input.json", dict(context, bounds_header=header))
    subprocess.run([str(probe), str(folder)], timeout=30, check=True)
    assert before == digest(path)
    assert report["request"] == request == load(folder / "reopened.json")
    assert report["input_data_identity"] == identity and report["independent_checks"]["status"] == status
    assert report["source_to_metric"]["s"] == .5 and report["model_geometry_accuracy"] == "not_measured"
    for suffix in (".csv", ".bounds.csv", ".bounds.json"):
        assert len({digest(folder / (locale + suffix)) for locale in LOCALES}) == 1, suffix
    table = folder / "en_US.csv"
    assert table.read_bytes().startswith(b"\xef\xbb\xbf") and table.read_bytes().endswith(b"\r\n")
    with table.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream, strict=True)
        assert len(reader.fieldnames) == len(set(reader.fieldnames)) == 53
        rows = list(reader)
    assert len(rows) == len(request["constraints"])
    for i, (row, original) in enumerate(zip(rows, request["constraints"]), 1):
        verify_row(row, original, status)
        assert row["row_number"] == str(i) and row["input_data_identity"] == identity
        assert row["input_frame"] == "source" and row["input_unit"] == unit
        assert row["source_kind"] == context["kind"] and row["source_name"] == LABEL
        assert row["layer_id"] == ("層 A" if context["kind"] == "model" else "")
        scale_status = (context["scale"]["status"] if context["kind"] == "dataset"
                        else "unknown" if ratio is None else "ply_header_declared")
        assert row["input_scale_status"] == scale_status
        if ratio is None:
            assert row["input_meters_per_unit"] == ""
        else:
            assert float(row["input_meters_per_unit"]) == ratio
        assert float(row["solution_meters_per_source_unit"]) == .5
        assert row["independent_checks_status"] == status and row["model_geometry_accuracy"] == "not_measured"
        assert row["request_sha256"] == report["request_sha256"] and row["solution_sha256"] == report["solution_sha256"]
        assert row["report_sha256"] == before

    bounds = load(folder / "en_US.bounds.json")
    with (folder / "en_US.bounds.csv").open(encoding="utf-8", newline="") as stream:
        fields = {r["field"]: r for r in csv.DictReader(stream, strict=True)}
    assert json.loads(fields["provenance_json"]["value"]) == bounds["coordinates"]["provenance"]
    assert fields["data_identity"]["value"] == bounds["coordinates"]["dataIdentity"] == identity
    assert fields["crs"]["value"] == bounds["coordinates"]["coordinateReferenceSystem"] == '座標, "场景", Test'
    assert fields["source"]["value"] == bounds["sourcePath"] == '測量,工程 "A".ply'
    assert float(fields["diagonal"]["value"]) == bounds["globalDiagonal"] == 5
    assert bounds["coordinates"]["automaticDisplayShift"] and bounds["coordinates"]["displayScale"] == 8
    assert float(fields["display_shift"]["x"]) == -4000000.01 and float(fields["display_scale"]["value"]) == 8
    assert fields["unit_declared"]["value"] == ("true" if ratio is not None else "false")
    if ratio is None:
        assert "meters_per_coordinate" not in fields
        assert "physicalDiagonalMetres" not in bounds and "physicalSizeMetres" not in bounds
    else:
        assert bounds["physicalDiagonalMetres"] == 5 * ratio and float(fields["meters_per_coordinate"]["value"]) == ratio
    assert float(fields["reference_plane"]["value"]) == bounds["referencePlaneElevation"] == 10.5
    assert float(fields["minimum"]["x"]) == 4000000.01
    assert fields["minimum"]["unit"] == fields["reference_plane"]["unit"] == (unit if ratio else "u")
    assert [float(fields["size"][k]) for k in "xyz"] == [3., 4., 0.]
    return dict(case=folder.name, source=identity, input_unit=unit, check=status, rows=len(rows),
                report_sha256=before, csv_sha256=digest(table),
                coordinates_csv_sha256=digest(folder / "en_US.bounds.csv"),
                coordinates_json_sha256=digest(folder / "en_US.bounds.json"))


def dataset_case(probe, folder, unit, ratio, reference, distance, status, previous):
    fixture = ScaleVersionTests()
    try:
        fixture.setUp()
        if ratio is not None:
            # Start from the worker test's four generated 20x14 views in their source frame.
            views = [dict(view_id=v["view_id"], image_path=v["image_path"], K=v["K"],
                          pixel_coordinates="pixel_border", split=v["split"], c2w_opencv=v["source_c2w_opencv"])
                     for v in fixture.dataset["views"]]
            declaration = dict(status="source_declared", source_unit=unit, meters_per_unit=ratio,
                               evidence=[{"kind": "synthetic_control"}])
            data = dict(schema="gsw.camera_dataset/1", pose_policy="locked", source={"kind": "manual"},
                        views=views, scale=declaration, initialization=dict(
                            kind="random", seed=3, count=16, bounds=[[-.5] * 3, [.5] * 3], frame="source"))
            manifest = fixture.source / "camera_dataset.json"
            write_camera_dataset(data, manifest)
            write_camera_dataset(load_camera_dataset(fixture.source), manifest)
            fixture.dataset = load_camera_dataset(fixture.source)
        identity = fixture.dataset["data_identity"]
        request = dict(fixture.request, input_data_identity=identity,
                       constraints=observations(reference, distance, status))
        original = fixture.source_hashes()
        fixture.request_path = folder / "合成,測量.json"
        dump(fixture.request_path, request)
        saved = digest(fixture.request_path)
        path = folder / "report.json"
        code, result, log = fixture.run_worker("solve", report=path)
        assert code == 0 and digest(path) == result["reportSha256"], log
        fresh = load_camera_dataset(fixture.source)
        assert solver.validate_scale_solution(fresh, load(fixture.request_path), load(path)) == load(path)
        context = dict(kind="dataset", scale=dict(camera_dataset_summary(fresh)["scale"], source_name=LABEL))
        evidence = export(probe, folder, context, request, unit, ratio, status)
        fixture.request_path = folder / "reopened.json"
        replay = folder / "replayed.json"
        code, _, log = fixture.run_worker("solve", report=replay)
        assert code == 0 and replay.read_bytes() == path.read_bytes(), log
        if previous:
            fixture.request_path = previous / "reopened.json"
            previous_hash = digest(fixture.request_path)
            cross = folder / "unrelated.json"
            code, result, log = fixture.run_worker("solve", report=cross)
            assert code == 2 and result["code"] == "scale_constraints_dataset_identity_mismatch", log
            assert not cross.exists() and digest(fixture.request_path) == previous_hash
        assert fixture.source_hashes() == original and digest(folder / "合成,測量.json") == saved
        return evidence
    finally:
        fixture.doCleanups()


def main(probe):
    if not __debug__:
        raise SystemExit("Run with Python assertions enabled")
    results = []
    with tempfile.TemporaryDirectory() as temp:
        previous = None
        for name, unit, ratio, reference, distance, status in (
                ("one", "cm", .01, "cm", 250, "pass"),
                ("two", "mm", .001, "m", 2.5, "fail"),
                ("three", "unknown", None, "mm", 2500, "unverified")):
            folder = Path(temp) / name
            folder.mkdir()
            results.append(dataset_case(probe, folder, unit, ratio, reference, distance, status, previous))
            previous = folder
        assert len({case["source"] for case in results}) == 3

        # Only synthetic model envelopes here. No PLY loader, sidecars, assets or alignment.
        controls = [dict(id=f"標識 {i}", role="fit", kind="control", reference_id=f"控制 {i}",
                         reference_unit="mm", source_xyz=p, reference_xyz=[v * 500 for v in p],
                         provenance={"measurement_id": f"調査 {i}"})
                    for i, p in enumerate(([0, 0, 0], [0, 3, 0], [4, 0, 0]))]
        for name, extra, unit, ratio in (("model", [], "cm", .01), ("conflict", ["units mm"], "unknown", None)):
            folder = Path(temp) / name
            folder.mkdir()
            identity = hashlib.sha256(name.encode()).hexdigest()
            data = dict(schema="gsw.scale_input/1", data_identity=identity, views=[])
            request = dict(schema="gsw.scale_constraints/1", input_data_identity=identity, mode="scale_only",
                           input_frame="source", fit_tolerance_m=1e-8, constraints=controls)
            dump(folder / "report.json", solver.solve_scale_constraints(data, request))
            context = dict(kind="model", model=dict(header={"comments": ["units cm"]}, obj_info_units=extra,
                                                    sidecar=None), snapshot=dict(layer_id="層 A", source_name=LABEL))
            results.append(export(probe, folder, context, request, unit, ratio, "not_provided"))
    print(json.dumps(dict(locales=LOCALES, cases=results), indent=2))


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(strict=True))
