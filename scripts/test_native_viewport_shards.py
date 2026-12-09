"""Remote CI contracts for disjoint real-window acceptance and fail-closed proof."""
from pathlib import Path
import json
import re
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import native_viewport_shards as shards


# Exact selector retained from the 65-case gate at 1464abd; used independently
# to prove that the source manifest's expansion did not substitute any case.
ORIGINAL = r"^(native_workspace_drop_(zh_CN|en_US|ja_JP)|native_scene_visibility_(zh_CN|en_US|ja_JP)_(light|dark)|workspace_scene_format|native_upstream_navigation_(zh_CN|en_US|ja_JP)|native_blender_viewport_presentation_(zh_CN|en_US|ja_JP)|native_persistent_orthographic_navigation|navigation_gizmo|native_edit_navigation_(zh_CN|en_US|ja_JP)|native_observation_navigation|native_light_observation_navigation|native_reference_axes_with_scene|native_point_streaming|blender_view_navigation|upload_drain_budget|native_translation_catalog|native_translation_validator_tests|native_viewport_locale_contract|native_training_performance_ui|native_quality_comparison_ui|native_quality_measurement_ui|native_scale_constraints_ui|native_training_batch_ui|native_training_batch_contract_(zh_CN|en_US|ja_JP)|native_training_batch_lifecycle|native_camera_scale_p1|native_training_performance_policy|native_training_preflight|native_processing_completion|native_language_(zh_CN|en_US|ja_JP)|native_resource_budget_hud|native_texture_text_masks|native_texture_text_(zh_CN|en_US|ja_JP)_(light|dark)|training_telemetry|native_scene_coordinates_(zh_CN|en_US|ja_JP)|native_geometry_product|native_initialization_editor_ui|native_initialization_dialog_ui|native_mesh_geometry_dialog_ui|native_general_reconstruction_contracts|native_general_version_adoption|native_mesh_generation)$"
IDENTITY = {"source": "a" * 40, "run": "123", "attempt": "1"}


def write_junit(path, names, status="run"):
    suite = ET.Element("testsuite", tests=str(len(names)), failures="0", skipped="0", disabled="0")
    for name in names:
        ET.SubElement(suite, "testcase", name=name, status=status)
    ET.ElementTree(suite).write(path, encoding="utf-8")


class ViewportShardsTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def fixture(self):
        for index, names in enumerate(shards.plan(), 1):
            directory = self.root / f"native-viewport-shard-1-{index}"
            directory.mkdir()
            (directory / "binding.json").write_text(
                json.dumps({**IDENTITY, "shard": index}), encoding="utf-8"
            )
            write_junit(directory / "results.xml", names)

    def test_all_65_original_cases_once_and_one_language_per_shard(self):
        parts = shards.plan()
        observed = [name for part in parts for name in part]
        self.assertEqual(len(observed), 65)
        self.assertEqual(len(set(observed)), 65)
        self.assertTrue(all(re.fullmatch(ORIGINAL, name) for name in observed))
        self.assertEqual(sorted(map(len, parts)), [21, 22, 22])
        for part in parts:
            self.assertEqual(sum(name.startswith("native_language_") for name in part), 1)

    def test_exact_real_result_shape_validates_all_shards(self):
        self.fixture()
        proof = shards.verify(self.root, IDENTITY)
        self.assertEqual(proof["passed"], 65)
        self.assertEqual(proof["source"], IDENTITY["source"])

    def test_missing_archive_is_not_a_pass(self):
        self.fixture()
        (self.root / "native-viewport-shard-1-3").rename(self.root / "different-attempt")
        with self.assertRaisesRegex(ValueError, "receipt directories"):
            shards.verify(self.root, IDENTITY)

    def test_another_workflow_attempt_is_rejected(self):
        self.fixture()
        binding = self.root / "native-viewport-shard-1-2/binding.json"
        binding.write_text(json.dumps({**IDENTITY, "shard": 2, "attempt": "2"}), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "binding"):
            shards.verify(self.root, IDENTITY)

    def test_same_test_count_cannot_mask_duplicate_or_substitute(self):
        self.fixture()
        names = shards.plan()[0]
        report = self.root / "native-viewport-shard-1-1/results.xml"
        for replacement in (names[1], shards.plan()[1][0]):
            with self.subTest(replacement=replacement):
                write_junit(report, [replacement, *names[1:]])
                with self.assertRaisesRegex(ValueError, "executed test set"):
                    shards.verify(self.root, IDENTITY)

    def test_skipped_and_failed_tests_are_not_coverage(self):
        self.fixture()
        report = self.root / "native-viewport-shard-1-1/results.xml"
        for status in ("notrun", "disabled", "fail"):
            with self.subTest(status=status):
                write_junit(report, shards.plan()[0], status=status)
                with self.assertRaisesRegex(ValueError, "did not pass"):
                    shards.verify(self.root, IDENTITY)

    def test_missing_discovered_case_is_not_eligible_to_run(self):
        expected = sorted({name for part in shards.plan() for name in part})
        ctest_json = {"tests": [{"name": name} for name in expected[1:]]}
        with self.assertRaisesRegex(ValueError, "discovered cases"):
            shards.check_discovery(ctest_json)


if __name__ == "__main__":
    unittest.main(verbosity=2)
