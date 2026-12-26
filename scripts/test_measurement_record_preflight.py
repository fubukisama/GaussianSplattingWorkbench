"""Exercise the offline CLI using only the tiny synthetic record shipped with it."""

import csv
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


TOOL = Path(__file__).resolve().with_name("measurement_record_preflight.py")
EXAMPLE = TOOL.parents[1] / "docs/examples/camera-scale-p1/record-preflight"


class RecordTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.report = self.folder / "solution.json"
        self.table = self.folder / "observations.csv"
        self.blob = (EXAMPLE / self.report.name).read_bytes()
        self.report.write_bytes(self.blob)
        with (EXAMPLE / self.table.name).open(encoding="utf-8-sig", newline="") as stream:
            self.rows = list(csv.DictReader(stream))
        self.write(self.rows)

    def write(self, rows, fields=None):
        with self.table.open("w", encoding="utf-8-sig", newline="") as stream:
            writer = csv.DictWriter(stream, fields or self.rows[0].keys(), extrasaction="ignore")
            writer.writeheader()
            writer.writerows(rows)

    def run_case(self, status, field=None):
        def snapshot():
            return {p.name: p.read_bytes() for p in self.folder.iterdir()}

        before = snapshot()
        result = subprocess.run([sys.executable, "-B", str(TOOL), self.report.name, self.table.name],
                                cwd=self.folder, capture_output=True, text=True)
        self.assertEqual(before, snapshot())
        self.assertEqual(result.stderr, "")
        self.assertEqual(result.returncode, ["match", "mismatch", "unknown", "invalid"].index(status),
                         result.stdout)
        output = json.loads(result.stdout)
        self.assertEqual(output["pair_status"], status)
        if field:
            self.assertEqual(output["field"], field)
        return output

    def test_distinct_scales_and_unavailable_control(self):
        output = self.run_case("match")
        self.assertEqual(output["report_sha256"], hashlib.sha256(self.blob).hexdigest())
        self.assertEqual(output["rows"], 2)
        self.assertEqual(output["csv_input_meters_per_unit"], .01)
        self.assertEqual(output["solution_meters_per_source_unit"], .02)
        self.assertEqual(output["source_context_verification"], "unknown")
        self.assertEqual(output["independent_checks_status"], "unverified")
        self.assertEqual(output["model_geometry_accuracy"], "not_measured")
        self.assertEqual(output["unavailable_residuals"], 1)
        self.assertEqual([r["residual_m"] for r in self.rows], ["", "0"])

    def test_unknown_input_stays_unknown(self):
        self.write([dict(r, input_unit="unknown", input_scale_status="unknown", input_meters_per_unit="")
                    for r in self.rows])
        output = self.run_case("match")
        self.assertIsNone(output["csv_input_meters_per_unit"])
        self.assertEqual(output["csv_input_unit"], "unknown")

    def test_changed_csv_context_cannot_be_authenticated(self):
        self.write([dict(r, input_unit="mm", input_meters_per_unit="0.01") for r in self.rows])
        self.run_case("invalid")
        self.write([dict(r, input_unit="mm", input_meters_per_unit="0.001") for r in self.rows])
        output = self.run_case("match")
        self.assertEqual(output["source_context_verification"], "unknown")
        self.assertEqual(output["csv_input_unit"], "mm")
        self.assertEqual(output["solution_meters_per_source_unit"], .02)

    def test_same_name_changed_bytes_and_stale_identity(self):
        self.report.write_bytes(self.blob + b"\n")
        self.run_case("mismatch", "report_sha256")
        self.report.write_bytes(self.blob)
        first, second = self.rows
        for key in ("report_sha256", "solution_sha256", "request_sha256", "input_data_identity"):
            with self.subTest(key=key):
                self.write([first, dict(second, **{key: "a" * 64})])
                self.assertEqual(self.run_case("mismatch", key)["row_number"], 2)

    def test_recheck_internal_digests(self):
        for key in ("request", "canonical_request", "solution"):
            with self.subTest(key=key):
                report = json.loads(self.blob)
                if key == "solution":
                    report["source_to_metric"]["s"] = .01
                else:
                    report[key]["constraints"][0]["source_xyz"][1] = 2
                blob = json.dumps(report).encode()
                self.report.write_bytes(blob)
                self.write([dict(r, report_sha256=hashlib.sha256(blob).hexdigest()) for r in self.rows])
                self.run_case("mismatch", key + "_sha256")

    def test_missing_evidence_and_versions(self):
        for key in ("report_sha256", "row_json", "solution_sha256"):
            self.write(self.rows, [f for f in self.rows[0] if f != key])
            self.run_case("unknown", key)
        self.write([dict(self.rows[0], input_data_identity=""), self.rows[1]])
        self.run_case("unknown", "input_data_identity")
        self.write([dict(r, schema="gsw.scale_observations/2") for r in self.rows])
        self.run_case("unknown", "csv_schema")
        self.write(self.rows)
        for key, value, field in (("schema", "gsw.scale_solution/2", "report_schema"),
                                  ("solver_version", 2, "solver_version")):
            self.report.write_text(json.dumps(dict(json.loads(self.blob), **{key: value})), encoding="utf-8")
            self.run_case("unknown", field)
        self.report = self.folder / "missing.json"
        self.run_case("unknown", "missing_file")

    def test_empty_is_not_zero_and_coordinates_are_in_source_frame(self):
        first, second = self.rows
        for key, value in (("source_x", ""), ("source_y", "2"), ("reference_z", "0.03"),
                           ("reference_unit", "m"), ("reference_sigma", "0"), ("residual_m", "0"),
                           ("source_a_x", "0"), ("measurement_id", "1"), ("row_status", "pass"),
                           ("solution_meters_per_source_unit", "0.01"), ("independent_of_fit", "1"),
                           ("row_json", first["row_json"].replace(",30]", ",30.00000000000000001]")),
                           ("row_json", first["row_json"].replace("true", "1"))):
            with self.subTest(key=key):
                self.write([dict(first, **{key: value}), second])
                self.run_case("mismatch", key)
        self.write([first, dict(second, residual_m="")])
        self.run_case("mismatch", "residual_m")

    def test_order_and_context(self):
        first, second = self.rows
        for rows, field in (([second, first], "row_number"), ([first], "row_count"),
                            ([first, second, second], "row_count"),
                            ([first, dict(second, constraint_id="C1")], "constraint_id"),
                            ([first, dict(second, layer_id="other")], "layer_id")):
            self.write(rows)
            self.run_case("mismatch", field)
        self.write(self.rows, [*first, "role"])
        self.run_case("invalid", "duplicate_header")

    def test_numeric_anomalies(self):
        for token in ("NaN", "Infinity", "1e500", "1e-500"):
            self.report.write_bytes(self.blob.replace(b'"s": 0.02', b'"s": ' + token.encode()))
            self.run_case("invalid", "number")
        self.report.write_bytes(self.blob)
        self.write([dict(r, input_meters_per_unit="0") for r in self.rows])
        self.run_case("invalid", "input_meters_per_unit")
        self.write([self.rows[0], dict(self.rows[1], residual_m="NaN")])
        self.run_case("mismatch", "residual_m")


if __name__ == "__main__":
    unittest.main()
