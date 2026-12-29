# SPDX-License-Identifier: MIT
"""Synthetic PLY pair tests. The optional --rc151 is a trusted source checkout, never an archived path."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts import recompute_geometry_pair as tool
from native.backend.geometry_evaluation import GeometryEvaluationError

OLD = ROOT
ENGINE = "native/backend/geometry_evaluation.py"
WRAPPER = "scripts/run_geometry_with_record.py"
GUARD = "scripts/compare_geometry_reports.py"
PAIR = "scripts/recompute_geometry_pair.py"
OBSERVED = {}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def snapshot(root):
    return {p.relative_to(root): (p.stat().st_mtime_ns, digest(p)) for p in root.rglob("*") if p.is_file()}


def save(path, value):
    with path.open("x", encoding="utf8") as out:
        json.dump(value, out, allow_nan=False)
    return path


def read(path):
    return json.loads(path.read_bytes())


def invoke(root, *args, code=0, pipe=b""):
    run = subprocess.run([sys.executable, "-B", *args], cwd=root, input=pipe,
                         capture_output=True, timeout=30)
    if run.returncode != code:
        raise AssertionError((run.returncode, run.stdout, run.stderr))
    return json.loads(run.stdout)


def triangle(path, height, inner=False):
    corners = [(0, 0), (6, 0), (1, 4)] if inner else [(-8, -8), (18, -8), (-8, 20)]
    origin = 6123456.25
    with path.open("x", encoding="ascii") as out:
        out.write("ply\nformat ascii 1.0\nelement vertex 3\nproperty double x\nproperty double y\n"
                  "property double z\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n")
        for x, y in corners:
            out.write(f"{x+origin} {y-origin} {height+origin}\n")
        out.write("3 0 1 2\n")
    return path


class PairTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        cls.tmp = t = Path(temporary.name).resolve()
        cls.archive = a = t/"history"
        a.mkdir()
        cls.out = t/"fresh"
        cls.out.mkdir()
        gap = 1/512
        cls.ref = triangle(a/"ref.ply", gap, True)
        cls.a = triangle(a/"a.ply", 0.)
        cls.b = triangle(a/"b.ply", -gap)
        other = triangle(a/"second-ref.ply", gap*2, True)
        transform = dict(input_frame="site", output_frame="site", s=1, t=[0, 0, 0],
                         R=[[1, 0, 0], [0, 1, 0], [0, 0, 1]])
        def source(path):
            return dict(frame="site", unit="m", kind="mesh", to_evaluation=copy.deepcopy(transform),
                        path=str(path), sha256=digest(path))

        def run(key, **changes):
            label = "A" if key == "A" else "B"
            root = OLD if key == "A" else ROOT
            req = dict(schema="gsw.geometry_evaluation_request/1", evaluation_frame=dict(id="site", unit="m"),
                       coverage_threshold=gap, sampling=dict(seed=42, count=64),
                       candidate=source(cls.a if label == "A" else cls.b),
                       reference=source(cls.ref))
            req.update(changes)
            req["reference"]["provenance"] = dict(role="independent_reference", source="analytic")
            config = save(a/(key+".json"), req)
            folder = a/key
            row = invoke(root, WRAPPER, label, "--config", config, "--output-directory", folder)
            assert row[label]["source_sha256"] == digest(root/ENGINE)
            return folder/"report.json", row

        cls.ra, cls.left = run("A")
        cls.rb, cls.right = run("B")
        cls.records = save(a/"old-records.json", {**cls.left, **cls.right})
        moved = source(cls.b)
        moved["to_evaluation"]["t"][0] = 1
        cls.variants = {
            "seed": run("seed", sampling=dict(seed=43, count=64)),
            "threshold": run("threshold", coverage_threshold=gap*2),
            "reference": run("reference", reference=source(other)),
            "transform": run("transform", candidate=moved),
            "roi": run("roi", roi=dict(frame="site", unit="m", min=[-1e7]*3, max=[1e7]*3)),
        }
        # The recorded paths deliberately no longer exist. Only explicit paths can work.
        cls.ref = cls.ref.rename(t/"参照 面.ply")
        cls.a = cls.a.rename(t/"甲 a.ply")
        cls.b = cls.b.rename(t/"乙 b.ply")
        cls.initial = snapshot(a)
        cls.sources = {p: digest(p) for p in (cls.ref, cls.a, cls.b)}

    def tearDown(self):
        self.assertEqual(snapshot(self.archive), self.initial)
        self.assertEqual({p: digest(p) for p in self.sources}, self.sources)

    def args(self, name, *, report=None, records=None, b=None, ref=None, pin=None, source=None):
        records = records or self.records
        return ["--side", "A", self.ra, self.a, "--side", "B", report or self.rb, b or self.b,
                "--reference", ref or self.ref, "--evaluator-records", records,
                "--records-sha256", pin or digest(records), "--source-sha256", source or digest(ROOT/ENGINE),
                "--output-directory", self.out/name]

    def refuse(self, name, reason, **overrides):
        before = set(self.out.iterdir())
        state = invoke(ROOT, PAIR, *self.args(name, **overrides), code=2)
        self.assertFalse(state["complete"])
        self.assertEqual((state["status"], state["stage"], state["reason"]), ("incomplete", "preflight", reason))
        self.assertEqual(set(self.out.iterdir()), before)
        OBSERVED[name] = dict(exit=2, **state)

    def test_pair_and_source_records(self):
        prior_code = 4 if OLD != ROOT else 0
        prior = invoke(ROOT, GUARD, "--report", "A", self.ra, "--report", "B", self.rb,
                       "--evaluator-records", self.records, "--json", code=prior_code)
        if prior_code:
            self.assertEqual(prior["mismatches"], ["evaluator_declaration"])
            self.assertTrue(all("measurements" not in r for r in prior["reports"]))
        state = invoke(ROOT, PAIR, *self.args("ok"))
        self.assertTrue(state["complete"])
        self.assertEqual(state["priorDeclarations"], "different" if prior_code else "same")
        p = self.out/"ok"/"pair"
        self.assertEqual({f.name for f in p.iterdir()}, {"1","2","receipt.json","records.json","comparison.json"})
        result = read(p/"comparison.json")
        self.assertEqual(result["status"], "comparable")
        self.assertEqual(result["evaluator_declarations"]["status"], "same")
        self.assertFalse(result["evaluator_declarations"]["verified"])
        self.assertEqual(result, invoke(ROOT, GUARD, "--report", "A", p/"1/report.json",
            "--report", "B", p/"2/report.json", "--evaluator-records", p/"records.json", "--json"))
        rows = read(p/"records.json")
        receipt = read(p/"receipt.json")
        self.assertEqual(receipt["old_records_sha256"], digest(self.records))
        old_counts, new_counts = [], []
        for i, (label, old) in enumerate([("A", self.ra), ("B", self.rb)], 1):
            fresh = p/str(i)/"report.json"
            self.assertEqual(rows[label]["source_sha256"], digest(ROOT/ENGINE))
            self.assertEqual(rows[label]["report_sha256"], digest(fresh))
            self.assertEqual(receipt["sides"][i-1]["old_report_sha256"], digest(old))
            before, after = read(old), read(fresh)
            self.assertEqual(after["artifacts"]["distances"]["sha256"], digest(fresh.parent/"distances.npz"))
            for obj in (before, after):
                self.assertEqual(obj["completeness"]["reference_sample_count"], 64)
                self.assertFalse(obj["alignment"]["automatic_registration"])
                self.assertEqual(obj["reference"]["sha256"], digest(self.ref))
            old_counts.append(before["completeness"]["covered_count"])
            new_counts.append(after["completeness"]["covered_count"])
        self.assertEqual(old_counts, [60 if prior_code else 64, 0])
        self.assertEqual(new_counts, [64, 0])
        OBSERVED["pair"] = dict(oldComparisonExit=prior_code, oldCovered=old_counts, newCovered=new_counts,
                                denominator=64, newComparisonExit=0, **state)

    def test_protocol_conflicts(self):
        for key, (report, row) in self.variants.items():
            with self.subTest(key=key):
                data = save(self.tmp/(key+"-records.json"), {**self.left, **row})
                field = dict(seed="sampling", transform="candidate_frame_and_transform").get(key, key)
                self.refuse(key, "protocol_mismatch_"+field, report=report, records=data)

    def test_input_pins(self):
        self.refuse("wrong_candidate", "candidate_2_hash_mismatch", b=self.a)
        self.refuse("wrong_reference", "reference_hash_mismatch", ref=self.archive/"second-ref.ply")
        self.refuse("missing_candidate", "candidate_ply_required", b=self.tmp/"missing.ply")
        self.refuse("old_pin", "old_records_hash_mismatch", pin="0"*64)
        self.refuse("source_pin", "current_source_mismatch", source="0"*64)
        self.refuse("stale_report", "incomplete_old_declarations", report=self.variants["seed"][0])
        self.refuse("missing_declaration", "incomplete_old_declarations",
                    records=save(self.tmp/"only-a.json", self.left))
        data = read(self.rb)
        del data["sampling"]["by_role"]
        report = save(self.tmp/"incomplete.json", data)
        records = read(self.records)
        records["B"]["report_sha256"] = digest(report)
        self.refuse("missing_sampling", "invalid_or_incomplete_record",
                    report=report, records=save(self.tmp/"subset.json", records))

    def test_old_roi_denominator_cannot_silently_change(self):
        if OLD == ROOT:
            self.skipTest("Requires --rc151 for the prior sampling rule")
        # RC151 moved 4 of 64 points above this closed, exactly stored max-Z.
        t = self.tmp/"closed"
        t.mkdir()
        old_records = {}
        for label, path, report in (("A", self.a, self.ra), ("B", self.b, self.rb)):
            req = read(report)["request"]
            req["roi"] = dict(frame="site", unit="m", min=[-1e7]*3, max=[1e7, 1e7, 6123456.25 + 1/512])
            req["candidate"]["path"], req["reference"]["path"] = str(path), str(self.ref)
            config = save(t/(label+".json"), req)
            old_records.update(invoke(OLD, WRAPPER, label, "--config", config, "--output-directory", t/label))
            self.assertEqual(read(t/label/"report.json")["completeness"]["reference_sample_count"], 60)
        invoke(ROOT, WRAPPER, "check", "--config", t/"A.json", "--output-directory", t/"control")
        self.assertEqual(read(t/"control/report.json")["completeness"]["reference_sample_count"], 64)
        rec = save(t/"records.json", old_records)
        args = self.args("roi_count", report=t/"B/report.json", records=rec)
        args[2] = t/"A/report.json"
        old, outputs = snapshot(t), set(self.out.iterdir())
        state = invoke(ROOT, PAIR, *args, code=2)
        self.assertEqual((state["stage"], state["reason"]), ("run_1", "remeasurement_contract_changed"))
        self.assertEqual((snapshot(t), set(self.out.iterdir())), (old, outputs))
        OBSERVED["roi_count"] = dict(exit=2, oldDenominator=60, currentDenominator=64, **state)

    def test_current_point_pair(self):
        t = self.tmp/"points"
        t.mkdir()
        def points(name, z):
            path = t/(name+".ply")
            path.write_text("ply\nformat ascii 1.0\nelement vertex 2\nproperty double x\n"
                            f"property double y\nproperty double z\nend_header\n0 0 {z}\n1 0 {z}\n",
                            encoding="ascii")
            return path

        a, b, ref = points("first", 1/512), points("second", 1/256), points("ref", 0.)
        records = {}
        for label, path in (("A", a), ("B", b)):
            req = read(self.ra)["request"]
            for role, selected in (("candidate", path), ("reference", ref)):
                req[role].update(kind="points", path=str(selected), sha256=digest(selected))
            config = save(t/(label+".json"), req)
            records.update(invoke(ROOT, WRAPPER, label, "--config", config, "--output-directory", t/label))
        rec = save(t/"points.json", records)
        args = self.args("points", report=t/"B/report.json", records=rec, b=b, ref=ref)
        args[2:4] = [t/"A/report.json", a]
        old = snapshot(t)
        state = invoke(ROOT, PAIR, *args)
        self.assertEqual((state["complete"], state["priorDeclarations"]), (True, "same"))
        result = read(self.out/"points/pair/comparison.json")
        counts = [r["measurements"]["completeness"]["covered"] for r in result["reports"]]
        self.assertEqual(counts, [2, 0])
        self.assertEqual(old, snapshot(t))
        OBSERVED["points"] = dict(exit=0, covered=counts, denominator=2, **state)

    def test_cancel_and_retry(self):
        before = set(self.out.iterdir())
        state = invoke(ROOT, PAIR, *self.args("retry"), pipe=b"cancel\n", code=130)
        self.assertEqual(state["reason"], "geometry_evaluation_cancelled")
        self.assertEqual(set(self.out.iterdir()), before)
        OBSERVED["cancel"] = dict(exit=130, **state)
        self.assertTrue(invoke(ROOT, PAIR, *self.args("retry"))["complete"])
        saved = snapshot(self.out/"retry")
        self.refuse("retry", "new_directory_required")
        self.assertEqual(snapshot(self.out/"retry"), saved)

    def test_between_sides(self):
        # Deterministic interruption via the evaluator's normal polling callback,
        # after side 1 has really completed. Only a disposable copy is changed.
        from types import SimpleNamespace
        for change in (False, True):
            key = "changed_after_first" if change else "cancel_after_first"
            destination = self.out/key
            other = self.tmp/(key+".ply")
            other.write_bytes(self.b.read_bytes())
            args = SimpleNamespace(side=[("A", self.ra, self.a), ("B", self.rb, other)],
                reference=self.ref, evaluator_records=self.records, records_sha256=digest(self.records),
                source_sha256=digest(ROOT/ENGINE), output_directory=destination)
            state = {"stage": "preflight", "complete": False}
            before = set(self.out.iterdir())
            observed = []
            def poll():
                if state["stage"] == "run_2" and not observed:
                    observed.append(any(p.is_file() for p in self.out.glob("*/1/report.json")))
                    if not change:
                        return True
                    other.write_bytes(self.a.read_bytes())
                return False
            with self.assertRaises(GeometryEvaluationError) as failure:
                tool.recompute(args, state, poll)
            self.assertEqual(observed, [True])
            expected = "geometry_replay_input_mismatch" if change else "geometry_evaluation_cancelled"
            self.assertEqual(failure.exception.code, expected)
            self.assertEqual(set(self.out.iterdir()), before)
            self.assertFalse(state["complete"])
            OBSERVED[key] = dict(route="API polling", code=expected, partialOutput=False)
            other.write_bytes(self.b.read_bytes())
            self.assertTrue(invoke(ROOT, PAIR, *self.args(key, b=other))["complete"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rc151", type=Path, help="Explicit trusted baseline for the RC153 transition only")
    args = parser.parse_args()
    if args.rc151:
        OLD = args.rc151.resolve(strict=True)
        if digest(OLD/ENGINE) != "ab43aaf435970242719c6f984d0bf6f169b6db105fe0bc8a033cbce841796af5":
            parser.error("Expected the pinned RC151 geometry source")
        for file in (WRAPPER, "native/worker/geometry_evaluation.py", "native/worker/camera_import.py",
                     "native/backend/__init__.py", "native/backend/atomic_file.py"):
            if digest(OLD/file) != digest(ROOT/file):
                parser.error("Baseline adapters differ")
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(PairTests)
    summary = unittest.TextTestRunner(verbosity=2).run(suite)
    if not summary.wasSuccessful():
        sys.exit(1)
    print(json.dumps(dict(priorSource=digest(OLD/ENGINE), currentSource=digest(ROOT/ENGINE),
                          tests=summary.testsRun, observations=OBSERVED), indent=2))
