"""CPU-only checks of batch preparation and the input handed to each scene."""
import copy
import hashlib
import itertools
import json
import os
import shutil
import sys
from pathlib import Path
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from native.backend import camera_dataset
from native.worker import canonical_training as training, test_training_batch, training_batch
from native.worker.gsw_worker import load_configuration


class PreparedResolutionTests(unittest.TestCase):
    def setUp(self):
        # Reuse the worker's 16x12 synthetic dataset, without starting any trainer.
        self.fixture = test_training_batch.TrainingBatchWorkerTests()
        self.addCleanup(self.fixture.doCleanups)
        self.fixture.setUp()
        self.source = self.fixture.dataset
        self.output = self.fixture.root / "prepared"

    def snapshot(self):
        return {path: hashlib.sha256(path.read_bytes()).hexdigest()
                for folder in (self.source, self.output) for path in folder.rglob("*") if path.is_file()}

    def test_saved_plan_round_trips_both_backends_iterations_resolution_and_zero_seed(self):
        fixture = self.fixture
        request = fixture.pinned_request()
        axes = (["3dgs", "2dgs"], [1000, 1001], [1, 2], [0, 17])
        request["matrix"] = dict(zip(("backend", "trainOptions.iterations",
                                     "trainOptions.resolution", "trainingSeed"), axes))
        before = self.snapshot()
        code, response, log = fixture.cli("create-plan", request, "locked")
        self.assertEqual(code, 0, log)
        path = Path(response["planPath"])
        reopened = training_batch.load_training_batch_plan(path)
        self.assertEqual(reopened["state"]["status"], "ready")
        self.assertEqual(reopened["plan"]["plan_sha256"], reopened["saved"]["plan_sha256"])
        self.assertFalse((path.parent / "outputs").exists())
        records = {}
        for run in reopened["plan"]["runs"]:
            config = load_configuration(path.parent / "configs" / (run["id"] + ".json"))
            options = config["trainOptions"]
            key = config["backend"], options["iterations"], options["resolution"], config["trainingSeed"]
            records[key] = run["id"]
            self.assertEqual(config["cameraDatasetIdentity"], fixture.data["data_identity"])
            self.assertEqual(config["posePolicy"], "locked")
            self.assertEqual(config["resolutionPolicy"], "preserve" if key[2] == 1 else "manual")
            self.assertEqual(run["initialization"]["seed"], 7)
            self.assertEqual(run["splits"], fixture.data["splits"])
        self.assertEqual(set(records), set(itertools.product(*axes)))
        self.assertEqual(len(set(records.values())), 16)
        self.assertEqual(self.snapshot(), before)

    def test_omitting_seed_and_requesting_zero_have_the_same_effective_runs(self):
        request = self.fixture.pinned_request()
        request["matrix"] = {"backend": ["3dgs", "2dgs"]}

        def effective():
            plan = training_batch.prepare_training_batch(request, self.fixture.repository, self.fixture.workspace)
            return [(run["id"], run["configuration"]["trainingSeed"]) for run in plan["runs"]]

        default = effective()
        request["base"]["trainingSeed"] = 0
        self.assertEqual(default, effective())
        self.assertEqual([seed for _, seed in default], [0, 0])
        request["base"]["trainingSeed"] = 17
        self.assertTrue(set(key for key, _ in default).isdisjoint(key for key, _ in effective()))

    def test_reuse_requires_same_policy_even_if_dimensions_match(self):
        for first, second in ((1, 16), (16, 1)):
            with self.subTest(first=first, second=second):
                out = self.output / str(first)
                old = training.prepare_training_dataset(self.source, out, resolution=first)["contract"]
                fresh = training.prepare_training_dataset(self.source, resolution=second)
                self.assertEqual(old["views"][0]["training_size"], fresh["views"][0]["training_size"])
                self.assertNotEqual(old["resolution_policy"], fresh["resolution_policy"])
                before = self.snapshot()
                with self.assertRaisesRegex(ValueError, "camera preparation changed"):
                    training.prepare_training_dataset(self.source, out, resolution=second)
                self.assertEqual(training.prepare_training_dataset(
                    self.source, out, resolution=first)["contract"], old)
                self.assertEqual(self.snapshot(), before)

    def test_explicit_resolution_must_match_the_prepared_input_before_scene_creation(self):
        env = {"GSW_POSE_POLICY": "locked", "GSW_CAMERA_IMAGE_ROOT": str(self.source)}
        with patch.dict(os.environ, env), patch.object(training, "CanonicalScene") as scene:
            for initial, choices in ((1, (2, 4, 8, 16)), (2, (4, 1))):
                saved = training.prepare_training_dataset(self.source, self.output / str(initial), resolution=initial)
                before = self.snapshot()
                for backend, scale in itertools.product(("3dgs", "2dgs"), choices):
                    with self.subTest(backend=backend, saved=initial, resolution=scale):
                        args = SimpleNamespace(source_path=self.source, camera_manifest=saved["manifestPath"],
                                               resolution=scale)
                        scene.reset_mock()
                        with self.assertRaisesRegex(ValueError, "camera preparation changed"):
                            training.create_canonical_scene(args, None, backend)
                        scene.assert_not_called()
                self.assertEqual(self.snapshot(), before)

    def test_same_dimensions_cannot_reuse_changed_calibration(self):
        report = training.prepare_training_dataset(self.source, self.output, resolution=2)
        other = copy.deepcopy(self.fixture.data)
        # Both stored intrinsics describe this pixel-border fixture.
        for key in ("source_K", "K"):
            other["views"][0][key][0][0] = 11.5
        path = self.source / "edited.json"
        camera_dataset.write_camera_dataset(camera_dataset.refresh_dataset_identity(other), path)
        changed = camera_dataset.load_camera_dataset(path)
        self.assertNotEqual(changed["data_identity"], report["contract"]["input_data_identity"])
        before = self.snapshot()
        with self.assertRaisesRegex(ValueError, "camera preparation changed"):
            training.prepare_training_dataset(path, self.output, resolution=2)
        self.assertEqual(self.snapshot(), before)

    def test_matching_and_unspecified_resolutions_keep_saved_inputs_and_splits(self):
        report = training.prepare_training_dataset(self.source, self.output, resolution=2)
        before = self.snapshot()
        env = {"GSW_POSE_POLICY": "locked", "GSW_CAMERA_IMAGE_ROOT": str(self.source),
               "GSW_CAMERA_DATASET": report["manifestPath"]}
        with patch.dict(os.environ, env), patch.object(training, "CanonicalScene") as scene:
            for backend, resolution in itertools.product(("3dgs", "2dgs"), (2, None, -1)):
                with self.subTest(backend=backend, resolution=resolution):
                    args = SimpleNamespace(source_path=self.source)
                    if resolution is not None:
                        args.resolution = resolution
                    training.create_canonical_scene(args, None, backend)
                    selected = scene.call_args.args[2]
                    self.assertEqual(scene.call_args.args[3], backend)
                    self.assertEqual(selected["input_data_identity"], self.fixture.data["data_identity"])
                    self.assertEqual(selected["splits"], self.fixture.data["splits"])
                    self.assertEqual([v["training_size"] for v in selected["views"]], [[8, 6]] * 3)
                    self.assertEqual(selected["initialization"]["seed"], 7)
            self.assertEqual(scene.call_count, 6)
        self.assertEqual(self.snapshot(), before)


def inspect_pins(root, create):
    """Compare a synthetic saved plan and the checkpoint settings digest, without loading state."""
    from native.worker.training_checkpoint import training_identity

    source, prepared = root / "source", root / "prepared"
    if create:
        root.mkdir()  # Only use a fresh, explicitly requested fixture directory.
        fixture = test_training_batch.TrainingBatchWorkerTests()
        try:
            fixture.setUp()
            shutil.copytree(fixture.dataset, source)
            request = fixture.pinned_request()
            request["datasets"][0]["path"] = str(source)
            request["matrix"] = {"trainingSeed": [0]}
            request["base"]["trainOptions"]["resolution"] = 2
            training_batch.create_training_batch_plan(request, fixture.repository, root)
            training.prepare_training_dataset(source, prepared, resolution=2)
        finally:
            fixture.doCleanups()

    def files():
        return {path.relative_to(root).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                for path in root.rglob("*") if path.is_file()}

    saved = root / "fixture.json"
    if not create:
        original = json.loads(saved.read_text(encoding="utf-8"))
        if original["schema"] != "gsw.test.training_pins/1":
            raise ValueError("Expected the synthetic pin fixture")
    before = files()
    loaded = training.load_prepared_training_dataset(prepared / "training-camera-dataset.json", source)
    contract = json.loads((prepared / "training-camera-contract.json").read_text(encoding="utf-8"))
    if loaded["views"][0]["training_size"] != [8, 6] or loaded["views"] != contract["views"]:
        raise ValueError("Unexpected prepared views")
    settings = SimpleNamespace(source_path=str(source), model_path=str(root / "result"),
                               resolution=2, training_seed=0, _gsw_camera_contract=contract)
    identity = training_identity(settings, SimpleNamespace(iterations=1000), SimpleNamespace())
    plan_path, = (root / ".gsw").glob("training-batches/*/plan.json")
    try:
        status = training_batch.load_training_batch_plan(plan_path)["state"]["status"]
    except training_batch.TrainingBatchError as error:
        if error.code != "batch_source_fingerprint_changed":
            raise
        status = error.code
    if before != files():
        raise ValueError("Reading changed a fixture file")
    if create:
        original = dict(schema="gsw.test.training_pins/1", settings=identity, files=before)
        with saved.open("x", encoding="utf-8") as stream:
            json.dump(original, stream, sort_keys=True)
    elif original["files"] != {k: v for k, v in before.items() if k != saved.name}:
        raise ValueError("Original fixture bytes changed")
    print(json.dumps(dict(prepared_readable=True, settings_match=identity == original["settings"],
                          batch=status, inputs_unchanged=True), sort_keys=True))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] in ("--save-pins", "--read-pins"):
        inspect_pins(Path(sys.argv[2]).resolve(), sys.argv[1] == "--save-pins")
    else:
        unittest.main()
