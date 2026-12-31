"""Public failure events preserve the original failure and completed files."""
import contextlib
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock


class TrainingFailureTests(unittest.TestCase):
    def test_typed_allocator_failure_is_distinct_from_reported_text_and_normal_exception(self):
        from native.worker.training_failure import training_failure_record
        class CudaAllocationFailure(RuntimeError):
            pass
        class TorchAllocationFailure(RuntimeError):
            pass
        torch = SimpleNamespace(cuda=SimpleNamespace(OutOfMemoryError=CudaAllocationFailure),
                                OutOfMemoryError=TorchAllocationFailure)
        typed = training_failure_record(CudaAllocationFailure('allocator failure'), '3dgs', torch)
        self.assertEqual(typed['kind'], 'cuda_oom')
        self.assertEqual(training_failure_record(TorchAllocationFailure('alias'), '2dgs', torch)['kind'], 'cuda_oom')
        reported = training_failure_record(RuntimeError('CUDA out of memory. Tried to allocate 16 bytes.'), '3dgs', torch)
        self.assertEqual(reported['kind'], 'cuda_oom_reported')
        self.assertEqual(training_failure_record(RuntimeError('ordinary source failure'), '2dgs', torch)['kind'], 'training_exception')
        self.assertEqual(training_failure_record(MemoryError('host memory'), '3dgs', torch)['kind'], 'training_exception')
        self.assertNotIn('last_completed_iteration', typed)
        self.assertNotIn('checkpoint_preserved', typed)

    def test_failure_boundary_reraises_same_exception_and_never_overwrites_last_checkpoint(self):
        from native.worker.training_failure import report_training_failure
        events = []
        failure = RuntimeError('ordinary failure after checkpoint')
        with tempfile.TemporaryDirectory(prefix='gsw-failure-') as temporary:
            checkpoint = Path(temporary) / 'ready.json'
            checkpoint.write_bytes(b'last successful complete state')
            with self.assertRaises(RuntimeError) as captured:
                with report_training_failure('2dgs', None, lambda prefix, event: events.append((prefix, event))):
                    raise failure
            self.assertIs(captured.exception, failure)
            self.assertEqual(checkpoint.read_bytes(), b'last successful complete state')
        self.assertEqual(len(events), 1)
        self.assertEqual(events[0][0], '[gsw-training-error]')
        self.assertEqual(events[0][1]['kind'], 'training_exception')

    def test_actual_owned_process_exits_failed_after_structured_event_and_traceback(self):
        repository = Path(__file__).resolve().parents[2]
        code = "import json;from native.worker.training_failure import report_training_failure\nwith report_training_failure('3dgs', None, lambda p,e: print(p+' '+json.dumps(e),flush=True)):\n raise RuntimeError('owned fixture normal error')"
        result = subprocess.run([sys.executable, '-B', '-c', code], cwd=str(repository),
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding='utf-8',
            creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0), timeout=15)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('RuntimeError: owned fixture normal error', result.stderr)
        line = result.stdout.strip()
        self.assertTrue(line.startswith('[gsw-training-error] '), line)
        event = json.loads(line.split(' ', 1)[1])
        self.assertEqual(event['backend'], '3dgs')
        self.assertEqual(event['kind'], 'training_exception')

    def test_installed_torch_typed_oom_is_classified_without_initializing_cuda(self):
        from native.worker.training_failure import report_training_failure
        try:
            import torch
        except ImportError:
            self.skipTest('Run under either supported training runtime for actual Torch exception types')
        exception_type = getattr(torch.cuda, 'OutOfMemoryError', getattr(torch, 'OutOfMemoryError', None))
        if exception_type is None:
            self.skipTest('This Torch version exposes only the explicitly inferred text fallback')
        initialized = torch.cuda.is_initialized()
        events = []
        with self.assertRaises(exception_type):
            with report_training_failure('3dgs', torch, lambda prefix, value: events.append(value)):
                raise exception_type('owned typed exception; no allocation')
        self.assertEqual(events[0]['kind'], 'cuda_oom')
        self.assertEqual(torch.cuda.is_initialized(), initialized)

    def test_manual_process_exit_and_broken_event_pipe_keep_original_exception_semantics(self):
        from native.worker.training_failure import report_training_failure
        events = []
        with self.assertRaises(SystemExit) as stopped:
            with report_training_failure('2dgs', None, lambda prefix, event: events.append(event)):
                raise SystemExit(75)
        self.assertEqual(stopped.exception.code, 75)
        self.assertEqual(events, [])
        original = RuntimeError('original training failure')
        def broken_pipe(prefix, event):
            raise BrokenPipeError('closed event pipe')
        with self.assertRaises(RuntimeError) as failed:
            with report_training_failure('3dgs', None, broken_pipe):
                raise original
        self.assertIs(failed.exception, original)


class TrainerExitDiagnosticsTests(unittest.TestCase):
    """Replay owned trainer output through the real job, worker and reconnect paths."""

    def _run_job(self, backend, lines, *, code=23, cancel=False, resume=True, earlier_lines=()):
        from native.backend import compute
        from native.worker import gsw_worker
        from native.worker.training_job_connection import inspect_job

        with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parents[2]) as directory:
            root = Path(directory)
            dataset, output, store = root / 'dataset', root / 'out', root / 'jobs'
            (dataset / 'images').mkdir(parents=True)
            (dataset / 'images/frame.png').write_bytes(b'owned reference')
            frame = {'file_path': 'images/frame',
                     'transform_matrix': [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]}
            for split, frames in [('train', [frame]), ('test', [])]:
                (dataset / ('transforms_' + split + '.json')).write_text(
                    json.dumps({'camera_angle_x': .8, 'frames': frames}), encoding='utf-8')
            control = dict(backend=backend, resume=resume, session='1' * 32, output=str(output / 'model'))
            job = dict(id='2' * 32, scene='owned', output_scene='model', backend=backend,
                       dataset_path=str(dataset), native_control=control, status='queued', stage='queued',
                       created_at=1, updated_at=1, log=[], cancel_requested=False, error=None)
            process = mock.Mock(stdout=io.StringIO(''.join(line + '\n' for line in lines)))
            process.poll.return_value = code
            observed = {}

            def finish():
                # Reproduce a stop racing the last output line, before the owner
                # consumes the exit. Do not kill or start any real process.
                observed.update(gsw_worker.status_telemetry(compute.job_snapshot(job)))
                if cancel:
                    compute.cancel_training(job['id'])
                elif code == 75:
                    from native.worker.training_checkpoint import TrainingCheckpoint
                    writer = SimpleNamespace(save=lambda state, stream: stream.write(b'owned pause fixture'))
                    TrainingCheckpoint(control['output'], control).save(writer, dict(
                        iteration=3, total=10, identity='owned', backend=backend, pause_reason='vram_pressure'))
                return code

            process.wait.side_effect = finish
            with mock.patch.multiple(compute, OUTPUT_DIR=output, TRAIN_JOBS_DIR=store,
                                     TRAIN_JOBS={job['id']: job}), \
                    mock.patch.object(compute, 'ensure_training_environment', return_value={
                        'python': 'owned-python', 'colmap': 'unused', 'two_dgs_dir': 'owned-2dgs'}), \
                    mock.patch.object(compute, 'training_env', return_value={}), \
                    mock.patch.object(compute, 'training_python', return_value='owned-python'), \
                    mock.patch.object(compute, 'sparse_adam_available', return_value=False), \
                    mock.patch.object(compute.subprocess, 'Popen', return_value=process) as launch:
                for line in earlier_lines:
                    compute.add_job_log(job, line)
                compute.run_training_job(job, run_convert=False, quality='quick', overwrite=False)
                launch.assert_called_once()
                self.assertEqual(Path(launch.call_args.args[0][1]).name,
                                 'two_dgs_train.py' if backend == '2dgs' else 'train.py')
                self.assertIsNone(job['process'])
                self.assertTrue(process.stdout.closed)
                self.assertIn(job['status'], ('failed', 'cancelled', 'paused'))
                output_log = io.StringIO()
                with contextlib.redirect_stdout(output_log):
                    state, error = gsw_worker.stream_job(compute.TRAIN_LOCK, compute.TRAIN_JOBS, job['id'])
                events = [json.loads(line.split(' ', 1)[1]) for line in output_log.getvalue().splitlines()
                          if line.startswith('[worker-event] ')]
                self.assertEqual(len(events), 1)
                event = events[0]
                self.assertEqual((state, error), (event['state'], job['error']))
                self.assertEqual(job['returncode'], 75 if code == 75 else 1)  # job result, not the child exit
                for line in (*earlier_lines, *lines):
                    self.assertIn(line, job['log'])
                replay = inspect_job(store, job['id'])
                self.assertEqual(replay['job']['error'], error)
                for field in ('state', 'stage', 'failureReason', 'generationIssue'):
                    self.assertEqual(replay['statusEvent'].get(field), event.get(field), field)
                return job, event, observed

    def test_renderer_refusal_survives_the_real_exception_wrapper_and_nonzero_exit(self):
        from native.worker.training_failure import report_training_failure
        from native.worker.training_runtime import NativeTrainingRuntime

        for backend in ('3dgs', '2dgs'):
            with self.subTest(backend=backend), mock.patch.dict(os.environ, {'GSW_TRAINING_LOSS_MODULE_PATH': ''}):
                lines = []

                def emit(prefix, event):
                    lines.append(prefix + ' ' + json.dumps(event, separators=(',', ':')))

                torch = SimpleNamespace(cuda=SimpleNamespace(is_available=lambda: False))
                runtime = NativeTrainingRuntime({'runtimeOptions': {'version': 2, 'execution': {
                    'engine': 'stock', 'image_staging': False}}}, torch, emit, backend)
                # A deliberately incompatible recorded renderer, not a claim
                # of FasterGS support for surfels. No optimizer or GPU is used.
                with self.assertRaisesRegex(ValueError, '^resume_renderer_environment_changed$'):
                    with report_training_failure(backend, torch, emit):
                        runtime.select_renderer(None, None, None, None, checkpoint_engine='fastergs')
                self.assertTrue(lines[-2].startswith('[gsw-training-acceleration] '))
                self.assertTrue(lines[-1].startswith('[gsw-training-error] '))
                lines.append('ValueError: resume_renderer_environment_changed')
                job, event, _ = self._run_job(backend, lines)
                self.assertEqual(event['state'], 'failed')
                self.assertEqual(event.get('generationIssue'), 'training_renderer_resume')
                self.assertEqual(event.get('failureReason'), 'training_exception')
                self.assertEqual(job['trainingFailure']['message'], 'resume_renderer_environment_changed')
                self.assertIn('resume_renderer_environment_changed', job['error'])
                self.assertIn('exit code 23', job['error'])
                self.assertNotIn('owned-python', job['error'])

    def test_current_trainer_failure_beats_quoted_foreign_or_malformed_output(self):
        from native.worker.training_failure import training_failure_record

        class AllocatorError(RuntimeError):
            pass

        torch = SimpleNamespace(OutOfMemoryError=AllocatorError)
        for backend, other in [('3dgs', '2dgs'), ('2dgs', '3dgs')]:
            for kind, error in [('cuda_oom', AllocatorError('owned-private-detail')),
                                ('cuda_oom_reported', RuntimeError('CUDA out of memory: owned-private-detail')),
                                ('training_exception', FileNotFoundError('owned-private-detail'))]:
                with self.subTest(backend=backend, kind=kind):
                    record = training_failure_record(error, backend, torch)
                    other_record = dict(record, kind='cuda_oom' if kind != 'cuda_oom' else 'training_exception')
                    tag = '[gsw-training-error] '
                    # tqdm writes to the merged stderr without a trailing newline.
                    progress = ('Training progress:  12%|#         | 12/100 [00:01<00:07, 12it/s]'
                                if kind == 'cuda_oom' else '')
                    lines = [tag + json.dumps(dict(other_record, backend=other)),
                             tag + json.dumps(dict(other_record, version=True)),
                             progress + tag + json.dumps(record),
                             'RuntimeError: ' + tag + json.dumps(other_record),
                             tag + json.dumps(other_record),  # continuation of a multiline traceback
                             'previous log: [gsw-training-acceleration] {"resumeBlocked":true}']
                    job, event, _ = self._run_job(backend, lines, resume=False)
                    self.assertEqual(event.get('failureReason'), kind)
                    self.assertEqual(event.get('generationIssue'),
                                     kind if kind == 'training_exception' else 'training_' + kind)
                    self.assertEqual(job['trainingFailure'], record)
                    self.assertIn(kind, job['error'])
                    if isinstance(error, FileNotFoundError):
                        self.assertIn('FileNotFoundError', job['error'])
                    self.assertIn('exit code 23', job['error'])
                    self.assertNotIn('owned-private-detail', job['error'])
                    self.assertNotIn('owned-private-detail', json.dumps(event))

    def test_unexplained_exit_does_not_reuse_an_earlier_stage_or_parse_a_traceback(self):
        from native.worker.training_failure import training_failure_record
        for backend in ('3dgs', '2dgs'):
            with self.subTest(backend=backend):
                old = '[gsw-training-error] ' + json.dumps(training_failure_record(
                    RuntimeError('CUDA out of memory'), backend))
                job, event, _ = self._run_job(
                    backend, ['ValueError: ' + old, old + ' tail', 'CUDA warning'],
                    earlier_lines=[old], resume=False, code=19)
                self.assertIn('exit code 19', job['error'])
                self.assertNotIn('trainingFailure', job)
                self.assertNotIn('failureReason', event)
                self.assertNotIn('generationIssue', event)

    def test_success_and_colmap_do_not_publish_training_failures(self):
        from native.backend import compute
        from native.worker.training_failure import training_failure_record

        for backend in ('3dgs', '2dgs'):
            record = training_failure_record(RuntimeError('CUDA out of memory'), backend)
            line = '[gsw-training-error] ' + json.dumps(record)
            for command, code in [(['owned-python', 'train.py'], 0), (['colmap.exe', 'mapper'], 9)]:
                with self.subTest(backend=backend, command=command):
                    job = {'backend': backend, 'log': []}
                    raw = line + '\nNo good initial image pair found\n'
                    process = mock.Mock(stdout=io.StringIO(raw), wait=mock.Mock(return_value=code))
                    with mock.patch.object(compute, 'training_env', return_value={}), \
                            mock.patch.object(compute.subprocess, 'Popen', return_value=process):
                        if code:
                            with self.assertRaisesRegex(RuntimeError, 'no good initial image pair'):
                                compute.run_logged(job, command, '.', backend)
                        else:
                            self.assertEqual(compute.run_logged(job, command, '.', backend), 0)
                    self.assertIn(line, job['log'])
                    self.assertNotIn('trainingFailure', job)
                    self.assertNotIn('generation_issue', job)

    def test_cancelled_trainer_does_not_publish_a_transient_or_sticky_oom(self):
        from native.worker.training_failure import training_failure_record
        for backend in ('3dgs', '2dgs'):
            with self.subTest(backend=backend):
                record = training_failure_record(RuntimeError('CUDA out of memory'), backend)
                line = '[gsw-training-error] ' + json.dumps(record)
                job, event, live = self._run_job(backend, [line], code=130, cancel=True)
                self.assertEqual(event['state'], 'cancelled')
                self.assertIn('cancelled', job['error'].lower())
                self.assertIn(line, job['log'])
                for status in (live, event):
                    self.assertNotIn('failureReason', status)
                    self.assertNotIn('generationIssue', status)

    def test_verified_resource_pause_beats_an_apparent_failure(self):
        from native.worker.training_failure import training_failure_record
        for backend in ('3dgs', '2dgs'):
            with self.subTest(backend=backend):
                record = training_failure_record(RuntimeError('CUDA out of memory'), backend)
                job, event, live = self._run_job(backend, ['[gsw-training-error] ' + json.dumps(record)], code=75)
                self.assertEqual(event['state'], 'paused')
                self.assertEqual(event.get('failureReason'), 'vram_pressure')
                self.assertEqual(event.get('generationIssue'), 'training_resource_pause')
                self.assertNotIn('trainingFailure', job)
                self.assertNotIn('failureReason', live)


if __name__ == '__main__':
    unittest.main()
