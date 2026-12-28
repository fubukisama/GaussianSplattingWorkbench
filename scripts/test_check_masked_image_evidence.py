# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Small CPU controls for the public RC95 -> pinned plan -> diagnostics commands."""
import json
import math
from pathlib import Path
import shutil
import tempfile
import unittest

from PIL import Image

from scripts.test_check_colmap_validity_masks import cli, fixture, invoke, sha, snapshot, write


def prepare(root, kind="txt", *, second_size=None, sparse=False):
    mapping = fixture(root, kind)
    second = mapping["views"][2]
    mapping["views"][1]["split"] = "test"
    if second_size:
        w, h = second_size
        cameras = root / mapping["model"]
        images = cameras.with_name("images.txt")
        with cameras.open("ab") as f:
            f.write(f"2 PINHOLE {w} {h} 12 12 8 6\n".encode())
        images.write_bytes(images.read_bytes().replace(b" 1 test/", b" 2 test/"))
        mapping.update(cameras_sha256=sha(cameras), images_sha256=sha(images))
        photo = root / second["image_path"]
        rgb = Image.new("RGB", second_size)
        rgb.putpixel((8, 6), (30, 23, 80))
        rgb.save(photo)
        second["image_sha256"] = sha(photo)
    mask = root / second["mask_path"]
    gray = Image.new("L", second_size or (16, 12), 0 if sparse else 255)
    if sparse:
        gray.putpixel((1, 0), 255)
    gray.save(mask)
    second["mask_sha256"] = sha(mask)
    write(root / "mapping.json", mapping)
    initial = cli(root)
    assert initial.returncode == 3, initial.stdout + initial.stderr
    receipt = json.loads(initial.stdout)
    assert receipt["status"] == "hold" and not receipt["masks_applied"]
    args = ["-m", "scripts.check_masked_image_evidence", "--root", root,
            "--mapping", root/"mapping.json", "--expected-version", receipt["version"],
            "--split", "test", "--method", "A", "--method", "B"]
    pinned = invoke(*args)
    assert pinned.returncode == 3, pinned.stdout + pinned.stderr
    plan = json.loads(pinned.stdout)
    assert plan["phase"] == "plan" and plan["planned_views"] == 2 and plan["planned_pairs"] == 4
    assert plan["plan"]["views"] == [v for v in receipt["views"] if v["split"] == "test"]
    rows = []
    for method, x in (("A", 0), ("B", 1)):
        for view in mapping["views"][1:]:
            path = root / f"予測 {method} {view['source_image_id']}.png"
            with Image.open(root / view["image_path"]) as rgb:
                if view["source_image_id"] == "2":
                    # Both reference pixels are black. Only x=1 is valid.
                    rgb.putpixel((x, 0), (255, 255, 255))
                rgb.save(path)
            rows.append(dict(method=method, prediction_path=path.name, prediction_sha256=sha(path),
                             **{k: view[k] for k in ("split", "source_image_id", "image_sha256", "mask_sha256")}))
    data = dict(schema="gsw.masked_predictions/1", plan_sha256=plan["plan_sha256"], rows=rows)
    return args + ["--predictions", write(root/"predictions.json", data)], data


class FixedEvidence(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()/"合成 試験"

    def run_check(self, args, data, reject=None):
        write(args[-1], data)
        before = snapshot(self.root)
        process = invoke(*args)
        self.assertEqual(snapshot(self.root), before)
        self.assertEqual(process.returncode, 2 if reject else 3, process.stdout + process.stderr)
        result = json.loads(process.stdout)
        self.assertNotIn(str(self.root), process.stdout.decode())
        self.assertNotIn("予測", process.stdout.decode())
        self.assertFalse(result["training_admitted"] or result["fair_scoring_admitted"] or result["held_out_verified"])
        self.assertIsNone(result["lpips"])
        if reject:
            self.assertEqual(result["status"], "rejected")
            self.assertEqual(result["code"], reject)
            self.assertNotIn("methods", result)
        else:
            self.assertEqual(result["status"], "hold")
            self.assertEqual(result["plan_sha256"], data["plan_sha256"])
            self.assertEqual(result["predictions_sha256"], sha(args[-1]))
            self.assertEqual(result["planned_views"], 2)
        return result

    def test_masked_black_and_whole_against_hand_calculation_and_exact_replay(self):
        args, data = prepare(self.root)
        initial = cli(self.root)
        output = invoke(*args)
        result = self.run_check(args, data)
        self.assertEqual(output.stdout, invoke(*args).stdout)
        self.assertEqual(initial.stdout, cli(self.root).stdout)
        self.assertEqual(result["common"]["masked"], dict(planned=2, evaluable=2, complete=True))
        self.assertEqual(result["common"]["whole"], result["common"]["masked"])
        for name in ("A", "B"):
            a, b = result["methods"][name]["views"]
            self.assertEqual(a["source_image_id"], "2")
            whole, masked = a["whole"], a["masked"]
            self.assertEqual((whole["valid_pixels"], whole["ssim_windows"]), (192, 12))
            self.assertEqual((masked["valid_pixels"], masked["ssim_windows"]), (180, 10))
            self.assertAlmostEqual(whole["metrics"]["mse"], 1/192)
            self.assertAlmostEqual(whole["metrics"]["psnr"], 10*math.log10(192))
            self.assertAlmostEqual(masked["metrics"]["mse"], 0 if name == "A" else 1/180)
            if name == "A":
                self.assertEqual(masked["metrics"]["psnr"]["special"], "positive_infinity")
                self.assertAlmostEqual(masked["metrics"]["ssim"], 1.)
            else:
                self.assertAlmostEqual(masked["metrics"]["psnr"], 10*math.log10(180))
            self.assertEqual(b["masked"]["metrics"]["mse"], 0)
        data["rows"].reverse()
        self.assertEqual(result["methods"], self.run_check(args, data)["methods"])

    def test_missing_row_and_missing_file_do_not_shrink_or_search_for_substitutes(self):
        args, data = prepare(self.root, "bin")
        row = data["rows"].pop()
        for reason in ("missing_prediction", "missing_file"):
            result = self.run_check(args, data)
            self.assertEqual(result["methods"]["A"]["coverage"]["masked"]["evaluable"], 2)
            self.assertEqual(result["methods"]["B"]["views"][1]["reason"], reason)
            self.assertEqual(result["common"]["masked"], dict(planned=2, evaluable=1, complete=False))
            self.assertEqual(result["common"]["whole"], result["common"]["masked"])
            self.assertEqual(result["common"]["views"][1], dict(
                source_image_id="3", whole=False, masked=False, missing={"B": reason}))
            if reason == "missing_prediction":
                row["prediction_path"] = "not supplied.png"
                data["rows"].append(row)

    def test_no_common_views_even_when_each_method_has_one(self):
        args, data = prepare(self.root)
        data["rows"] = data["rows"][::3]
        result = self.run_check(args, data)
        for method in result["methods"].values():
            self.assertEqual(method["coverage"]["whole"]["evaluable"], 1)
        self.assertEqual(result["common"]["whole"], dict(planned=2, evaluable=0, complete=False))

    def test_wrong_split_reference_mask_or_prediction_digest_do_not_score(self):
        args, data = prepare(self.root)
        for key in ("split", "image_sha256", "mask_sha256", "prediction_sha256"):
            row = data["rows"][0]
            saved, row[key] = row[key], "val" if key == "split" else data["rows"][1][key]
            result = self.run_check(args, data)
            row[key] = saved
            item = result["methods"]["A"]["views"][0]
            self.assertEqual(item["reason"], key + "_mismatch")
            self.assertIsNone(item["masked"])
            self.assertIsNone(item["whole"])

    def test_stale_pin_relabelled_method_extra_view_and_duplicate_row(self):
        args, data = prepare(self.root)
        self.run_check(args, dict(data, plan_sha256="0"*64), "plan_mismatch")
        self.run_check(["C" if s == "B" else s for s in args], data, "plan_mismatch")
        self.run_check(args, dict(data, rows=data["rows"]*2), "duplicate_prediction")
        data["rows"][0]["source_image_id"] = "1"
        self.run_check(args, data, "unplanned_prediction")

    def test_repeated_prediction_or_original_as_prediction(self):
        args, data = prepare(self.root)
        data["rows"][0]["prediction_path"] = data["rows"][2]["prediction_path"]
        self.run_check(args, data, "duplicate_or_ambiguous_prediction_path")
        data["rows"][0]["prediction_path"] = "images/val/画像 01.png"
        self.run_check(args, data, "shared_file")

    def test_sized_pairs_can_differ_across_views_but_never_within_pairs(self):
        args, data = prepare(self.root, second_size=(18, 14))
        result = self.run_check(args, data)
        self.assertEqual(result["methods"]["A"]["views"][1]["masked"]["valid_pixels"], 252)
        self.assertTrue(result["common"]["masked"]["complete"])
        row = data["rows"][0]
        path = self.root / row["prediction_path"]
        for size, orientation, code in (((18, 14), 1, "wrong_size"), ((16, 12), 6, "ambiguous_grid")):
            exif = Image.Exif()
            exif[274] = orientation
            Image.new("RGB", size).save(path, exif=exif)
            row["prediction_sha256"] = sha(path)
            bad = self.run_check(args, data)["methods"]["A"]["views"][0]
            self.assertIsNone(bad["whole"])
            self.assertIsNone(bad["masked"])
            self.assertEqual(bad["reason"], code)

    def test_no_window_is_unknown_and_never_substitutes_whole_for_masked(self):
        args, data = prepare(self.root, sparse=True)
        result = self.run_check(args, data)
        self.assertTrue(result["common"]["whole"]["complete"])
        self.assertEqual(result["common"]["masked"], dict(planned=2, evaluable=1, complete=False))
        for method in result["methods"].values():
            view = method["views"][1]
            self.assertEqual(view["reason"], "no_complete_ssim_window")
            self.assertIsNone(view["masked"])
            self.assertIsNotNone(view["whole"])

    def test_mask_replacement_new_version_and_no_valid_pixels_block_diagnostics(self):
        args, data = prepare(self.root)
        mapping = self.root / "mapping.json"
        spec = json.loads(mapping.read_bytes())
        row = spec["views"][1]
        mask = self.root / row["mask_path"]
        Image.new("L", (16, 12), 255).save(mask)
        self.run_check(args, data, "mask_hash")
        row["mask_sha256"] = sha(mask)
        write(mapping, spec)
        self.run_check(args, data, "version_mismatch")
        Image.new("L", (16, 12), 0).save(mask)
        row["mask_sha256"] = sha(mask)
        write(mapping, spec)
        self.run_check(args, data, "no_valid_pixels")

    def test_empty_prediction_list_keeps_both_methods_and_all_planned_views(self):
        args, data = prepare(self.root)
        result = self.run_check(args, dict(data, rows=[]))
        for scope in ("whole", "masked"):
            self.assertEqual(result["common"][scope], dict(planned=2, evaluable=0, complete=False))
        self.assertEqual(len(result["common"]["views"]), 2)
        for view in result["common"]["views"]:
            self.assertEqual(view["missing"], {"A": "missing_prediction", "B": "missing_prediction"})

    def test_binding_enforces_pinned_split_and_distinct_methods(self):
        args, data = prepare(self.root, "bin")
        self.run_check(["A" if s == "B" else s for s in args], data, "invalid_methods")
        self.run_check(["val" if s == "test" else s for s in args], data, "empty_split")
        self.run_check(["train" if s == "test" else s for s in args], data, "invalid_arguments")
        self.run_check(args[:6] + args[8:], data, "invalid_arguments")

    def test_hardlink_alias_and_unmatched_rgb_channels(self):
        args, data = prepare(self.root)
        row = data["rows"][0]
        prediction = self.root / row["prediction_path"]
        Image.new("RGBA", (16, 12), (0, 0, 0, 255)).save(prediction)
        row["prediction_sha256"] = sha(prediction)
        result = self.run_check(args, data)
        self.assertEqual(result["common"]["views"][0]["missing"], {"A": "expected_rgb8"})
        alias = self.root / "second name.png"
        alias.hardlink_to(self.root / data["rows"][2]["prediction_path"])
        row.update(prediction_path=alias.name, prediction_sha256=sha(alias))
        self.run_check(args, data, "shared_file")

    def test_default_unmasked_report_and_relocated_diagnostics_are_byte_identical(self):
        args, data = prepare(self.root, "bin")
        manifest = write(self.root/"pairs.json", dict(version=1, views=[dict(
            id="ordinary", reference="images/val/画像 01.png", render=data["rows"][0]["prediction_path"])]))

        def ordinary(name):
            out = self.root / name
            run = invoke("scripts/measure_image_quality.py", "--manifest", manifest, "--output", out)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertEqual(run.stdout, out.read_bytes())
            return run.stdout

        original = ordinary("before.json")
        self.run_check(args, data)
        self.assertEqual(original, ordinary("after.json"))
        moved = self.root.with_name("new copy")
        shutil.copytree(self.root, moved)
        replay = invoke(*(str(s).replace(str(self.root), str(moved)) for s in args))
        self.assertEqual(replay.returncode, 3, replay.stderr)
        self.assertEqual(replay.stdout, invoke(*args).stdout)


if __name__ == "__main__":
    unittest.main()
