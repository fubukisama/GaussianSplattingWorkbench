# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Synthetic RGB8 fixed views. Exercise both public commands on the same explicit manifests."""
import json
import math
from pathlib import Path
import tempfile
import unittest

from PIL import Image

from scripts.test_check_colmap_validity_masks import cli, invoke, sha, snapshot, write
from scripts.test_check_masked_image_evidence import prepare


NEW = "scripts.check_masked_metric_availability"


def red_error(root, data, xy=(1, 0)):
    row = data["rows"][1]
    path = root / row["prediction_path"]
    with Image.open(root / "images/test/画像 01.png") as image:
        assert image.getpixel(xy) == (0, 0, 0)
        image.putpixel(xy, (255, 0, 0))
        image.save(path)
    row["prediction_sha256"] = sha(path)


def repin(root, args, data, size=(16, 12), width=1):
    """Give the third view a known grid and a vertical strip of valid pixels."""
    mapping = root / "mapping.json"
    spec = json.loads(mapping.read_bytes())
    third = spec["views"][2]
    w, h = size
    if size != (16, 12):
        camera = root / spec["model"]
        poses = camera.with_name("images.txt")
        with camera.open("ab") as f:
            f.write(f"2 PINHOLE {w} {h} 1 1 {w/2} {h/2}\n".encode())
        lines = poses.read_text(encoding="utf8").splitlines()
        lines[4] = lines[4].replace(" 1 test/", " 2 test/")
        values = lines[5].split()
        for i in range(0, len(values), 3):
            values[i] = str((float(values[i])-8)/12 + w/2)
            values[i+1] = str((float(values[i+1])-6)/12 + h/2)
        lines[5] = " ".join(values)
        poses.write_bytes(("\n".join(lines)+"\n").encode())
        spec.update(cameras_sha256=sha(camera), images_sha256=sha(poses))
        photo = root / third["image_path"]
        Image.new("RGB", size).save(photo)
        third["image_sha256"] = sha(photo)
    mask = root / third["mask_path"]
    gray = Image.new("L", size)
    x = 0 if w == 1 else 1
    gray.paste(255, (x, 0, x+width, h))
    gray.save(mask)
    third["mask_sha256"] = sha(mask)
    write(mapping, spec)
    initial = cli(root)
    assert initial.returncode == 3, initial.stdout
    args[args.index("--expected-version")+1] = json.loads(initial.stdout)["version"]
    pinned = invoke(*args[:-2])
    assert pinned.returncode == 3, pinned.stdout
    data["plan_sha256"] = json.loads(pinned.stdout)["plan_sha256"]
    for row in data["rows"]:
        if row["source_image_id"] == "3":
            path = root / row["prediction_path"]
            path.write_bytes((root/third["image_path"]).read_bytes())
            row.update(image_sha256=third["image_sha256"], mask_sha256=third["mask_sha256"],
                       prediction_sha256=sha(path))
    red_error(root, data, (x, 0))


class Availability(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve() / "合成 計測"

    def compare(self, args, data, repeat=False):
        write(args[-1], data)
        before = snapshot(self.root)
        old = invoke(*args)
        new = invoke("-m", NEW, *args[2:])
        self.assertEqual(old.returncode, 3, old.stdout+old.stderr)
        self.assertEqual(new.returncode, 3, new.stdout+new.stderr)
        self.assertEqual(old.stdout, invoke(*args).stdout)
        if repeat:
            self.assertEqual(new.stdout, invoke("-m", NEW, *args[2:]).stdout)
        self.assertEqual(snapshot(self.root), before)
        a, b = json.loads(old.stdout), json.loads(new.stdout)
        self.assertNotIn(str(self.root), new.stdout.decode())
        self.assertEqual(b["schema"], "gsw.masked_metric_availability/1")
        self.assertEqual(b["supplement_sha256"], sha(Path(__file__).with_name("check_masked_metric_availability.py")))
        for key in ("plan", "plan_sha256", "predictions_sha256", "planned_views", "planned_pairs"):
            self.assertEqual(a[key], b[key])
        self.assertEqual(b["status"], "hold")
        self.assertFalse(b["held_out_verified"] or b["training_admitted"] or b["fair_scoring_admitted"])
        self.assertIsNone(b["lpips"])
        for method in ("A", "B"):
            for first, second in zip(a["methods"][method]["views"], b["methods"][method]["views"], strict=True):
                for scope in ("whole", "masked"):
                    if first[scope] is not None:
                        self.assertEqual(first[scope], second[scope])
        return a, b

    def test_one_valid_black_pixel_and_zero_error_are_evaluable(self):
        args, data = prepare(self.root, sparse=True)
        red_error(self.root, data)
        old, new = self.compare(args, data, repeat=True)
        self.assertIsNone(old["methods"]["A"]["views"][1]["masked"])
        a = new["methods"]["A"]["views"][1]["masked"]
        self.assertEqual((a["valid_pixels"], a["valid_channels"], a["ssim_windows"]), (1, 3, 0))
        self.assertEqual(a["metrics"]["mse"], 1/3)
        self.assertAlmostEqual(a["metrics"]["psnr"], 10*math.log10(3))
        self.assertIsNone(a["metrics"]["ssim"])
        self.assertEqual(a["ssim_reason"], "no_complete_ssim_window")
        b = new["methods"]["B"]["views"][1]["masked"]
        self.assertEqual(b["metrics"]["mse"], 0)
        self.assertEqual(b["metrics"]["psnr"]["special"], "positive_infinity")
        self.assertEqual(new["common"]["masked"]["psnr"]["valid_channels"], 543)
        self.assertEqual(new["common"]["masked"]["psnr"]["evaluable"], 2)
        self.assertEqual(new["common"]["masked"]["ssim"]["evaluable"], 1)
        self.assertEqual(new["common"]["whole"]["ssim"]["evaluable"], 2)

    def test_narrow_strip_keeps_channels_and_excludes_invalid_black(self):
        args, data = prepare(self.root, sparse=True)
        repin(self.root, args, data)
        row = data["rows"][3]
        path = self.root / row["prediction_path"]
        with Image.open(self.root / "images/test/画像 01.png") as image:
            image.putpixel((0, 0), (255, 255, 255))
            image.save(path)
        row["prediction_sha256"] = sha(path)
        _, result = self.compare(args, data)
        a, b = (result["methods"][name]["views"][1] for name in ("A", "B"))
        self.assertEqual(a["masked"]["valid_channels"], 36)
        self.assertEqual(a["masked"]["metrics"]["mse"], 1/36)
        self.assertAlmostEqual(a["masked"]["metrics"]["psnr"], 10*math.log10(36))
        self.assertEqual(b["whole"]["metrics"]["mse"], 1/192)
        self.assertEqual(b["masked"]["metrics"]["mse"], 0)
        self.assertIsNone(b["masked"]["metrics"]["ssim"])

    def test_full_support_and_partial_mask_with_windows_use_original_results(self):
        args, data = prepare(self.root, "bin")
        red_error(self.root, data)
        first, second = self.compare(args, data)
        for method in ("A", "B"):
            self.assertEqual(first["methods"][method]["views"], second["methods"][method]["views"])
        self.assertEqual(second["common"]["masked"]["ssim"]["ssim_windows"], 22)
        self.assertEqual(second["common"]["masked"]["mse"]["valid_channels"], 1116)
        self.assertEqual(second["common"]["whole"]["psnr"]["valid_channels"], 1152)

    def test_one_by_one_grid_has_no_whole_or_masked_ssim(self):
        args, data = prepare(self.root, sparse=True)
        repin(self.root, args, data, (1, 1))
        old, new = self.compare(args, data)
        self.assertEqual(old["methods"]["A"]["views"][1]["reason"], "below_ssim_minimum")
        for scope in ("whole", "masked"):
            pair = new["methods"]["A"]["views"][1][scope]
            self.assertEqual(pair["metrics"]["mse"], 1/3)
            self.assertIsNone(pair["metrics"]["ssim"])
            self.assertEqual(pair["ssim_reason"], "below_ssim_minimum")
            self.assertEqual(new["common"][scope]["ssim"]["evaluable"], 1)
            self.assertEqual(new["common"][scope]["mse"]["evaluable"], 2)

    def test_sparse_strip_across_tiles_does_not_add_partial_windows(self):
        args, data = prepare(self.root, sparse=True)
        repin(self.root, args, data, (268, 74), width=10)
        row = data["rows"][1]
        path = self.root / row["prediction_path"]
        with Image.open(path) as source:
            image = source.copy()
        image.putpixel((10, 63), (17, 103, 202))
        image.putpixel((1, 64), (42, 5, 193))
        image.putpixel((266, 72), (255, 255, 255))  # Outside the valid strip.
        image.save(path)
        row["prediction_sha256"] = sha(path)
        _, new = self.compare(args, data)
        pair = new["methods"]["A"]["views"][1]["masked"]
        expected = sum(v*v for v in (255, 17, 103, 202, 42, 5, 193)) / (255**2 * 2220)
        self.assertEqual(pair["valid_pixels"], 740)
        self.assertAlmostEqual(pair["metrics"]["mse"], expected, places=15)
        self.assertAlmostEqual(pair["metrics"]["psnr"], -10*math.log10(expected))
        self.assertIsNone(pair["metrics"]["ssim"])

    def test_missing_view_retains_original_cohort_and_common_denominators(self):
        args, data = prepare(self.root, sparse=True)
        data["rows"].pop(2)
        _, new = self.compare(args, data)
        shared = new["common"]["masked"]
        self.assertEqual(shared["mse"], dict(planned=2, evaluable=1, complete=False,
                                              valid_channels=3, planned_channels=543))
        self.assertEqual(shared["ssim"], dict(planned=2, evaluable=0, complete=False, ssim_windows=0))
        self.assertEqual(new["methods"]["A"]["coverage"]["masked"]["mse"]["evaluable"], 2)
        self.assertEqual(new["methods"]["B"]["views"][0]["reason"], "missing_prediction")
        _, disjoint = self.compare(args, dict(data, rows=data["rows"][::2]))
        for name in ("A", "B"):
            self.assertEqual(disjoint["methods"][name]["coverage"]["masked"]["mse"]["evaluable"], 1)
        self.assertEqual(disjoint["common"]["masked"]["mse"]["evaluable"], 0)
        self.assertEqual(disjoint["common"]["masked"]["psnr"]["valid_channels"], 0)
        _, none = self.compare(args, dict(data, rows=[]))
        self.assertEqual(none["common"]["masked"]["psnr"]["valid_channels"], 0)
        self.assertEqual(none["common"]["masked"]["psnr"]["planned_channels"], 543)
        self.assertEqual(none["common"]["whole"]["mse"]["evaluable"], 0)

    def test_other_same_size_identity_or_missing_prediction_never_recovers(self):
        args, data = prepare(self.root, sparse=True)
        for field, reason in (("image_sha256", "image_sha256_mismatch"), ("mask_sha256", "mask_sha256_mismatch"),
                              ("prediction_sha256", "prediction_sha256_mismatch"), ("prediction_path", "missing_file")):
            row = data["rows"][1]
            prior = row[field]
            row[field] = "absent.png" if field == "prediction_path" else data["rows"][0][field]
            old, new = self.compare(args, data)
            item = new["methods"]["A"]["views"][1]
            self.assertEqual(item, old["methods"]["A"]["views"][1])
            self.assertEqual(item["reason"], reason)
            self.assertIsNone(item["whole"])
            self.assertIsNone(item["masked"])
            self.assertEqual(new["common"]["masked"]["mse"]["valid_channels"], 540)
            row[field] = prior

    def test_wrong_pin_and_zero_valid_pixels_remain_rejected(self):
        args, data = prepare(self.root, sparse=True)
        write(args[-1], dict(data, plan_sha256="0"*64))
        for reason in ("plan_mismatch", "no_valid_pixels"):
            if reason == "no_valid_pixels":
                write(args[-1], data)
                mapping = self.root/"mapping.json"
                spec = json.loads(mapping.read_bytes())
                row = spec["views"][2]
                path = self.root / row["mask_path"]
                Image.new("L", (16, 12)).save(path)
                row["mask_sha256"] = sha(path)
                write(mapping, spec)
            before = snapshot(self.root)
            for name in (args[1], NEW):
                proc = invoke("-m", name, *args[2:])
                self.assertEqual(proc.returncode, 2, proc.stderr)
                report = json.loads(proc.stdout)
                self.assertEqual(report["code"], reason)
                self.assertNotIn("methods", report)
            self.assertEqual(snapshot(self.root), before)


if __name__ == "__main__":
    unittest.main()
