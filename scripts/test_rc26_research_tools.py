# SPDX-License-Identifier: MIT
"""Small CPU checks through the real CLI entry points. No desktop or network."""
import argparse
from hashlib import sha256
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BASE = None
RC26 = "a31f9bbcc05b48abb639d8768d6861ca0ab2be2f"
CLI = "scripts/measure_image_quality.py"
# Verify only the listed source files before running an optional RC26 reference.
PINS = {
    CLI: "87c72dfa2a1469ea194f26daf661f2199820ae73b482e3338e46f425c738ffb9",
    "native/worker/image_quality_measurement.py": "a70a291a42f27a723a4ba04ffa705754cd6aba4e0b6acebc8d50dd039d08c624",
    "native/backend/__init__.py": "5104309d5c956a70f1a55f5601558884db407bdb880327730c9ab6b60c257d95",
    "native/backend/atomic_file.py": "cc64d8ab0dc3667190cec904d30c045a3055210175ab396a14a9aa05b5c9d2cb",
    "native/backend/camera_dataset.py": "14e09a96fceebaea88c76d5a00c05bd9ed8cc17786b5d857ac34f18180775fba",
}
GEOMETRY_CLI = "native/worker/geometry_evaluation.py"
GEOMETRY_PINS = {
    GEOMETRY_CLI: "82e5ba63392d3a083dd9889de838168d77e191f0c94806e67fcc0f1f88fbc40e",
    "native/backend/geometry_evaluation.py": "7d7b21572238b58fb200be29d1e3c96441aa648a79621ff7516b2289f16a0950",
    "native/worker/camera_import.py": "133e615fd18547a988299fb165f8c0404bb5b8d9ab612918ba7e4076cc4ede4d",
}


class ResearchTools(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.work = Path(folder.name)

    def cli(self, name, *args, code=0, root=ROOT):
        return self.program(root / "scripts" / name, *args, code=code)

    def program(self, path, *args, code=0):
        proc = subprocess.run([sys.executable, "-B", path, *args],
                              cwd=self.work, input=b"", capture_output=True, timeout=30)
        self.assertEqual(proc.returncode, code, path.name)
        return proc.stdout

    def protect(self, *names):
        for name in names:
            path = self.work / name
            self.addCleanup(self.check_input, path, sha256(path.read_bytes()).digest())

    def check_input(self, path, digest):
        self.assertEqual(sha256(path.read_bytes()).digest(), digest, path.name)

    def test_coordinate_grids(self):
        from scripts.test_las_coordinate_precision import fixture, geokeys
        header = (b"ply\nformat binary_little_endian 1.0\ncomment units m\nelement vertex 2\n"
                  b"property float x\nproperty float y\nproperty float z\nend_header\n")
        (self.work / "wall.ply").write_bytes(header + struct.pack("<6f", 0, 4200100.237, 0, 1, 4200100.242, 1))
        records = [geokeys((1024, 1), (3076, 9001))]
        (self.work / "wall.las").write_bytes(fixture(records=records))
        (self.work / "prefix.laz").write_bytes(fixture(records=records, laz_prefix=True))
        self.protect("wall.ply", "wall.las", "prefix.laz")
        ply = json.loads(self.cli("ply_coordinate_precision.py", "wall.ply", "--gap-mm", "5"))
        las = json.loads(self.cli("las_coordinate_precision.py", "wall.las", "--gap-mm", "5"))
        laz = json.loads(self.cli("las_coordinate_precision.py", "prefix.laz", "--gap-mm", "5"))
        self.assertEqual(ply["axes"]["y"]["step_mm"], 500)
        self.assertEqual(las["axes"]["y"]["step_mm"], 1)
        self.assertEqual(las["axes"]["z"]["step_mm"], "unknown")
        self.assertEqual(laz["axes"], las["axes"])
        self.assertEqual((laz["point_data"], laz["payload_verification"]), ("not_read", "unknown"))
        for report in (ply, las, laz):
            self.assertEqual(report["measurement_accuracy"], "unknown")

    def test_records_and_bindings(self):
        for subdir, names in (("examples/camera-scale-p1/record-preflight", ["solution.json", "observations.csv"]),
                              ("bim-identity", ["mapping.json", "source.gltf", "comparison.gltf"])):
            for name in names:
                (self.work / name).write_bytes((ROOT / "docs" / subdir / name).read_bytes())
            self.protect(*names)
        scale = "measurement_record_preflight.py"
        record = json.loads(self.cli(scale, "solution.json", "observations.csv"))
        self.assertEqual((record["pair_status"], record["rows"], record["unavailable_residuals"]), ("match", 2, 1))
        self.assertEqual((record["csv_input_meters_per_unit"], record["solution_meters_per_source_unit"]), (.01, .02))
        self.assertEqual((record["source_context_verification"], record["model_geometry_accuracy"]),
                         ("unknown", "not_measured"))
        self.assertEqual(json.loads(self.cli(scale, "solution.json", "absent.csv", code=2))["pair_status"], "unknown")
        audit = "audit_bim_identity.py"
        args = ("mapping.json", "source.gltf")
        self.assertEqual(json.loads(self.cli(audit, *args))["status"], "unique_in_selected_fields")
        result = json.loads(self.cli(audit, *args, "comparison.gltf", code=1))
        self.assertEqual([r["comparison"]["state"] for r in result["rows"]], ["unique", "not_found"])
        self.assertIs(result["ifcCorrespondenceVerified"], False)

    def baseline(self, pins):
        for path, digest in pins.items():
            data = (BASE / path).read_bytes()
            self.assertEqual(sha256(data).hexdigest(), digest, path)
            if path != CLI:
                self.assertEqual((ROOT / path).read_bytes(), data, path)
            copy = self.work / "baseline" / path
            copy.parent.mkdir(exist_ok=True, parents=True)
            copy.write_bytes(data)
        return self.work / "baseline"

    def test_resource_records(self):
        from scripts.test_preflight_resource_records import training
        observed = self.work / "step.json"
        observed.write_text(json.dumps(training()), encoding="utf-8")
        (self.work / "plan.json").write_text('{"training_started": false}', encoding="utf-8")
        self.protect("step.json", "plan.json")
        result = json.loads(self.cli("preflight_resource_records.py", "step.json", "plan.json", code=1))
        step, plan = result["reports"]
        self.assertEqual((step["status"], plan["status"]), ("observed", "unknown"))
        self.assertEqual(step["sha256"], sha256(observed.read_bytes()).hexdigest())
        self.assertEqual(step["last_step"]["wall_step_ms"], 22)
        self.assertIsNone(step["last_step"]["torch_peak_at_iteration"])
        self.assertEqual(result["performance_ranking"], "unknown")
        self.assertFalse(result["automatic_pairing"])

    def test_snapshot_pair(self):
        from scripts.test_audit_snapshot_identity import PLY, OTHER
        snapshot = dict(schemaVersion=1, snapshotId="sample", createdUtc="2026-01-01T00:00:00.000Z",
                        sourceProjectFilePath="sample.gsw", project=dict(schemaVersion=1, scenePath="old/cloud.ply"))
        (self.work / "backup.json").write_text(json.dumps(snapshot), encoding="utf-8")
        for folder, data in (("copy", PLY), ("other", OTHER)):
            (self.work / folder).mkdir()
            (self.work / folder / "cloud.ply").write_bytes(data)
        self.protect("backup.json", "copy/cloud.ply", "other/cloud.ply")
        args = ("audit_snapshot_identity.py", "--snapshot", "backup.json", "--ply")
        self.assertEqual(json.loads(self.cli(*args, "copy/cloud.ply", code=3))["status"], "unverified_no_baseline")
        receipt = self.cli(*args, "copy/cloud.ply", "--record")
        self.assertEqual(json.loads(receipt)["status"], "recorded_only")
        (self.work / "receipt.json").write_bytes(receipt)
        self.protect("receipt.json")
        for folder, code, status in (("copy", 0, "snapshot_and_selected_ply_match"), ("other", 1, "ply_mismatch")):
            out = self.cli(*args, folder + "/cloud.ply", "--trusted-receipt", "receipt.json", code=code)
            self.assertEqual(json.loads(out)["status"], status)

    def test_scan_batch(self):
        from scripts.test_scan_preflight import BOTH, fixture, sample, wall
        names = ["建筑 A.ply", "測量 2.las", "-北棟 [02].ptx", "東京 01.e57"]
        for name, data in zip(names, (wall(), fixture(), BOTH, sample())):
            (self.work / name).write_bytes(data)
        self.protect(*names)
        for lang in ("zh_CN", "en_US", "ja_JP"):
            with self.subTest(lang=lang):
                result = self.cli("scan_preflight.py", "--summary", lang, "--ptx-full", "--", *names)
                summary = result.decode("utf-8")
                for token in ("[1] PLY", "step_mm=500.0", "[2] LAS", "[3] PTX", "[4] E57", "9/68", "3234"):
                    self.assertIn(token, summary)
                for name in names:
                    self.assertNotIn(name, summary)

    def test_e57_declarations_only(self):
        from scripts.test_e57_station_preflight import sample
        path = self.work / "known.e57"
        path.write_bytes(sample())
        self.protect(path.name)
        report = json.loads(self.cli("e57_station_preflight.py", path.name))
        self.assertEqual((report["status"], report["declared_stations"], report["declared_records"]),
                         ("declarations_read", 2, 3234))
        self.assertEqual((report["crc32c_pages_checked"], report["pages"]), (9, 68))
        self.assertEqual([s["valid_points"] for s in report["stations"]], [None, None])
        self.assertEqual([report[k] for k in ("unit", "crs", "measurement_accuracy", "importability")],
                         ["unknown"] * 4)
        for key in ("point_stream_decoded", "complete_file_checked", "pose_applied"):
            self.assertIs(report[key], False)

    def test_ptx_coverage(self):
        from scripts.test_ptx_station_preflight import BOTH
        (self.work / "two.ptx").write_bytes(BOTH)
        (self.work / "short.ptx").write_bytes(BOTH[:BOTH.rstrip().rfind(b"\n") + 1])
        self.protect("two.ptx", "short.ptx")
        tool = "ptx_station_preflight.py"
        head = json.loads(self.cli(tool, "short.ptx"))
        self.assertEqual((head["records_checked"], head["station_count"], head["unit"]), (False, None, "unknown"))
        full = json.loads(self.cli(tool, "two.ptx", "--full"))
        self.assertEqual((full["station_count"], full["unit"]), (2, "unknown"))
        self.assertEqual(full["totals"], dict(expected_cells=4, valid_points=3, missing_cells=1))
        bad = json.loads(self.cli(tool, "short.ptx", "--full", "--confirm-cyclone-metres", code=2))
        issue = bad["issue"]
        self.assertEqual((issue["station"], issue["line"], issue["reason"], bad["unit"]),
                         (2, 24, "unexpected_eof", "unknown"))

    def test_geometry_reports(self):
        # Old image-only reference packs remain usable. Never claim an unrun comparison.
        baseline = None
        if BASE is not None and any((BASE / p).exists() for p in GEOMETRY_PINS):
            baseline = self.baseline({**PINS, **GEOMETRY_PINS})
        for name, z, count in (("ref", 0, 4), ("wall", .125, 4), ("corner", 0, 3)):
            header = (f"ply\nformat ascii 1.0\nelement vertex {count}\nproperty double x\n"
                      "property double y\nproperty double z\nend_header\n")
            points = "".join(f"{i % 2} {i // 2} {z}\n" for i in range(count))
            (self.work / (name + ".ply")).write_bytes((header + points).encode("ascii"))
            self.protect(name + ".ply")
        transform = dict(s=1, R=[[1, 0, 0], [0, 1, 0], [0, 0, 1]], t=[0, 0, 0], input_frame="g", output_frame="g")
        common = dict(frame="g", unit="m", to_evaluation=transform)
        target = dict(common, path="ref.ply", provenance=dict(role="independent_reference", source="synthetic"))
        for name, model, threshold in (("A", "wall", .125), ("B", "corner", .125), ("loose", "corner", .25)):
            request = dict(schema="gsw.geometry_evaluation_request/1", candidate=dict(common, path=model + ".ply"),
                           reference=target, evaluation_frame=dict(id="g", unit="m"), coverage_threshold=threshold,
                           sampling=dict(count=4, seed=3), roi=dict(frame="g", unit="m", min=[0, 0, -1], max=[1, 1, 1]))
            config = name + ".json"
            (self.work / config).write_text(json.dumps(request), encoding="utf-8")
            self.protect(config)
            args = ("--config", config, "--output-directory")
            self.program(ROOT / GEOMETRY_CLI, *args, name)
            receipt = dict(case="geometry_" + name, baseline_status="not_run")
            if baseline:
                self.program(baseline / GEOMETRY_CLI, *args, name + "-old")
            for file in ("report.json", "distances.npz"):
                self.protect(Path(name) / file)
                data = (self.work / name / file).read_bytes()
                receipt[file] = {"current_sha256": sha256(data).hexdigest()}
                if baseline:
                    old = (self.work / (name + "-old") / file).read_bytes()
                    self.assertEqual(data, old)
                    receipt[file]["rc26_sha256"] = sha256(old).hexdigest()
                    receipt.update(rc26=RC26, baseline_status="byte_equal")
            if __name__ == "__main__":
                print(json.dumps(receipt, sort_keys=True))
        legacy = json.loads((self.work / "B/report.json").read_bytes())
        del legacy["reference"]["sha256"]
        (self.work / "legacy.json").write_text(json.dumps(legacy), encoding="utf-8")
        self.protect("legacy.json")
        for path, status, code in (("B/report.json", "comparable", 0), ("legacy.json", "unknown", 3),
                                   ("loose/report.json", "not_comparable", 4)):
            # The integrated comparison is read-only; its JSON report goes to stdout.
            out = self.cli("compare_geometry_reports.py", "--report", "A", "A/report.json",
                           "--report", "B", path, "--json", code=code)
            result = json.loads(out)
            self.assertEqual(result["status"], status)
            self.assertIs(result["reference_independence_verified"], False)
            if code:
                self.assertTrue(all("measurements" not in row for row in result["reports"]))
            else:
                a, b = [row["measurements"] for row in result["reports"]]
                self.assertEqual([r["completeness"]["covered"] for r in (a, b)], [4, 3])
                self.assertEqual((b["candidate_to_reference"]["rmse"], b["reference_to_candidate"]["rmse"]),
                                 (0, .5))
                self.assertEqual((b["completeness"]["finite_above_threshold"], b["completeness"]["missing"]), (1, 0))

    def test_image_reports(self):
        from PIL import Image
        for name, level in (("reference.png", 0), ("render.png", 2)):
            Image.new("RGB", (16, 16), (level,) * 3).save(self.work / name)
        mask = Image.new("L", (16, 16), 255)
        mask.paste(0, (0, 0, 16, 2))
        mask.save(self.work / "mask.png")
        row = dict(id="front", reference="reference.png", render="render.png", mask="mask.png")
        camera = dict(view_id="front", width=32, height=24, crop_xywh=[8, 4, 16, 16],
                      projection_model="PINHOLE", pixel_coordinates="pixel_border", coordinate_frame="canonical",
                      K=[[20, 0, 16], [0, 20, 12], [0, 0, 1]],
                      c2w_opencv=[[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]])
        paired = dict(row, pairing=dict(reference=camera, render=camera))
        for name, view in (("plain.json", row), ("draft.json", paired)):
            (self.work / name).write_text(json.dumps(dict(version=1, views=[view])), encoding="utf-8")
        self.protect("plain.json", "draft.json", "reference.png", "render.png", "mask.png")
        tool = Path(CLI).name
        failed = self.cli(tool, "--prepare-manifest", "--manifest", "plain.json", "--output", "none.json", code=2)
        self.assertFalse(failed or (self.work / "none.json").exists())
        prepared = self.cli(tool, "--prepare-manifest", "--manifest", "draft.json", "--output", "paired.json")
        self.assertEqual(prepared, (self.work / "paired.json").read_bytes())
        self.protect("paired.json")
        manifest = json.loads(prepared)
        self.assertEqual(manifest["split"], "unverified")
        binding = manifest["views"][0]["pairing"]
        for key in ("reference", "render", "mask"):
            digest = binding["mask_sha256"] if key == "mask" else binding[key]["sha256"]
            self.assertEqual(digest, sha256((self.work / row[key]).read_bytes()).hexdigest())

        if BASE is not None:
            self.baseline(PINS)
        for name in ("plain", "paired"):
            args = ("--manifest", name + ".json", "--output")
            out = self.cli(tool, *args, name + "-new.json")
            self.assertEqual(out, (self.work / (name + "-new.json")).read_bytes())
            report = json.loads(out)
            evidence = report["evidence"]
            self.assertEqual((report["split"], evidence["held_out_verified"]), ("unverified", False))
            self.assertEqual(evidence.get("camera_crop"), "matched_declarations" if name == "paired" else None)
            self.assertEqual(evidence["aggregate"], dict(views=1, valid_pixels=224, valid_channels=672, ssim_windows=24))
            self.assertAlmostEqual(report["metrics"]["psnr"], 20 * math.log10(255 / 2), places=10)
            self.assertAlmostEqual(report["metrics"]["ssim"], .0001 / (.0001 + (2 / 255) ** 2), places=10)
            receipt = dict(case=name, aggregate=evidence["aggregate"], metrics=report["metrics"],
                           current_sha256=sha256(out).hexdigest(), baseline_status="not_run")
            if BASE is not None:
                old = self.cli(tool, *args, name + "-old.json", root=self.work / "baseline")
                self.assertEqual(old, (self.work / (name + "-old.json")).read_bytes())
                self.assertEqual(out, old)
                receipt.update(rc26=RC26, baseline_status="byte_equal", rc26_sha256=sha256(old).hexdigest())
            if __name__ == "__main__":
                print(json.dumps(receipt, sort_keys=True))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rc26-root", type=Path, help="Compare default image and geometry outputs against pinned RC26 files")
    options, remaining = parser.parse_known_args()
    BASE = options.rc26_root
    sys.path.insert(0, str(ROOT))
    unittest.main(argv=[sys.argv[0], *remaining])
