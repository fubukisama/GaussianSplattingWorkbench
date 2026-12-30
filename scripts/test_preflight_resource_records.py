"""Synthetic records only. Run with python3 -IB scripts/test_preflight_resource_records.py."""
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest


TOOL = Path(__file__).with_name("preflight_resource_records.py")
lib = runpy.run_path(str(TOOL))
runtime = lib["config"]["normalize_runtime_options"]()
MIB = 1024**2


def training(backend="3dgs"):
    sample = dict(version=1, backend=backend, iteration=30, wall_step_ms=22,
                  stages_ms={"render": 8}, gpu_stages_ms={"render": 7},
                  torch_allocated_bytes=100*MIB, torch_reserved_bytes=140*MIB,
                  torch_peak_allocated_bytes=120*MIB, device_free_bytes=600*MIB,
                  device_total_bytes=4096*MIB, renderer_engine="stock", loss_engine="stock")
    growth = dict.fromkeys(lib["policy"]["GROWTH_INTEGER_FIELDS"], 0)
    growth.update(version=1, backend=backend, iteration=28, state="deferred", reason="vram_pressure",
                  candidate_counts_known=True, observation_valid=True, allowed=False, guard_enabled=True,
                  point_count=10000, transient_point_count=15000, final_point_count=13000,
                  clone_count=1000, split_count=2000, parameter_bytes=2000000, optimizer_state_bytes=4000000,
                  free_bytes=520*MIB, total_bytes=4096*MIB, spare_bytes=512*MIB,
                  available_bytes=8*MIB, additional_peak_bytes=12*MIB)
    return dict(version=2, backend=backend, policy=None, runtimeConfiguration=dict(runtime, backend=backend),
                requestedRuntimeOptions=runtime["requested"], entryMigration=None, runtimePolicyHistory=[],
                lastSample=sample, lastGrowth=growth, qualityMayBeConstrained=True)


def stress():
    sample = training("2dgs")["lastSample"]
    return dict(version=2, backend="2dgs", case="automatic", baseline_runtime=False,
                runtime_plan=dict(runtime=runtime, training_started=False), source_unchanged=True,
                source_hashes={"UNPUBLISHED_NAME": "unused"}, photos=8, warm_start_only=False,
                optimizer_resume=False, allocator_fraction_cap=0.75, returncode=0,
                training_started=True, timeout_pause_requested=False, duration_seconds=6.25,
                events=[dict(type="performance", payload=dict(sample, iteration=1)),
                        dict(type="performance", payload=sample)])


def memory_rows():
    return [dict(pid=42, timestamp=1700000000000, workingSetBytes=700, privateBytes=600,
                 observedDedicatedBytes=0, observedSharedBytes=0),
            dict(pid=42, timestamp=1700000001000, memoryProbeUnavailable=True),
            dict(pid=42, timestamp=1700000002000, workingSetBytes=500, privateBytes=800,
                 observedDedicatedBytes=0, observedSharedBytes=0)]


class Records(unittest.TestCase):
    def cli(self, docs, streams=(), expected=0):
        with tempfile.TemporaryDirectory() as root:
            cmd = [sys.executable, "-IB", str(TOOL)]
            original = {}
            for i, item in enumerate([*docs, *streams]):
                p = Path(root) / ("UNPUBLISHED_NAME" + str(i))
                text = item if isinstance(item, str) else json.dumps(item)
                original[p] = text.encode()
                p.write_bytes(original[p])
                if i >= len(docs):
                    cmd.append("--memory")
                cmd.append(str(p))
            child = subprocess.run(cmd, capture_output=True)
            self.assertEqual(child.returncode, expected, child.stderr or child.stdout)
            self.assertNotIn(b"UNPUBLISHED_NAME", child.stdout)
            self.assertEqual(original, {p: p.read_bytes() for p in Path(root).iterdir()})
            return json.loads(child.stdout)

    def test_step_and_budget(self):
        for backend in ("3dgs","2dgs"):
            r = lib["review"](training(backend))
            s, g = r["last_step"], r["last_growth"]
            self.assertEqual((s["iteration"], s["wall_step_ms"], g["iteration"]), (30,22,28))
            self.assertEqual(s["torch_peak_allocated_bytes"], 120*MIB)
            self.assertIsNone(s["torch_peak_at_iteration"])
            self.assertEqual(g["estimated_additional_peak_bytes"], 12*MIB)
            self.assertEqual(g["available_for_growth_bytes"], 8*MIB)
            self.assertEqual(r["reported_guard"]["minimum_spare_mib"], 512)
            self.assertIsNone(r["harness_duration_seconds"])

    def test_three_reports_are_not_ranked(self):
        docs = [training(), stress(), {"schema":"gsw.reconstruction_diagnostics_export/1","rows":[]}]
        r = self.cli(docs, expected=1)
        self.assertEqual(r["performance_ranking"], "unknown")
        self.assertEqual([v["status"] for v in r["reports"]], ["observed","observed","unknown"])
        self.assertEqual(r["reports"][1]["event_counts"]["performance"], 2)
        self.assertEqual(r["reports"][1]["harness_duration_seconds"], 6.25)
        self.assertEqual(r["reports"][1]["run_outcome"], "exit_zero")

    def test_skipped_and_missing(self):
        raw = training()
        raw["lastSample"]["version"] = 2
        docs = [raw, dict(runtime=runtime, training_started=False), dict(stress(), status="skipped"),
                dict(training(), lastSample=None), dict(training(), version=3),
                {"schema":"gsw.quality_benchmark_inspection/1","gpu_execution_performed":False}]
        self.assertTrue(all(r["status"] == "unknown" for r in self.cli(docs,expected=1)["reports"]))

    def test_no_gpu_and_bypass(self):
        raw = training()
        raw["lastSample"] = dict(version=1, backend="3dgs", iteration=1, wall_step_ms=0, stages_ms={})
        g = raw["lastGrowth"]
        g.update(dict.fromkeys(lib["policy"]["GROWTH_INTEGER_FIELDS"],0))
        g.update(iteration=1, state="bypassed", reason="guard_disabled", observation_valid=False,
                 guard_enabled=False, allowed=True, candidate_counts_known=False)
        raw.update(qualityMayBeConstrained=False, runtimeConfiguration=None)
        r = lib["review"](raw)
        self.assertIsNone(r["last_step"]["cuda_event_intervals_ms"])
        self.assertIsNone(r["last_step"]["torch_peak_allocated_bytes"])
        self.assertIsNone(r["last_growth"]["estimated_additional_peak_bytes"])
        self.assertIsNone(r["last_growth"]["observed_device_free_bytes"])

    def test_invalid_or_mismatched(self):
        docs = [dict(training(), backend="2dgs"), dict(stress(),duration_seconds=True),
                dict(training(),qualityMayBeConstrained=False), '{"version":2,"version":1}', "{"]
        for k,v in (("wall_step_ms",-1), ("iteration",True), ("torch_peak_allocated_bytes",1),
                    ("device_free_bytes",5000*MIB)):
            raw = training()
            raw["lastSample"][k] = v
            docs.append(raw)
        raw = training()
        raw["lastGrowth"]["available_bytes"] += 1
        docs.append(raw)
        self.assertTrue(all(r["status"] == "invalid" for r in self.cli(docs,expected=2)["reports"]))

    def test_unlinked_memory(self):
        rows = memory_rows()
        r = self.cli([dict(stress(),returncode=75)], ["\n".join(map(json.dumps,rows))], expected=1)
        self.assertEqual(r["reports"][0]["run_outcome"], "paused")
        m = r["memory_streams"][0]
        self.assertEqual((m["samples"],m["probe_unavailable"],m["run_link"]), (2,1,"unknown"))
        self.assertIsNone(m["sampled_maxima"]["observedDedicatedBytes"])
        self.assertEqual(m["sampled_maxima"]["workingSetBytes"]["sample_unix_ms"],rows[0]["timestamp"])
        self.assertEqual(m["sampled_maxima"]["privateBytes"]["sample_unix_ms"],rows[2]["timestamp"])

    def test_partial_and_plan(self):
        docs = [dict(stress(), source_unchanged=False), stress()["runtime_plan"], training()]
        report = self.cli(docs, expected=1)
        self.assertEqual([r["status"] for r in report["reports"]], ["partial", "unknown", "observed"])
        self.assertEqual(report["reports"][0]["allocator_fraction_cap"], 0.75)

    def test_separate_counter_peaks(self):
        a, b, c = memory_rows()
        a.update(observedDedicatedBytes=900, observedSharedBytes=100)
        c.update(observedDedicatedBytes=600, observedSharedBytes=200)
        m = lib["memory"]("\n".join(map(json.dumps,[a,b,c])))["sampled_maxima"]
        self.assertEqual(m["observedDedicatedBytes"]["sample_unix_ms"], a["timestamp"])
        self.assertEqual(m["observedSharedBytes"]["sample_unix_ms"], c["timestamp"])

    def test_memory_gaps_and_order(self):
        a,b,c = memory_rows()
        lines = lambda rows: "\n".join(map(json.dumps,rows))
        streams = [lines([b]), lines([a,dict(c,pid=43)]), lines([c,a])]
        result = self.cli([],streams,expected=2)
        self.assertEqual([r["status"] for r in result["memory_streams"]], ["unknown","invalid","invalid"])


if __name__ == "__main__":
    unittest.main()
