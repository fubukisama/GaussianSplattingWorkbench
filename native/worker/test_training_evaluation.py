"""CPU smoke tests of both trainers' real reporting code, with no CUDA renderer."""
import ast
import contextlib
import io
import math
from pathlib import Path
import random
import re
from types import SimpleNamespace
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
ENTRIES = {"3dgs": ROOT / "gaussian-splatting/train.py", "2dgs": ROOT / "native/worker/two_dgs_train.py"}


def entry(backend):
    # Like test_two_dgs_adapter, omit external renderer imports. On RC3 the
    # 2DGS renderer normally supplies its own image_utils, so use the vendored
    # Graphdeco utility as the CPU stand-in there, never as 2DGS GPU evidence.
    path = ENTRIES[backend]
    module = ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
    return module, path


def cpu_report(backend, train, val=(), test=(), exposure=False):
    import torch
    module, path = entry(backend)
    module.body = [node for node in module.body if isinstance(node, ast.FunctionDef)
                   and node.name == "training_report"]
    namespace = dict(torch=torch, Scene=object)
    utility = ROOT / "gaussian-splatting/utils/image_utils.py"
    exec(compile(utility.read_text(encoding="utf-8"), str(utility), "exec"), namespace)
    exec(compile(module, str(path), "exec"), namespace)
    scene = SimpleNamespace(getTrainCameras=lambda: train, getValCameras=lambda: val,
                            getTestCameras=lambda: test, gaussians=object())
    renders = []

    def render(camera, model, *args):
        renders.append((camera.image_name, args))
        return {"render": camera.prediction}

    original_to = torch.Tensor.to

    def cpu_to(tensor, *args, **kwargs):
        if args == ("cuda",):
            return tensor
        return original_to(tensor, *args, **kwargs)

    output = io.StringIO()
    tail = ((exposure,), exposure) if backend == "3dgs" else ((),)
    with torch.no_grad(), contextlib.redirect_stdout(output), patch.object(torch.Tensor, "to", cpu_to), \
            patch.object(torch.cuda, "empty_cache"):
        namespace["training_report"](None, 7, None, None, torch.nn.functional.l1_loss,
                                     0, [7], scene, render, *tail)
    return renders, {name: float(score) for name, score in
                     re.findall(r"Evaluating (\w+): .*?PSNR (\S+)", output.getvalue())}


def camera(name, prediction=None, target=None):
    import torch
    if prediction is None:
        prediction = torch.full((3, 2, 4), .5)
    if target is None:
        target = torch.zeros_like(prediction)
    return SimpleNamespace(image_name=name, original_image=target, prediction=prediction)


class TrainingEvaluationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import torch
        except ImportError:
            raise unittest.SkipTest("Training runtime with CPU Torch required")

    def test_training_subset_uses_distinct_indices_and_keeps_validation_and_test(self):
        for backend in ENTRIES:
            for count in (5, 1, 2, 4, 6, 10, 30):
                with self.subTest(backend=backend, count=count):
                    train = [camera(str(i)) for i in range(count)]
                    before, rng = list(train), random.getstate()
                    renders, scores = cpu_report(backend, train, [camera("val")], [camera("test")])
                    self.assertEqual(set(scores), {"train", "val", "test"})
                    self.assertEqual([name for name, _ in renders[:2]], ["val", "test"])
                    sample = [name for name, _ in renders[2:]]
                    self.assertEqual(len(set(sample)), min(5, count))
                    self.assertEqual(len(sample), min(5, count))
                    if count == 30:
                        self.assertEqual(sample, ["5", "10", "15", "20", "25"])
                    self.assertEqual(train, before)
                    self.assertEqual(random.getstate(), rng)

    def test_no_cameras_does_not_create_a_score_or_divide_by_zero(self):
        for backend in ENTRIES:
            with self.subTest(backend=backend):
                self.assertEqual(cpu_report(backend, []), ([], {}))

    def test_channel_and_resolution_weighted_psnr_over_entire_split(self):
        import torch
        red = torch.zeros(3, 2, 4)
        red[0] = 1
        # Eight channel errors of one over 24 + 48 channel samples.
        for backend in ENTRIES:
            with self.subTest(backend=backend):
                renders, scores = cpu_report(backend, [camera("train", red)],
                    val=[camera("red", red), camera("perfect", torch.zeros(3, 4, 4))])
                self.assertAlmostEqual(scores["train"], 4.771212547196624, places=5)
                self.assertAlmostEqual(scores["val"], 9.542425094393248, places=5)

    def test_invalid_or_broadcastable_target_cannot_report_a_score(self):
        import torch
        for backend in ENTRIES:
            for prediction, target in (
                (torch.zeros(3, 2, 4), torch.zeros(3, 1, 4)),
                (torch.zeros(3, 2, 4), torch.zeros(3, 2, 1)),
                (torch.empty(3, 0, 4), torch.empty(3, 0, 4)),
                (torch.full((3, 2, 4), float("inf")), torch.ones(3, 2, 4)),
                (torch.zeros(3, 2, 4), torch.full((3, 2, 4), float("nan")))):
                with self.subTest(backend=backend, shape=target.shape), self.assertRaises(ValueError):
                    cpu_report(backend, [camera("bad", prediction, target)])

    def test_exposure_crop_only_applies_to_legacy_views(self):
        import torch
        data = torch.ones(3, 2, 4)
        data[..., 2:] = .5
        held = camera("held", data)
        held.view_id, held.split = "v", "test"
        calls, scores = cpu_report("3dgs", [camera("legacy", data)], test=[held], exposure=True)
        self.assertEqual(calls, [("held", (False,)), ("legacy", (True,))])
        self.assertAlmostEqual(scores["test"], 2.04119982655925, places=5)
        self.assertAlmostEqual(scores["train"], 6.020599913279624, places=5)

    def test_sample_telemetry_is_strict_json_and_does_not_hide_an_rgb_error(self):
        import json
        import torch
        for backend in ENTRIES:
            for perfect in (False, True):
                with self.subTest(backend=backend, perfect=perfect):
                    module, path = entry(backend)
                    training = next(f for f in module.body if isinstance(f, ast.FunctionDef)
                                    and f.name == "training")
                    module.body = [node for node in ast.walk(training) if isinstance(node, ast.If)
                                   and any(isinstance(v, ast.Name) and v.id == "progress_interval"
                                           for v in ast.walk(node.test))]
                    self.assertEqual(len(module.body), 1)
                    events = {}
                    image = torch.zeros(3, 2, 4)
                    if not perfect:
                        image[0] = 1.
                    ns = dict(emit_gsw_event=events.__setitem__, torch=torch, image=image,
                              gt_image=torch.zeros_like(image), iteration=1, first_iter=1,
                              progress_interval=1, opt=SimpleNamespace(iterations=1),
                              loss=torch.tensor(0.), total_loss=torch.tensor(0.),
                              gaussians=SimpleNamespace(get_xyz=torch.ones(2, 3)),
                              iter_start=SimpleNamespace(elapsed_time=lambda _: 1.), iter_end=None,
                              time=SimpleNamespace(monotonic=lambda: 1.), training_started_at=0., started=0.)
                    utility = ROOT / "gaussian-splatting/utils/image_utils.py"
                    exec(compile(utility.read_text(encoding="utf-8"), str(utility), "exec"), ns)
                    with patch.object(torch.cuda, "synchronize"):
                        exec(compile(module, str(path), "exec"), ns)
                    sample = events["[gsw-training-metrics]"]
                    if perfect:
                        self.assertIsNone(sample["psnr"])
                        self.assertEqual(sample["psnr_reason"], "zero_mse")
                    else:
                        self.assertAlmostEqual(sample["psnr"], 4.771212547196624, places=5)
                    json.dumps(sample, allow_nan=False)

    def test_single_channel_targets_and_perfect_split_keep_their_semantics(self):
        import torch
        from native.worker.training_runtime import training_fit_metrics
        rgb = torch.full((3, 3, 5), .5)
        gray = torch.zeros(1, 3, 5)
        for backend in ENTRIES:
            with self.subTest(backend=backend):
                _, scores = cpu_report(backend, [camera("gray", rgb, gray)],
                                        test=[camera("perfect", rgb, rgb)])
                self.assertAlmostEqual(scores["train"], 6.020599913279624, places=5)
                self.assertEqual(scores["test"], math.inf)
        for invalid in (math.nan, math.inf):
            with self.assertRaises(ValueError):
                training_fit_metrics(torch, rgb, gray, torch.tensor(invalid))
            with self.assertRaises(ValueError):
                training_fit_metrics(torch, rgb * invalid, gray, torch.tensor(.1))

    def test_profile_records_psnr_protocol_without_claiming_validation(self):
        from native.worker.training_runtime import execution_quality_profile
        for backend in ENTRIES:
            with self.subTest(backend=backend):
                profile = execution_quality_profile(backend, {}, {}, {}, {}, {}, "stock", "stock")
                self.assertEqual(profile["validation"]["status"], "unverified")
                self.assertEqual(profile["validation"]["training_metric_scope"], "training_fit")
                self.assertEqual(profile["validation"].get("psnr_protocol"), "pooled_channel_mse_peak_1")
