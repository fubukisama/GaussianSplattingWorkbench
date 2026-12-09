"""Run disjoint subsets of the original Windows viewport gate; prove 65/65."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET


# The exact expansion of the original Native Windows viewport -R filter.
CASES = (
    "blender_view_navigation",
    "native_blender_viewport_presentation_en_US",
    "native_blender_viewport_presentation_ja_JP",
    "native_blender_viewport_presentation_zh_CN",
    "native_camera_scale_p1",
    "native_edit_navigation_en_US",
    "native_edit_navigation_ja_JP",
    "native_edit_navigation_zh_CN",
    "native_general_reconstruction_contracts",
    "native_general_version_adoption",
    "native_geometry_product",
    "native_initialization_dialog_ui",
    "native_initialization_editor_ui",
    "native_language_en_US",
    "native_language_ja_JP",
    "native_language_zh_CN",
    "native_light_observation_navigation",
    "native_mesh_generation",
    "native_mesh_geometry_dialog_ui",
    "native_observation_navigation",
    "native_persistent_orthographic_navigation",
    "native_point_streaming",
    "native_processing_completion",
    "native_quality_comparison_ui",
    "native_quality_measurement_ui",
    "native_reference_axes_with_scene",
    "native_resource_budget_hud",
    "native_scale_constraints_ui",
    "native_scene_coordinates_en_US",
    "native_scene_coordinates_ja_JP",
    "native_scene_coordinates_zh_CN",
    "native_scene_visibility_en_US_dark",
    "native_scene_visibility_en_US_light",
    "native_scene_visibility_ja_JP_dark",
    "native_scene_visibility_ja_JP_light",
    "native_scene_visibility_zh_CN_dark",
    "native_scene_visibility_zh_CN_light",
    "native_texture_text_en_US_dark",
    "native_texture_text_en_US_light",
    "native_texture_text_ja_JP_dark",
    "native_texture_text_ja_JP_light",
    "native_texture_text_masks",
    "native_texture_text_zh_CN_dark",
    "native_texture_text_zh_CN_light",
    "native_training_batch_contract_en_US",
    "native_training_batch_contract_ja_JP",
    "native_training_batch_contract_zh_CN",
    "native_training_batch_lifecycle",
    "native_training_batch_ui",
    "native_training_performance_policy",
    "native_training_performance_ui",
    "native_training_preflight",
    "native_translation_catalog",
    "native_translation_validator_tests",
    "native_upstream_navigation_en_US",
    "native_upstream_navigation_ja_JP",
    "native_upstream_navigation_zh_CN",
    "native_viewport_locale_contract",
    "native_workspace_drop_en_US",
    "native_workspace_drop_ja_JP",
    "native_workspace_drop_zh_CN",
    "navigation_gizmo",
    "training_telemetry",
    "upload_drain_budget",
    "workspace_scene_format",
)
LONG_LANGUAGE = ("native_language_en_US", "native_language_ja_JP", "native_language_zh_CN")


def plan():
    if len(CASES) != 65 or len(set(CASES)) != 65 or not set(LONG_LANGUAGE) <= set(CASES):
        raise ValueError("viewport baseline must contain the original 65 unique cases")
    # The previous hosted log measured each language-window case at >190 s.
    # Spread those across independent runners, then stride the rest stably.
    other = sorted(set(CASES) - set(LONG_LANGUAGE))
    return [tuple(sorted((name, *other[index::3]))) for index, name in enumerate(LONG_LANGUAGE)]


def selector(names):
    if not names or any(not re.fullmatch(r"[a-zA-Z0-9_]+", name) for name in names):
        raise ValueError("invalid viewport test name")
    return "^(" + "|".join(names) + ")$"


def check_discovery(catalog):
    discovered = [entry["name"] for entry in catalog["tests"]]
    if sorted(discovered) != sorted(CASES):
        raise ValueError("CTest discovered cases differ from the original 65-case gate")


def check_junit(report, expected):
    if not report.is_file() or report.stat().st_size > 64 * 1024 * 1024:
        raise ValueError("missing or oversized viewport JUnit report")
    suite = ET.parse(report).getroot()
    if (suite.tag != "testsuite" or suite.get("tests") != str(len(expected))
            or any(suite.get(key, "0") != "0" for key in ("failures", "errors", "skipped", "disabled"))):
        raise ValueError("viewport JUnit suite did not pass")
    cases = suite.findall("testcase")
    actual = sorted(case.get("name", "") for case in cases)
    if actual != sorted(expected):
        raise ValueError("executed test set differs from the shard plan")
    if any(case.get("status") != "run" or any(case.find(tag) is not None
           for tag in ("failure", "error", "skipped")) for case in cases):
        raise ValueError("viewport test did not pass")
    return actual


def verify(root, identity):
    parts = plan()
    expected_dirs = [f"native-viewport-shard-{identity['attempt']}-{index}"
                     for index in range(1, len(parts) + 1)]
    if sorted(path.name for path in root.iterdir()) != expected_dirs:
        raise ValueError("missing or unexpected viewport receipt directories")
    executed = []
    for index, (name, expected) in enumerate(zip(expected_dirs, parts), 1):
        directory = root / name
        binding = json.loads((directory / "binding.json").read_text(encoding="utf-8"))
        if binding != {**identity, "shard": index}:
            raise ValueError("viewport receipt binding does not match this source, run and attempt")
        executed.extend(check_junit(directory / "results.xml", expected))
    if sorted(executed) != sorted(CASES):
        raise ValueError("viewport shards do not cover all original cases exactly once")
    return {**identity, "passed": len(executed), "shardCounts": list(map(len, parts)),
            "cases": sorted(executed)}


def run(build, shard, output, log, identity):
    if (os.name != "nt" or os.environ.get("GITHUB_ACTIONS") != "true"
            or os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted"):
        raise ValueError("Run actual viewport cases on hosted Windows CI only")
    cases = plan()[shard - 1]
    command = ["ctest", "--test-dir", str(build), "-C", "Release", "--no-tests=error"]
    # Discovery only: ensure even an omitted case on another shard is an error.
    catalog = subprocess.check_output(command + ["--show-only=json-v1", "-R", selector(CASES)],
                                      encoding="utf-8")
    check_discovery(json.loads(catalog))
    output.mkdir(exist_ok=False, parents=True)
    report = output / "results.xml"
    # No change to CTest's per-case timeout, fixtures, concurrency or settings.
    subprocess.run(command + ["--output-on-failure", "--output-log", str(log.resolve()),
                              "--output-junit", str(report.resolve()), "-R", selector(cases)], check=True)
    check_junit(report, cases)
    (output / "binding.json").write_text(json.dumps({**identity, "shard": shard}), encoding="utf-8")
    print(f"Viewport shard {shard}/{len(plan())}: {len(cases)} actual cases passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    runner = modes.add_parser("run")
    runner.add_argument("--build", type=Path, required=True)
    runner.add_argument("--shard", type=int, choices=(1, 2, 3), required=True)
    runner.add_argument("--output", type=Path, required=True)
    runner.add_argument("--log", type=Path, required=True)
    verifier = modes.add_parser("verify")
    verifier.add_argument("--evidence", type=Path, required=True)
    verifier.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    identity = {key: os.environ.get(env, "") for key, env in
                (("source", "GITHUB_SHA"), ("run", "GITHUB_RUN_ID"), ("attempt", "GITHUB_RUN_ATTEMPT"))}
    if (not re.fullmatch(r"[0-9a-f]{40}", identity["source"])
            or not all(re.fullmatch(r"[1-9][0-9]*", identity[k]) for k in ("run", "attempt"))):
        parser.error("exact hosted workflow identity is required")
    try:
        if args.mode == "run":
            run(args.build, args.shard, args.output, args.log, identity)
        else:
            proof = verify(args.evidence, identity)
            with args.output.open("x", encoding="utf-8") as result:
                json.dump(proof, result, indent=2)
            print(f"Viewport coverage: {proof['passed']}/65 actual cases passed once on this source/run/attempt")
    except (ValueError, KeyError, TypeError, OSError, ET.ParseError, subprocess.CalledProcessError) as error:
        parser.exit(2, f"Viewport acceptance failed: {error}\n")


if __name__ == "__main__":
    main()
