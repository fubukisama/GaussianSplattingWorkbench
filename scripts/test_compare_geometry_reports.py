# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Small v1 summary controls. No source assets, site packages or subprocesses."""
from contextlib import redirect_stderr, redirect_stdout
import csv
import hashlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from scripts.compare_geometry_reports import main


def digest(name):
    return hashlib.sha256(name.encode()).hexdigest()


def summary(label="A", distance=.125, seed=0, vertices=4):
    """Hand-built summaries of parallel point sets, with synthetic identity fields."""
    pose = dict(s=1, R=[[1, 0, 0], [0, 1, 0], [0, 0, 1]], t=[0, 0, 0], input_frame="wall", output_frame="wall")
    frame = dict(id="wall", unit="m")
    request = dict(schema="gsw.geometry_evaluation_request/1", sampling=dict(count=4, seed=seed),
                   coverage_threshold=.125, evaluation_frame=frame)
    sampling = dict(requested_count=4, seed=seed, generator="numpy.RandomState.MT19937", numpy_version="2.3.5",
                    mesh_sampling="triangle_area_weighted_uniform_barycentric", by_role={}, filters="none",
                    point_sampling="all_points_or_seeded_without_replacement", candidate_outside_roi=0,
                    reference_outside_roi=0, reference_grid_shape=None, reference_grid_definition=None)
    covered = 4 if distance <= .125 else 0
    report = dict(schema="gsw.geometry_evaluation/1", request=request, status="measured", evaluation_frame=frame,
                  sampling=sampling, alignment=dict(main="explicit_recorded_known_transforms", automatic_registration=False),
                  reference_independence=dict(basis="user_declared_provenance", same_file_or_alias_refused=True,
                                              external_provenance_independently_audited=False),
                  roi=dict(bounds=None, definition="query_samples_in_closed_aabb_targets_not_clipped",
                           count_semantics="requested_count_before_ROI_finite_samples_after_ROI"),
                  completeness=dict(threshold=.125, unit="m", covered_count=covered, missing_count=4-covered,
                                    reference_sample_count=4, coverage_fraction=covered/4),
                  artifacts=dict(distances=dict(path="distances.npz", sha256=digest("archive" + label))))
    for role, target, name in (("candidate", "reference", label), ("reference", "candidate", "ref")):
        provenance = {} if role == "candidate" else dict(role="independent_reference", source="synthetic")
        request[role] = dict(frame="wall", unit="m", path=name + ".ply", to_evaluation=pose, provenance=provenance)
        transform = dict(declared=pose, applied_once=True, declared_unit_conversion=1, scale_relative_to_unit_conversion=1,
                         authority="explicit_user_recorded_known_transform_not_automatically_fitted")
        report[role] = dict(frame="wall", unit="m", kind="points", transform=transform, provenance=provenance,
                            vertices=vertices, triangles=0, sha256=digest(name))
        used = seed if role == "candidate" else seed ^ 0x6A09E667
        sampling["by_role"][role] = dict(method="all_point_rows" if vertices == 4 else "point_rows_without_replacement",
                                         seed_used=None if vertices == 4 else used,
                                         weighting="equal_per_selected_row_including_duplicate_coordinates")
        report[role + "_to_" + target] = dict(
            definition="nearest_point_euclidean_numpy",
            statistics=dict(sample_count=4, finite_count=4, missing_or_nonfinite_count=0, rmse=distance,
                            aggregation="finite_distances_only_missing_count_and_completeness_reported_separately"))
    return report


def declarations(*rows, **fields):
    return {f"M{i}": dict(report_sha256=digest(json.dumps(row)), **fields) for i, row in enumerate(rows)}


class ComparisonTests(unittest.TestCase):
    def review(self, *rows, code=0, language=None, records=None, csv_labels=None):
        with tempfile.TemporaryDirectory() as folder:
            args = ["--json"] if language is None else ["--language", language]
            if csv_labels is not None:
                args = ["--csv"]
            originals = {}
            for i, data in enumerate(rows):
                path = Path(folder) / f"合成 {i}.json"
                originals[path] = json.dumps(data).encode()
                path.write_bytes(originals[path])
                label = csv_labels[i] if csv_labels is not None else f"M{i}"
                args.extend(["--report", label, str(path)])
            if records is not None:
                path = Path(folder) / "声明.json"
                originals[path] = json.dumps(records).encode()
                path.write_bytes(originals[path])
                args.extend(["--evaluator-records", str(path)])
            out, err = io.StringIO(), io.StringIO()
            with redirect_stdout(out), redirect_stderr(err):
                self.assertEqual(main(args), code, out.getvalue())
            self.assertEqual({p: p.read_bytes() for p in Path(folder).iterdir()}, originals)
            if csv_labels is not None:
                if code != 2:
                    self.assertEqual(err.getvalue().strip(), {0: "", 3: "unknown", 4: "not_comparable"}[code])
                return list(csv.reader(io.StringIO(out.getvalue())))
            if language:
                return out.getvalue()
            result = json.loads(out.getvalue())
            self.assertEqual(result["status"], {0: "comparable", 3: "unknown", 4: "not_comparable"}[code])
            if code:
                self.assertTrue(all("measurements" not in r for r in result["reports"]))
            return result

    def test_csv_order_labels_units_and_missing_distances(self):
        a, b = summary(), summary("B", .25)
        b["reference_to_candidate"]["statistics"].update(finite_count=3, missing_or_nonfinite_count=1)
        labels = ('方法 甲, "北"', "手法 乙")
        columns, first, second = self.review(a, b, csv_labels=labels)
        self.assertEqual(len(columns), 30)
        self.assertEqual(len(set(columns)), len(columns))
        self.assertEqual([len(first), len(second)], [len(columns)] * 2)
        self.assertEqual([first[0], second[0]], ["Label " + label for label in labels])
        self.assertNotIn(".ply", str([first, second]))
        self.assertNotIn("wall", first)
        self.assertNotIn("distances.npz", first)
        row = dict(zip(columns, second))
        self.assertEqual(row["report_sha256"], digest(json.dumps(b)))
        self.assertEqual(row["distances_sha256"], digest("archiveB"))
        self.assertEqual(row["reference_sha256"], digest("ref"))
        self.assertEqual((row["unit"], row["threshold"], row["seed"], row["reference_seed_used"]),
                         ("m", "0.125", "0", ""))
        self.assertEqual(row["evaluator_declaration_status"], "")
        for report, fields in zip(self.review(a, b)["reports"], (first, second)):
            cells = dict(zip(columns, fields))
            for key, measures in report["measurements"].items():
                prefix = "coverage" if key == "completeness" else key
                for name, value in measures.items():
                    self.assertEqual(cells[f"{prefix}_{name}"], str(value))

    def test_csv_header_only_for_refused_groups(self):
        a, b = summary(), summary("B")
        labels = ("M0", "M1")
        records = declarations(a, b, version="fiction-1")
        header, first, _ = self.review(a, b, csv_labels=labels, records=records)
        self.assertEqual(dict(zip(header, first))["evaluator_declaration_status"], "same")
        records["M1"]["version"] = "fiction-2"
        self.assertEqual(self.review(a, b, csv_labels=labels, records=records, code=4), [header])
        b["completeness"]["threshold"] = b["request"]["coverage_threshold"] = .25
        self.assertEqual(self.review(a, b, csv_labels=labels, code=4), [header])
        del b["sampling"]["by_role"]
        self.assertEqual(self.review(a, b, csv_labels=labels, code=3), [header])
        self.assertEqual(self.review(a, csv_labels=("M0",), code=2), [])

    def test_order_identity_and_coverage(self):
        result = self.review(summary("B", .25), summary(), summary("C", 0))
        self.assertEqual([r["label"] for r in result["reports"]], ["M0", "M1", "M2"])
        self.assertEqual([r["measurements"]["completeness"]["covered"] for r in result["reports"]], [0, 4, 4])
        self.assertEqual(result["reports"][1]["report_sha256"], digest(json.dumps(summary())))
        self.assertFalse(result["source_files_verified"] or result["reference_independence_verified"]
                         or result["paired_queries_verified"])
        self.assertNotIn("winner", result)

    def test_threshold_and_missing_are_separate(self):
        other = summary("B", .25)
        other["reference_to_candidate"]["statistics"].update(finite_count=3, missing_or_nonfinite_count=1)
        row = self.review(summary(), other)["reports"][1]["measurements"]
        self.assertEqual(row["completeness"], dict(covered=0, denominator=4, fraction=0,
                                                   finite_above_threshold=3, missing=1))

    def test_fixed_reference_and_different_candidate_row_counts(self):
        c = summary("C", 0)
        c["candidate"]["vertices"] = 3
        c["candidate_to_reference"]["statistics"].update(sample_count=3, finite_count=3)
        c["reference_to_candidate"]["statistics"]["rmse"] = .5
        c["completeness"].update(covered_count=3, missing_count=1, coverage_fraction=.75)
        row = self.review(summary(), c)["reports"][1]["measurements"]
        self.assertEqual(row["candidate_to_reference"]["samples"], 3)
        self.assertEqual(row["completeness"]["denominator"], 4)
        self.assertEqual(row["completeness"]["finite_above_threshold"], 1)

    def test_conflicts(self):
        for key in ("reference", "threshold", "sampling", "roi", "candidate_to_reference"):
            other = summary("B", .25)
            if key == "reference":
                other["reference"]["sha256"] = digest("different")
            elif key == "threshold":
                other["request"]["coverage_threshold"] = other["completeness"]["threshold"] = .2
            elif key == "sampling":
                other["sampling"]["numpy_version"] = "2.3.4"
            elif key == "roi":
                bounds = dict(frame="wall", unit="m", min=[0, 0, -1], max=[1, 1, 1])
                other["request"]["roi"] = other["roi"]["bounds"] = bounds
            else:
                other[key]["definition"] = "nearest_point_euclidean_scipy"
            self.assertIn(key, self.review(summary(), other, code=4)["mismatches"])
        self.assertIn("sampling", self.review(summary(), summary("B", seed=3), code=4)["mismatches"])

    def test_no_scores_on_old_incomplete_or_inconsistent_records(self):
        for path, value in [
            ("sampling.by_role", None), ("sampling.by_role.reference.weighting", None),
            ("schema", "gsw.geometry_evaluation/2"), ("status", "no_reconstruction"),
            ("reference.sha256", None), ("reference.transform.applied_once", False),
            ("candidate.transform.scale_relative_to_unit_conversion", 100),
            ("candidate.transform.declared.input_frame", "other"),
            ("completeness.reference_sample_count", 3), ("reference_to_candidate.statistics.finite_count", 0),
            ("candidate_to_reference.statistics.missing_or_nonfinite_count", 1)]:
            with self.subTest(field=path):
                row = obj = summary("B")
                *keys, field = path.split(".")
                for k in keys:
                    obj = obj[k]
                if value is None:
                    del obj[field]
                else:
                    obj[field] = value
                self.review(summary(), row, code=3)

    def test_sampling_roles_not_just_equality(self):
        a, b = summary(vertices=6), summary("B", vertices=6)
        self.review(a, b)
        for role, wrong_seed in (("candidate", False), ("reference", 0)):
            x = summary(vertices=6)
            x["sampling"]["by_role"][role]["seed_used"] = wrong_seed
            self.review(x, x, code=3)
        del a["sampling"]["by_role"]
        self.review(a, a, code=3)

    def test_explicit_evaluator_records_do_not_verify_builds(self):
        rows = summary(), summary("B", .25), summary("C", 0)
        old = self.review(*rows)
        self.assertNotIn("evaluator_declarations", old)
        for fields in (dict(version="fiction-1"), dict(source_sha256=digest("fiction")),
                       dict(version="fiction-1", source_sha256=digest("fiction"), environment="test-A")):
            records = declarations(*rows, **fields)
            result = self.review(*rows, records=records)
            self.assertEqual(result["evaluator_declarations"],
                             dict(status="same", verified=False, fields=sorted(fields),
                                  records_sha256=digest(json.dumps(records))))
            self.assertEqual(result["conditions"].pop("evaluator_declaration"), fields)
            del result["evaluator_declarations"]
            self.assertEqual(result, old)

    def test_evaluator_disagreement_even_for_identical_reports(self):
        rows = summary(), summary()
        for key, value in (("version", "fiction-2"), ("source_sha256", digest("other")), ("environment", "test-B")):
            records = declarations(*rows, version="fiction-1", source_sha256=digest("fiction"), environment="test-A")
            records["M1"][key] = value
            result = self.review(*rows, records=records, code=4)
            self.assertEqual(result["evaluator_declarations"]["status"], "different")
            self.assertEqual(result["mismatches"], ["evaluator_declaration"])
            self.assertEqual(result["reports"][1]["conditions"]["evaluator_declaration"][key], value)

    def test_incomplete_or_stale_evaluator_records(self):
        rows = summary(), summary("B")
        records = declarations(*rows, version="fiction-1")
        second = records["M1"]
        for item, index, issue in (
            (None, 1, "missing_declaration"), (dict(version="fiction-1"), 1, "missing_report_sha256"),
            (records["M0"], 1, "report_sha256_mismatch"), (dict(second, version=None), 1, "incomplete_declaration"),
            (dict(second, environment="test-A"), 0, "incomplete_declaration")
        ):
            result = self.review(*rows, records=dict(records, M1=item), code=3)
            self.assertEqual(result["evaluator_declarations"]["status"], "unknown")
            self.assertEqual(result["reports"][index]["evaluator_issue"], issue)
        for fields in (dict(environment="test-A"), dict(version="unknown"), dict(version="未知"), dict(version="不明")):
            self.review(*rows, records=declarations(*rows, **fields), code=3)
        self.review(*rows, records={}, code=3)

    def test_explicit_records_never_override_report_checks(self):
        a, b = summary(), summary("B")
        b["request"]["coverage_threshold"] = b["completeness"]["threshold"] = .2
        result = self.review(a, b, records=declarations(a, b, version="fiction-1"), code=4)
        self.assertEqual(result["mismatches"], ["threshold"])
        del b["sampling"]["by_role"]
        result = self.review(a, b, records=declarations(a, b, version="fiction-1"), code=3)
        self.assertEqual(result["reports"][1]["unknown"], "missing_by_role")

    def test_evaluator_table_and_input_errors(self):
        rows = summary(), summary("B")
        records = declarations(*rows, version="fiction-1")
        for lang, word in (("zh_CN", "实际版本未核实"), ("en_US", "Actual build unverified"), ("ja_JP", "実際の版は未確認")):
            self.assertIn(word, self.review(*rows, records=records, language=lang))
            self.assertIn("missing_declaration", self.review(*rows, records={}, language=lang, code=3))
        for bad in (dict(records, M2={}), dict(records, M1=dict(records["M1"], source_sha256="short")),
                    dict(records, M0=dict(records["M0"], verified=True)), []):
            self.review(*rows, language="en_US", records=bad, code=2)

    def test_table_languages_and_failure(self):
        for lang, word in (("zh_CN", "缺测"), ("en_US", "missing"), ("ja_JP", "欠測")):
            self.assertIn(word, self.review(summary(), summary("B"), language=lang))
            self.assertNotIn("RMSE", self.review(summary(), summary("B", seed=2), language=lang, code=4))
        self.review(summary(), language="zh_CN", code=2)


if __name__ == "__main__":
    unittest.main()
