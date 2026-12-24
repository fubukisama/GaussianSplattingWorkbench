"""Recovery through public observer/coordinator APIs and owned CPU children only."""
import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from native.worker import test_training_batch as batch_fixture
from native.worker.training_batch_connection import (
    inspect_batch, request_batch_command, run_persistent_batch,
)
from native.worker.training_job_connection import process_identity


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write(path, obj):
    path.write_text(json.dumps(obj), encoding="utf-8")


class BatchRecoveryTests(unittest.TestCase):
    def setUp(self):
        self.fixture = batch_fixture.TrainingBatchWorkerTests(methodName="runTest")
        self.fixture.setUp()
        self.addCleanup(self.fixture.doCleanups)
        self.log = io.StringIO()
        stdout = contextlib.redirect_stdout(self.log)
        stdout.__enter__()
        self.addCleanup(stdout.__exit__, None, None, None)

    def plan_with_ended_owner(self, policy="stop", backend="3dgs"):
        request = self.fixture.pinned_request()
        request["run_policy"]["on_failure"] = policy
        request["base"]["backend"] = backend
        self.plan = self.fixture.create_public_plan(request)
        self.state_path = self.plan.with_name("state.json")
        self.lease_path = self.plan.with_name(".coordinator.json")
        self.ids = [item["id"] for item in read(self.plan)["runs"]]
        with subprocess.Popen([sys.executable, "-B", "-c", "import sys;sys.stdin.readline()"],
                stdin=subprocess.PIPE, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)) as owner:
            self.ended = process_identity(owner.pid)
            self.assertTrue(self.ended)
            owner.communicate(b"exit\n", timeout=5)

    def ended_report(self):
        # Reproduce reopening from another process after the coordinator exits.
        lease = read(self.lease_path)
        lease["coordinatorIdentity"] = self.ended
        write(self.lease_path, lease)
        return inspect_batch(self.plan)

    def run_then_stop(self, mode, operation="pause"):
        factory, calls, _ = self.fixture.fake_process_factory(mode)
        def start(command, **options):
            request_batch_command(self.plan, operation, inspect_batch(self.plan)["session"])
            return factory(command, **options)
        code = run_persistent_batch(self.plan, process_factory=start)
        self.assertEqual(len(calls), 1)
        return code

    def test_continue_policy_reopens_after_failure_and_between_run_pause(self):
        self.plan_with_ended_owner(policy="continue")
        self.assertEqual(self.run_then_stop("fail-first"), 76)
        report = self.ended_report()
        self.assertEqual(report["queueState"], "interrupted")
        self.assertEqual(report["pendingRunIds"], self.ids[1:])
        self.assertFalse(report["checkpointPreserved"])
        self.assertTrue(report["resumeAvailable"])
        factory, calls, _ = self.fixture.fake_process_factory()
        self.assertEqual(run_persistent_batch(self.plan, resume=True, process_factory=factory), 1)
        self.assertEqual(len(calls), 1)
        self.assertNotIn("--resume-training", calls[0])
        self.assertEqual(read(self.state_path)["runs"][self.ids[0]]["attempts"], 1)

    def test_source_change_does_not_offer_resume_or_rewrite_coordinator(self):
        from unittest.mock import patch
        from native.worker.training_batch_connection import list_batches
        self.plan_with_ended_owner()
        self.assertEqual(self.run_then_stop("done"), 76)
        self.assertTrue(self.ended_report()["resumeAvailable"])
        def snapshot():
            return {p: p.read_bytes() for p in self.plan.parent.rglob("*") if p.is_file()}
        before = snapshot()
        factory, calls, _ = self.fixture.fake_process_factory()
        foreign = dict(read(self.plan)["source_fingerprints"])
        foreign["native/backend/compute.py"] = "0" * 64
        for kw in ({"return_value": foreign}, {"side_effect": OSError("unreadable source")}):
            with patch("native.backend.training_batch_plan._source_fingerprints", **kw):
                for row in (inspect_batch(self.plan), list_batches(self.fixture.workspace)["batches"][0]):
                    self.assertFalse(row["resumeAvailable"])
                    self.assertIsNone(row["resumeBoundary"])
                    self.assertEqual(row["reason"], "batch_source_fingerprint_changed")
                with self.assertRaisesRegex(ValueError, "batch_source_fingerprint_changed"):
                    run_persistent_batch(self.plan, resume=True, process_factory=factory)
                self.assertEqual(calls, [])
                self.assertEqual(snapshot(), before)
        self.assertTrue(inspect_batch(self.plan)["resumeAvailable"])

    def test_sources_are_rechecked_after_the_session_gate(self):
        from unittest.mock import patch
        from native.worker.training_batch_connection import OutputSessionGate
        self.plan_with_ended_owner(backend="2dgs")
        self.assertEqual(self.run_then_stop("pause-first", "cancel"), 130)
        self.assertTrue(self.ended_report()["checkpointPreserved"])
        old = self.lease_path.read_bytes(), self.state_path.read_bytes()
        factory, calls, _ = self.fixture.fake_process_factory()
        original = OutputSessionGate.acquire
        sources = dict(read(self.plan)["source_fingerprints"])
        def acquire(gate):
            result = original(gate)
            sources.clear()
            return result
        with patch("native.backend.training_batch_plan._source_fingerprints", return_value=sources), \
                patch.object(OutputSessionGate, "acquire", acquire):
            with self.assertRaisesRegex(ValueError, "batch_source_fingerprint_changed"):
                run_persistent_batch(self.plan, resume=True, process_factory=factory)
        self.assertEqual(calls, [])
        self.assertEqual(old, (self.lease_path.read_bytes(), self.state_path.read_bytes()))
        self.assertTrue(inspect_batch(self.plan)["resumeAvailable"])

    def test_orphan_or_unverified_child_blocks_resume_even_when_owner_has_ended(self):
        self.plan_with_ended_owner()
        self.assertEqual(self.run_then_stop("done"), 76)
        self.assertTrue(self.ended_report()["resumeAvailable"])
        lease = read(self.lease_path)
        for identity in (process_identity(os.getpid()), None, {"pid": -1}):
            with self.subTest(identity=identity):
                lease["activeChild"] = {"identity": identity}
                write(self.lease_path, lease)
                before = self.lease_path.read_bytes(), self.state_path.read_bytes()
                report = inspect_batch(self.plan)
                self.assertFalse(report["controlAvailable"])
                self.assertFalse(report["resumeAvailable"])
                self.assertEqual(report["reason"], "batch_connection_active_child_unverified_or_live")
                self.assertEqual(before, (self.lease_path.read_bytes(), self.state_path.read_bytes()))

    def test_only_checkpoint_of_the_stopped_run_may_offer_resume(self):
        self.plan_with_ended_owner(backend="2dgs")
        self.assertEqual(self.run_then_stop("pause-first", "cancel"), 130)
        report = self.ended_report()
        self.assertTrue(report["resumeAvailable"])
        self.assertEqual(report["coordinator"]["executorReturncode"], 75)
        state = read(self.state_path)
        row = state["runs"][self.ids[0]]
        self.assertEqual(row["checkpoint"]["manifest"]["backend"], "2dgs")
        payload = self.plan.parent / row["checkpoint"]["artifacts"][1]["path"]
        original = payload.read_bytes()
        payload.write_bytes(b"")
        self.assertFalse(inspect_batch(self.plan)["resumeAvailable"])
        payload.write_bytes(original)
        state["active_run_id"] = self.ids[1]
        write(self.state_path, state)
        self.assertFalse(inspect_batch(self.plan)["resumeAvailable"])

    def test_reopen_after_owner_exit_before_the_pause_receipt_is_saved(self):
        self.plan_with_ended_owner()
        _, _, marker = self.fixture.fake_process_factory("pause-first")
        # Exit only the dedicated fixture process, after its own worker is
        # reaped. Leave both real locks and all real queue records untouched.
        script = self.fixture.root / "exit-after-reap.py"
        script.write_text("""import os, subprocess, sys
from native.worker.training_batch_connection import inspect_batch, request_batch_command, run_persistent_batch

class ExitAfterReap(subprocess.Popen):
    def wait(self, *args, **kwargs):
        code = super().wait(*args, **kwargs)
        if code == 75:
            os._exit(91)
        return code

def start(command, **options):
    request_batch_command(sys.argv[1], 'pause', inspect_batch(sys.argv[1])['session'])
    command = list(command)
    command[2] = sys.argv[2]
    return ExitAfterReap(command, **options)

sys.exit(run_persistent_batch(sys.argv[1], process_factory=start))
""", encoding="utf-8")
        paths = (str(self.fixture.repository), os.getenv("PYTHONPATH"))
        env = dict(os.environ, PYTHONPATH=os.pathsep.join(filter(None, paths)), GSW_BATCH_FIXTURE_MODE="pause-first",
                   GSW_BATCH_FIXTURE_MARKER=str(marker))
        observed = subprocess.run([sys.executable, "-B", str(script), str(self.plan),
            str(self.fixture.root / "owned-child.py")], cwd=self.fixture.root, env=env, timeout=15,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0), stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, encoding="utf-8")
        self.assertEqual(observed.returncode, 91, observed.stderr[-1024:])
        lock = self.plan.with_name(".run-lock.json")
        self.assertFalse(read(self.lease_path)["closed"])
        self.assertEqual(read(self.state_path)["status"], "running")
        self.assertNotIn("checkpoint", read(self.state_path)["runs"][self.ids[0]])
        before = self.lease_path.read_bytes(), self.state_path.read_bytes(), lock.read_bytes()
        report = inspect_batch(self.plan)
        self.assertEqual(report["liveness"], "ended")
        self.assertFalse(report["controlAvailable"])
        self.assertTrue(report["resumeAvailable"])
        self.assertEqual(before, (self.lease_path.read_bytes(), self.state_path.read_bytes(), lock.read_bytes()))
        factory, calls, _ = self.fixture.fake_process_factory()
        self.assertEqual(run_persistent_batch(self.plan, resume=True, process_factory=factory), 0)
        self.assertEqual(["--resume-training" in cmd for cmd in calls], [True, False])
        self.assertFalse(lock.exists())

    def test_broken_batch_does_not_hide_other_queues_and_missing_contract_blocks_resume(self):
        from native.worker.training_batch_connection import list_batches
        self.plan_with_ended_owner()
        self.assertEqual(self.run_then_stop("pause-first"), 75)
        self.assertTrue(self.ended_report()["resumeAvailable"])
        damaged = self.plan.parent.parent / ("e" * 32)
        damaged.mkdir()
        (damaged / "plan.json").write_bytes(b'{"schema":')
        inventory = list_batches(self.fixture.workspace)
        batches = {row["batchId"]: row for row in inventory["batches"]}
        self.assertTrue(batches[self.plan.parent.name]["resumeAvailable"])
        self.assertFalse(batches[damaged.name]["resumeAvailable"])
        self.assertFalse(batches[damaged.name]["controlAvailable"])
        self.assertEqual((damaged / "plan.json").read_bytes(), b'{"schema":')
        camera = self.plan.parent / "outputs" / self.ids[0] / "training-camera-contract.json"
        camera.rename(camera.with_suffix(".saved"))
        self.assertFalse(inspect_batch(self.plan)["resumeAvailable"])
        factory, calls, _ = self.fixture.fake_process_factory()
        with self.assertRaisesRegex(ValueError, "resume_evidence_incomplete"):
            run_persistent_batch(self.plan, resume=True, process_factory=factory)
        self.assertEqual(calls, [])

    def test_damaged_orphan_checkpoint_does_not_relabel_queue_or_lose_diagnostics(self):
        self.plan_with_ended_owner()
        self.assertEqual(self.run_then_stop("pause-first"), 75)
        self.ended_report()
        state = read(self.state_path)
        state["status"] = "running"
        active = state["runs"][self.ids[0]]
        active["status"] = "running"
        active.pop("returncode")
        checkpoint = active.pop("checkpoint")
        write(self.state_path, state)
        payload = self.plan.parent / checkpoint["artifacts"][1]["path"]
        original = payload.read_bytes()
        payload.write_bytes(b"!" + original[1:])
        before = self.state_path.read_bytes()
        factory, calls, _ = self.fixture.fake_process_factory()
        with self.assertRaisesRegex(ValueError, "checkpoint_unavailable"):
            run_persistent_batch(self.plan, resume=True, process_factory=factory)
        self.assertEqual(calls, [])
        self.assertEqual(self.state_path.read_bytes(), before)
        self.assertEqual(payload.read_bytes(), b"!" + original[1:])
        payload.write_bytes(original)
        self.assertEqual(run_persistent_batch(self.plan, resume=True, process_factory=factory), 0)

    def test_missing_active_child_evidence_and_relabelled_pending_cannot_overwrite_results(self):
        self.plan_with_ended_owner()
        self.assertEqual(self.run_then_stop("pause-first"), 75)
        self.ended_report()
        state, lease = read(self.state_path), read(self.lease_path)
        row = state["runs"][self.ids[0]]
        payload = self.plan.parent / row["checkpoint"]["artifacts"][1]["path"]
        factory, calls, _ = self.fixture.fake_process_factory()
        for problem in ("unidentified_writer", "pending_with_receipt", "pending_with_output"):
            with self.subTest(problem=problem):
                if problem == "unidentified_writer":
                    row.update(status="running")
                    state.update(status="running")
                    write(self.lease_path, dict(lease, closed=False, activeChild=None))
                else:
                    state.update(status="interrupted", active_run_id=None)
                    row.update(status="pending")
                    if problem == "pending_with_output":
                        row.clear()
                        row.update(status="pending", attempts=0, artifacts=[])
                    write(self.lease_path, lease)
                write(self.state_path, state)
                before = tuple(path.read_bytes() for path in (self.lease_path, self.state_path, payload))
                self.assertFalse(inspect_batch(self.plan)["resumeAvailable"])
                with self.assertRaisesRegex(ValueError, "active_child_unverified|resume_evidence_incomplete"):
                    run_persistent_batch(self.plan, resume=True, process_factory=factory)
                self.assertEqual(calls, [])
                self.assertEqual(before, tuple(path.read_bytes() for path in (self.lease_path, self.state_path, payload)))

    def test_second_pause_before_restart_retains_the_verified_optimizer_entry(self):
        self.plan_with_ended_owner()
        self.assertEqual(self.run_then_stop("pause-first"), 75)
        self.ended_report()
        state = read(self.state_path)
        # The executor can receive a pause immediately after a new resume
        # request, before it dispatches the already paused run.
        state.update(status="interrupted", active_run_id=None,
                     reason="pause_between_runs_no_optimizer_checkpoint")
        write(self.state_path, state)
        self.assertTrue(inspect_batch(self.plan)["resumeAvailable"])
        factory, calls, _ = self.fixture.fake_process_factory()
        self.assertEqual(run_persistent_batch(self.plan, resume=True, process_factory=factory), 0)
        self.assertEqual(["--resume-training" in cmd for cmd in calls], [True, False])

    def test_crash_after_last_verified_run_allows_finalize_without_retraining(self):
        self.plan_with_ended_owner()
        factory, calls, _ = self.fixture.fake_process_factory()
        self.assertEqual(run_persistent_batch(self.plan, process_factory=factory), 0)
        self.ended_report()
        state = read(self.state_path)
        state.update(status="running", active_run_id=None)
        write(self.state_path, state)
        calls.clear()
        self.assertTrue(inspect_batch(self.plan)["resumeAvailable"])
        self.assertEqual(run_persistent_batch(self.plan, resume=True, process_factory=factory), 0)
        self.assertEqual(calls, [])

    def test_damaged_control_inbox_cannot_abort_active_training(self):
        for bad in ('{"requestedAt":' + '9' * 400 + '}', '[' * 1300 + ']' * 1300):
            with self.subTest(prefix=bad[:10]):
                self.plan_with_ended_owner()
                factory, calls, _ = self.fixture.fake_process_factory()
                def start(command, **options):
                    report = inspect_batch(self.plan)
                    if not calls:
                        target = Path(report["commandPath"])
                        if bad.startswith("{"):
                            request = request_batch_command(self.plan, "pause", report["session"])
                            request.update(requestedAt=10**400)
                            write(target, request)
                        else:
                            target.write_text(bad, encoding="utf-8")
                    return factory(command, **options)
                self.assertEqual(run_persistent_batch(self.plan, process_factory=start), 0)
                self.assertEqual(len(calls), 2)
                self.assertEqual(read(self.state_path)["status"], "completed")
                self.assertEqual(len(read(self.lease_path)["rejectedCommands"]), 1)

    def test_malformed_progress_is_logged_and_next_progress_and_result_survive(self):
        self.plan_with_ended_owner()
        factory, calls, _ = self.fixture.fake_process_factory()
        script = self.fixture.root / "owned-child.py"
        bad = ['[worker-event] null', '[worker-event] {"type":"status","progressPercent":"bad"}',
               '[worker-event] {"version":1,"type":"status","state":"running","stage":"train","progressPercent":[]}']
        script.write_text("print(" + repr("\n".join(bad)) + ",flush=True)\n" +
                          script.read_text(encoding="utf-8"), encoding="utf-8")
        self.assertEqual(run_persistent_batch(self.plan, process_factory=factory), 0)
        self.assertEqual(len(calls), 2)
        for key in self.ids:
            data = (self.plan.parent / "logs" / (key + "-1.log")).read_text(encoding="utf-8")
            for line in bad:
                self.assertIn(line, data)
        events = [json.loads(line.split(" ", 1)[1]) for line in self.log.getvalue().splitlines()
                  if line.startswith("[worker-event] ")]
        self.assertEqual([event["progressPercent"] for event in events], [5, 50, 55, 100, 100])
        self.assertEqual(events[-1]["state"], "done")

    def test_child_cancel_exit_is_not_a_failure_or_a_new_checkpoint(self):
        self.plan_with_ended_owner()
        def cancel(command, **options):
            return subprocess.Popen([sys.executable, "-B", "-c", "raise SystemExit(130)"], **options)
        self.assertEqual(run_persistent_batch(self.plan, process_factory=cancel), 130)
        report = self.ended_report()
        self.assertEqual(report["queueState"], "cancelled")
        self.assertEqual(report["coordinatorOutcome"], "cancelled")
        self.assertFalse(report["resumeAvailable"])
        self.assertFalse(report["checkpointPreserved"])
        self.assertEqual(report["pendingRunIds"], self.ids[1:])

    def test_pause_without_new_manifest_reports_failure_not_an_acknowledged_checkpoint(self):
        self.plan_with_ended_owner()
        with self.assertRaisesRegex(ValueError, "checkpoint_unavailable"):
            self.run_then_stop("false-pause", "cancel")
        report = self.ended_report()
        self.assertEqual(report["queueState"], "failed")
        self.assertEqual(report["coordinatorOutcome"], "failed")
        self.assertFalse(report["resumeAvailable"])
        self.assertFalse(report["checkpointPreserved"])
        self.assertEqual(report["coordinator"]["lastCommand"]["acknowledgement"], "coordinator_ended")


class JobObservationTests(unittest.TestCase):
    def setUp(self):
        from native.worker.training_job_connection import WorkerConnection
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.store = Path(temp.name)
        self.job_id = "a" * 32
        self.session = "b" * 32
        self.output = self.store / "result"
        self.output.mkdir()
        control = {"session": self.session, "output": str(self.output), "backend": "2dgs"}
        self.row = self.store / (self.job_id + ".json")
        write(self.row, {"id": self.job_id, "backend": "2dgs", "status": "running",
                         "stage": "train", "native_control": control})
        self.worker = WorkerConnection(self.store, self.job_id, control)
        self.addCleanup(self.worker.close, "fixture_done")

    def test_stale_job_target_or_broken_command_allows_a_later_valid_request(self):
        from native.worker.training_job_connection import inspect_job, request_command
        identity = inspect_job(self.store, self.job_id)["workerIdentity"]
        for session, worker in (("f" * 32, identity), (self.session, dict(identity, pid=identity["pid"]+1))):
            with self.subTest(session=session):
                with self.assertRaisesRegex(ValueError, "session_changed"):
                    request_command(self.store, self.job_id, "stop", expected_session=session, expected_identity=worker)
                self.assertFalse(self.worker.command_path.exists())
        self.worker.command_path.write_text("[" * 1300 + "]" * 1300, encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "command_invalid"):
            self.worker.take_command()
        request_command(self.store, self.job_id, "pause", expected_session=self.session, expected_identity=identity)
        self.assertEqual(self.worker.take_command(), "pause")
        self.assertIsNone(self.worker.take_command())

    def test_malformed_closed_flag_cannot_authorize_a_command(self):
        from native.worker.training_job_connection import inspect_job, request_command
        lease = read(self.worker.path)
        for flag in (0, "false", None, {}):
            with self.subTest(flag=flag):
                write(self.worker.path, dict(lease, closed=flag))
                self.assertFalse(inspect_job(self.store, self.job_id)["controlAvailable"])
                with self.assertRaisesRegex(ValueError, "control_unavailable"):
                    request_command(self.store, self.job_id, "stop")
                self.assertFalse(self.worker.command_path.exists())

    def test_one_broken_job_does_not_hide_other_jobs_or_authorize_control(self):
        from native.worker.training_job_connection import list_jobs
        damaged = self.store / ("c" * 32 + ".json")
        damaged.write_bytes(b'{"status":')
        report = list_jobs(self.store)
        self.assertEqual(len(report["jobs"]), 2)
        live, bad = report["jobs"]
        self.assertEqual(live["jobId"], self.job_id)
        self.assertTrue(live["controlAvailable"])
        self.assertEqual(bad["jobId"], damaged.stem)
        self.assertFalse(bad["controlAvailable"])
        self.assertEqual(bad["liveness"], "unverified")
        self.assertEqual(damaged.read_bytes(), b'{"status":')

    def test_completed_job_cannot_offer_an_old_pause_and_damaged_ready_is_not_available(self):
        from native.worker.training_job_connection import inspect_job
        folder = self.output / ".gsw-resume"
        folder.mkdir()
        ready = folder / "ready.json"
        payload = folder / ("state-" + "c" * 32 + ".pth")
        payload.write_bytes(b"synthetic bytes, never deserialized")
        manifest = {"version": 1, "file": payload.name, "backend": "2dgs", "iteration": 5, "total": 10,
                    "sha256": hashlib.sha256(payload.read_bytes()).hexdigest(), "identity": "d" * 64}
        self.worker.close("paused")
        write(self.row, dict(read(self.row), status="paused"))
        for value in ({}, dict(manifest, version=0), dict(manifest, backend="3dgs"),
                      dict(manifest, iteration=10), dict(manifest, file="../preview.ply")):
            with self.subTest(value=value):
                write(ready, value)
                self.assertNotEqual(inspect_job(self.store, self.job_id)["checkpointState"], "available_unverified")
        write(ready, manifest)
        self.assertEqual(inspect_job(self.store, self.job_id)["checkpointState"], "available_unverified")
        write(self.row, dict(read(self.row), status="done"))
        self.assertNotEqual(inspect_job(self.store, self.job_id)["checkpointState"], "available_unverified")

    def test_explicit_quality_plan_identity_survives_observation_and_mismatch_blocks_resume(self):
        from native.worker.training_job_connection import inspect_job
        from native.worker.training_quality_plan import resolve_quality_plan
        plan = resolve_quality_plan({"version": 1}, backend="2dgs")
        row = read(self.row)
        row["native_control"]["qualityPlan"] = plan
        row["status"] = "paused"
        self.worker.close("paused")
        write(self.row, row)
        folder = self.output / ".gsw-resume"
        folder.mkdir()
        payload = folder / ("state-" + "a" * 32 + ".pth")
        payload.write_bytes(b"fixture")
        manifest = {"version": 1, "file": payload.name, "iteration": 5, "total": 10,
                    "backend": "2dgs", "sha256": hashlib.sha256(payload.read_bytes()).hexdigest(),
                    "identity": "f" * 64, "quality_plan": plan}
        ready = folder / "ready.json"
        write(ready, manifest)
        before = self.row.read_bytes(), ready.read_bytes()
        report = inspect_job(self.store, self.job_id)
        self.assertEqual(report["checkpointState"], "available_unverified")
        self.assertEqual(report["job"]["native_control"]["qualityPlan"], plan)
        self.assertEqual(before, (self.row.read_bytes(), ready.read_bytes()))
        write(ready, dict(manifest, quality_plan=dict(plan, plan_hash="0" * 64)))
        self.assertEqual(inspect_job(self.store, self.job_id)["checkpointState"], "metadata_invalid")
