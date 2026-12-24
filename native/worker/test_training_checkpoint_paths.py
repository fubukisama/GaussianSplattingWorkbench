"""Windows path acceptance using real Torch I/O and small CPU Adam fixtures.

Run the exact trainers' periodic boundary without importing CUDA rasterizers.
Native full-state tests compare the resumed trajectory, not just a PLY or a
loadable tensor. Never access a real project or start a real training job.
"""

import ast
import os
from pathlib import Path
import random
import tempfile
from types import SimpleNamespace
import unittest

import numpy as np
import torch

from native.worker import training_checkpoint as cp


REPOSITORY = Path(__file__).resolve().parents[2]
TRAINERS = {
    "3dgs": REPOSITORY / "gaussian-splatting/train.py",
    "2dgs": REPOSITORY / "native/worker/two_dgs_train.py",
}
DIRECTORIES = {"zh": "中文工程", "ja": "撮影プロジェクト"}
CAMERAS = ["a", "b", "c", "d"]
STOP, TOTAL = 3, 7


class AdamFixture:
    def __init__(self, backend):
        self.backend = backend
        self.value = torch.nn.Parameter(torch.tensor([0.3, -0.4]))
        self._exposure = torch.nn.Parameter(torch.tensor([0.8]))
        self.exposure_mapping = {"a": 0}
        self.pretrained_exposures = None
        self.setup()

    def setup(self):
        self.optimizer = torch.optim.Adam([self.value], lr=0.01)
        if self.backend == "3dgs":
            self.exposure_optimizer = torch.optim.Adam([self._exposure], lr=0.02)

    def capture(self):
        return self.value, self.optimizer.state_dict()

    def restore(self, state, _options):
        self.value, optimizer = state
        self.setup()
        self.optimizer.load_state_dict(optimizer)

    def advance(self, pending, count):
        picked = []
        for _ in range(count):
            if not pending:
                pending.extend(range(len(CAMERAS)))
            camera = pending.pop(random.randrange(len(pending)))
            picked.append(camera)
            prediction = self.value * self._exposure if self.backend == "3dgs" else self.value
            target = torch.rand(2) + np.random.random() + camera
            (prediction - target).square().sum().backward()
            self.optimizer.step()
            self.optimizer.zero_grad(set_to_none=True)
            if self.backend == "3dgs":
                self.exposure_optimizer.step()
                self.exposure_optimizer.zero_grad(set_to_none=True)
        return picked


def seed(value):
    random.seed(value)
    np.random.seed(value)
    torch.manual_seed(value)


def run_periodic_checkpoint(backend, output, model, torch_module=torch):
    path = TRAINERS[backend]
    program = ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
    training = next(node for node in program.body if isinstance(node, ast.FunctionDef) and node.name == "training")
    branches = [node for node in ast.walk(training)
                if isinstance(node, ast.If) and isinstance(node.test, ast.Compare)
                and isinstance(node.test.left, ast.Name) and node.test.left.id == "iteration"
                and any(isinstance(op, ast.In) for op in node.test.ops)
                and any(isinstance(right, ast.Name) and right.id == "checkpoint_iterations"
                        for right in node.test.comparators)]
    if len(branches) != 1:
        raise AssertionError("Expected exactly one actual trainer periodic checkpoint boundary")
    runtime = SimpleNamespace(profiler=SimpleNamespace(mark=lambda _stage: None))
    namespace = dict(torch=torch_module, os=os, Path=Path, iteration=STOP,
                     checkpoint_iterations=[STOP], scene=SimpleNamespace(model_path=str(output)),
                     gaussians=model, native_runtime=runtime, native_checkpoint=None, quality_training=None)
    exec(compile(ast.Module(body=branches, type_ignores=[]), str(path), "exec"), namespace)


class UnicodeCheckpointPathsTests(unittest.TestCase):
    def test_restricted_load_preserves_numpy_draws_and_cached_normal(self):
        # A raw NumPy array in an otherwise ordinary checkpoint needs a
        # non-default pickle global on modern Torch. Exercise both trainers.
        with tempfile.TemporaryDirectory() as temporary:
            for backend in TRAINERS:
                with self.subTest(backend=backend):
                    output = Path(temporary) / backend
                    store = cp.TrainingCheckpoint(output, dict(output=str(output), session="fixture", backend=backend))
                    seed(42)
                    model = AdamFixture(backend)
                    np.random.normal()  # Leave one Box-Muller value cached.
                    state = cp.capture_state(torch, np, model, STOP, TOTAL, "fixture",
                                             CAMERAS, [], 0.2, 0.1, 0.0, backend=backend)
                    expected = np.random.normal(size=1024)
                    store.save(torch, state)
                    _, path = cp.read_manifest(output)
                    loaded = torch.load(str(path), weights_only=True)
                    seed(999)
                    cp.restore_state(torch, np, AdamFixture(backend), SimpleNamespace(iterations=TOTAL),
                                     loaded, "fixture", CAMERAS, backend=backend)
                    np.testing.assert_array_equal(np.random.normal(size=1024), expected)

    def test_periodic_checkpoint_writes_in_place_in_each_trainer(self):
        with tempfile.TemporaryDirectory() as temporary:
            for backend in TRAINERS:
                for locale, name in DIRECTORIES.items():
                    with self.subTest(backend=backend, locale=locale):
                        output = Path(temporary) / backend / name / "output"
                        output.mkdir(parents=True)
                        model = AdamFixture(backend)
                        model.advance([], STOP)
                        run_periodic_checkpoint(backend, output, model)
                        destination = output / "chkpnt3.pth"
                        with destination.open("rb") as stream:
                            (value, optimizer), iteration = torch.load(stream)
                        self.assertEqual(iteration, STOP)
                        self.assertTrue(torch.equal(value, model.value))
                        self.assertEqual(optimizer["state"][0]["step"].item(), STOP)
                        self.assertEqual(list(output.iterdir()), [destination])

    def test_full_pause_and_quality_schedule_resume_in_each_path(self):
        with tempfile.TemporaryDirectory() as temporary:
            for backend in TRAINERS:
                for locale, name in DIRECTORIES.items():
                    for mode in ("pause", "scheduled"):
                        with self.subTest(backend=backend, locale=locale, mode=mode):
                            output = Path(temporary) / backend / name / mode
                            output.mkdir(parents=True)
                            control = dict(output=str(output), session="fixture", backend=backend)
                            opts = SimpleNamespace(iterations=TOTAL, position_lr_init=0.1,
                                                   position_lr_final=0.01, scaling_lr=0.1)
                            quality = None
                            if mode == "scheduled":
                                control["qualityPlan"] = {"version": 1}
                                quality = cp.prepare_quality_training(control, SimpleNamespace(), opts, backend)

                            seed(42)
                            reference = AdamFixture(backend)
                            expected_samples = reference.advance([], TOTAL)
                            seed(42)
                            interrupted, pending = AdamFixture(backend), []
                            if quality is not None:
                                quality.bind_model(interrupted)
                            first = interrupted.advance(pending, STOP)
                            state = cp.capture_state(torch, np, interrupted, STOP, TOTAL, "fixture",
                                                     CAMERAS, pending, 0.2, 0.1, 0.0, backend=backend)
                            store = cp.TrainingCheckpoint(output, control)
                            if mode == "pause":
                                manifest = store.save(torch, state)
                                reloaded = cp.TrainingCheckpoint(output, control).load(torch, "fixture")
                            else:
                                manifest = store.save_scheduled(torch, state)
                                reloaded = cp.TrainingCheckpoint(output, control).load_scheduled(torch, "fixture", STOP)
                            self.assertEqual((manifest["backend"], manifest["iteration"], manifest["total"]),
                                             (backend, STOP, TOTAL))
                            self.assertEqual(reloaded["model"][1]["state"][0]["step"].item(), STOP)
                            seed(999)
                            resumed = AdamFixture(backend)
                            if quality is not None:
                                fresh_quality = cp.prepare_quality_training(control, SimpleNamespace(), opts, backend)
                                fresh_quality.bind_model(resumed)
                            cp.restore_state(torch, np, resumed, opts, reloaded, "fixture", CAMERAS, backend=backend)
                            rest = resumed.advance(reloaded["pending_indices"], TOTAL - reloaded["iteration"])
                            self.assertEqual(first + rest, expected_samples)
                            self.assertTrue(torch.equal(resumed.value, reference.value))
                            optimizers = ["optimizer"]
                            if backend == "3dgs":
                                self.assertTrue(torch.equal(resumed._exposure, reference._exposure))
                                optimizers.append("exposure_optimizer")
                            for attr in optimizers:
                                old = getattr(reference, attr).state_dict()["state"][0]
                                new = getattr(resumed, attr).state_dict()["state"][0]
                                self.assertEqual(new["step"].item(), TOTAL)
                                for key in old:
                                    self.assertTrue(torch.equal(old[key], new[key]), (attr, key))

    def test_failed_periodic_save_preserves_previous_complete_file(self):
        def interrupted_writer(_value, stream):
            stream.write(b"incomplete checkpoint")
            raise OSError("owned fixture write failure")

        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / DIRECTORIES["zh"]
            output.mkdir()
            model = AdamFixture("3dgs")
            model.advance([], STOP)
            run_periodic_checkpoint("3dgs", output, model)
            target = output / "chkpnt3.pth"
            before = target.read_bytes()
            with self.assertRaisesRegex(OSError, "owned fixture write failure"):
                run_periodic_checkpoint("3dgs", output, model, SimpleNamespace(save=interrupted_writer))
            self.assertEqual(target.read_bytes(), before)
            self.assertEqual(list(output.iterdir()), [target])


if __name__ == "__main__":
    unittest.main()
