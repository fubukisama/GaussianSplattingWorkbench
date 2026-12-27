"""Check real fixed-scale and scene reports on tiny synthetic data, with no GUI."""
import csv
import hashlib
import io
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
WORKER = ROOT / "native/worker/scale_constraints.py"
LOCALES = ("C", "en_US", "zh_CN", "ja_JP", "de_DE", "fr_FR")
POINTS = [[-8.125, -1.2345678901234567e-8, .1], [-5.125, -1.2345678901234567e-8, .1],
          [.12345678901234566, -.375, -5.123456789012345e-10],
          [.12345678901234566, .625, -5.123456789012345e-10]]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(args, locale):
    name = locale if locale == "C" else locale + ".UTF-8"
    result = subprocess.run(args, input=b"", capture_output=True, timeout=20, cwd=ROOT,
                            env=dict(os.environ, LC_ALL=name, LANG=name, PYTHONDONTWRITEBYTECODE="1"))
    if result.returncode:
        raise RuntimeError((locale, result.returncode, result.stdout, result.stderr))
    return json.loads(result.stdout.splitlines()[-1])


def solve(root, source, locale):
    inspection, request, solution = [root / f"{locale}-{n}.json" for n in ("inspect", "request", "solution")]
    cmd = [sys.executable, "-B", WORKER, "--model", source]
    receipt = run([*cmd, "--operation", "inspect", "--report", inspection], locale)
    assert receipt["success"] and receipt["reportSha256"] == digest(inspection)
    identity = receipt["inputDataIdentity"]
    # The two rows deliberately use different reference units. Keep the check first.
    rows = [
        dict(id="holdout", role="check", kind="distance", reference_id="B",
             source_a=POINTS[2], source_b=POINTS[3], reference_unit="cm",
             reference_distance=.20000000012345678, independent_of_fit=True, tolerance_m=5e-10,
             provenance=dict(source="second, independent", measurement_id="B")),
        dict(id="scale", role="fit", kind="distance", reference_id="A",
             source_a=POINTS[0], source_b=POINTS[1], reference_unit="mm",
             reference_distance=6., reference_sigma=.002500000000000001, weight=1.125,
             provenance=dict(source="synthetic ruler", measurement_id="A"))]
    cfg = dict(schema="gsw.scale_constraints/1", input_data_identity=identity, input_frame="source",
               mode="scale_only", fit_tolerance_m=1e-9, constraints=rows)
    request.write_text(json.dumps(cfg), encoding="utf-8")
    before = digest(request)
    solved = run([*cmd, "--operation", "solve", "--expected-identity", identity,
                  "--request", request, "--report", solution], locale)
    assert digest(request) == before and solved["success"] and solved["reportSha256"] == digest(solution)
    report = json.loads(solution.read_bytes())
    assert report["request"] == cfg and report["independent_checks"]["status"] == "pass"
    assert report["source_to_metric"]["s"] == .002
    return inspection, solution


def number(token, expected):
    assert float(token).hex() == float(expected).hex(), (token, expected)


def check_observations(path, solution, mm):
    raw = path.read_bytes()
    assert raw.startswith(b"\xef\xbb\xbf") and raw.count(b"\r\n") == 3
    reader = csv.DictReader(io.StringIO(raw.decode("utf-8-sig"), newline=""), strict=True)
    rows = list(reader)
    assert len(rows) == 2 and len(set(reader.fieldnames)) == len(reader.fieldnames)
    report = json.loads(solution.read_bytes())
    by_id = {row["id"]: row for role in ["fit", "independent_checks"]
             for row in report[role]["per_constraint"]}
    for i, line in enumerate(rows):
        assert None not in line and None not in line.values()
        src = report["request"]["constraints"][i]
        fit = by_id[src["id"]]
        assert line["constraint_id"] == src["id"] and line["role"] == src["role"]
        assert line["schema"] == "gsw.scale_observations/1" and json.loads(line["row_json"]) == src
        assert line["report_sha256"] == digest(solution)
        for field in ("input_data_identity", "solution_sha256", "request_sha256"):
            assert line[field] == report[field]
        assert line["input_unit"] == ("mm" if mm else "unknown")
        assert line["input_meters_per_unit"] == ("0.001" if mm else "")
        assert line["reference_unit"] == src["reference_unit"]
        for key in ("source_a", "source_b"):
            for axis, expected in zip("xyz", src[key]):
                number(line[key + "_" + axis], expected)
        number(line["solution_meters_per_source_unit"], .002)
        number(line["reference_distance"], src["reference_distance"])
        number(line["weight"], src.get("weight", 1))
        for field in ("tolerance_m", "predicted_distance_m", "signed_residual_m",
                      "residual_m", "numerical_allowance_m"):
            number(line[field], fit[field])
        if i == 0:
            assert line["reference_sigma"] == line["reference_sigma_m"] == ""
            number(line["signed_residual_m"], .002 - src["reference_distance"] * .01)
        else:
            number(line["reference_sigma"], src["reference_sigma"])
            number(line["reference_sigma_m"], src["reference_sigma"] * .001)
    return rows[0]["signed_residual_m"], len(reader.fieldnames)


def check_bounds(out, mm):
    with (out / "bounds.csv").open(encoding="utf-8", newline="") as stream:
        reader = csv.reader(stream, strict=True)
        assert next(reader) == ["field", "x", "y", "z", "value", "unit"]
        lines = list(reader)
    assert all(len(row) == 6 for row in lines)
    table = {row[0]: row for row in lines}
    assert len(lines) == len(table)
    report = json.loads((out / "bounds.json").read_bytes())
    coords = report["coordinates"]
    assert coords["unitDeclared"] is mm and coords["unit"] == ("millimetres" if mm else "unknown")
    assert table["unit_declared"][4] == ("true" if mm else "false")
    unit = "mm" if mm else "u"
    low, high = [min(axis) for axis in zip(*POINTS)], [max(axis) for axis in zip(*POINTS)]
    size = [b - a for a, b in zip(low, high)]
    center = [(a + b) * .5 for a, b in zip(low, high)]
    for key, expected, actual in [("minimum", low, coords["globalMinimum"]),
                                  ("maximum", high, coords["globalMaximum"]),
                                  ("center", center, report["globalCenter"]),
                                  ("size", size, report["globalSize"]),
                                  ("display_shift", [0., 0., 0.], coords["displayShift"])]:
        assert table[key][5] == unit and len(actual) == 3
        for col, val in enumerate(expected):
            number(table[key][1 + col], val)
            number(actual[col], val)
    diag = math.sqrt(size[0] ** 2 + size[1] ** 2 + size[2] ** 2)
    for key, field, expected in [("diagonal", "globalDiagonal", diag),
                                 ("reference_plane", "referencePlaneElevation", low[2])]:
        assert table[key][5] == unit
        number(table[key][4], expected)
        number(report[field], expected)
    if mm:
        assert table["meters_per_coordinate"][4:] == ["0.001", "m"]
        number(report["physicalDiagonalMetres"], diag * .001)
        assert report["physicalSizeMetres"] == [d * .001 for d in size]
    else:
        assert "meters_per_coordinate" not in table
        assert {"physicalDiagonalMetres", "physicalSizeMetres"}.isdisjoint(report)
    return table["diagonal"][4]


def check_fixture(root, probe, mm):
    root.mkdir()
    model = root / "points.ply"
    model.write_text("ply\nformat ascii 1.0\n" + ("comment units mm\n" if mm else "") +
                     "element vertex 4\nproperty double x\nproperty double y\nproperty double z\nend_header\n" +
                     "".join(" ".join(map(str, row)) + "\n" for row in POINTS), encoding="ascii")
    initial = digest(model)
    inspection, solution = solve(root, model, "C")
    other = solve(root, model, "de_DE")
    assert [p.read_bytes() for p in other] == [inspection.read_bytes(), solution.read_bytes()]
    before = {p: digest(p) for p in root.iterdir()}
    files = None
    locales = {}
    for name in LOCALES:
        out = root / ("output-" + name)
        display = run([probe, model, inspection, solution, out], name)
        assert display["locale"] == name, (name, display)
        assert display["decimal"] == ("," if name in ("fr_FR", "de_DE") else ".")
        locales[name] = display["decimal"]
        diag = check_bounds(out, mm)
        residual, columns = check_observations(out / "observations.csv", solution, mm)
        current = {p.name: p.read_bytes() for p in out.iterdir()}
        assert set(current) == {"bounds.csv", "bounds.json", "observations.csv"}
        if files is None:
            files = current
        assert current == files
        assert display["length_label"].endswith(" " + ("mm" if mm else "u"))
    assert digest(model) == initial and before == {p: digest(p) for p in before}
    return dict(input_unit="mm" if mm else "unknown", qt=display["qt"], locale_decimal=locales,
                display_length=display["length_label"], exported_diagonal=diag,
                signed_residual_m=residual, observation_columns=columns,
                source_sha256=initial, identical_exports_per_locale=len(files))


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit("Run without -O and pass the headless C++ probe path")
    exe = Path(sys.argv[1]).resolve(strict=True)
    with tempfile.TemporaryDirectory() as folder:
        results = [check_fixture(Path(folder) / name, exe, mm)
                   for name, mm in [("declared", True), ("undeclared", False)]]
        print(json.dumps(results, ensure_ascii=False, allow_nan=False, sort_keys=True, indent=2))
