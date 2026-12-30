# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Synthetic RC95 -> RC97 -> RC100 -> offline PSNR, without training."""
import copy
import json
import math
from pathlib import Path
import tempfile
import unittest

from PIL import Image

from scripts.test_check_colmap_validity_masks import invoke, sha, snapshot, write
from scripts.test_check_masked_image_evidence import prepare


class OfflinePooling(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.root = Path(tmp.name) / "synthetic"
        args, data = prepare(cls.root, sparse=True)
        # B already has 3 unit errors in the first view. Add one in the second.
        row = data["rows"][3]
        path = cls.root / row["prediction_path"]
        with Image.open(path) as rgb:
            rgb.putpixel((1, 0), (255, 0, 0))
            rgb.save(path)
        row["prediction_sha256"] = sha(path)
        write(args[-1], data)
        cls.pin = data["plan_sha256"]
        measured = invoke("-m", "scripts.check_masked_metric_availability", *args[2:])
        if measured.returncode != 3:
            raise AssertionError(measured.stdout + measured.stderr)
        cls.report = json.loads(measured.stdout)

    def check(self, report, method="B", scope="masked", code=3, pin=None):
        path = write(self.root / "metrics.json", report)
        before = snapshot(self.root)
        run = invoke("-m", "scripts.summarize_masked_psnr", "--report", path, "--method", method,
                     "--scope", scope, "--expected-plan", pin or self.pin)
        self.assertEqual(snapshot(self.root), before)
        self.assertEqual(run.returncode, code, run.stdout + run.stderr)
        result = json.loads(run.stdout)
        self.assertFalse(result["fair_scoring_admitted"] or result["held_out_verified"] or result["training_admitted"])
        self.assertEqual(result["status"], "hold" if code == 3 else "rejected")
        self.assertEqual(set(result["message"]), {"en", "zh-CN", "ja"})
        if code == 2:
            self.assertNotIn("psnr", result)
            self.assertNotIn("mse", result)
        return result

    def test_unequal_scalar_counts(self):
        result = self.check(self.report)
        self.assertEqual(result["valid_channels"], 540 + 3)
        self.assertAlmostEqual(result["mse"], 4 / 543)
        self.assertAlmostEqual(result["psnr"], 10 * math.log10(543 / 4))
        self.assertNotAlmostEqual(result["psnr"], 5 * (math.log10(180) + math.log10(3)))

    def test_zero_error_view_and_exact_group(self):
        self.assertAlmostEqual(self.check(self.report, "A", "whole")["mse"], 3 / 1152)
        self.assertEqual(self.check(self.report, "A")["psnr"],
                         dict(value=None, special="positive_infinity", reason="zero_mse"))

    def test_no_inference_or_partial_result(self):
        self.check({"mean_psnr": 20.0}, code=2)
        self.check(self.report, pin="0" * 64, code=2)
        for field, value in (("peak", 255), ("peak", True), ("input", "linear"), ("icc_conversion", "auto")):
            self.check(dict(self.report, **{field: value}), code=2)
        for case in ("empty", "short", "duplicate", "no_count", "pixels", "no_mse", "wrong_psnr",
                     "incomplete", "missing_peak", "other_peak", "wrong_mask"):
            with self.subTest(case=case):
                r = copy.deepcopy(self.report)
                group = r["methods"]["B"]
                rows = group["views"]
                pair = rows[1]["masked"]
                if case == "empty":
                    rows.clear()
                elif case == "short":
                    rows.pop()
                elif case == "duplicate":
                    rows[1] = rows[0]
                elif case == "no_count":
                    del pair["valid_channels"]
                elif case == "pixels":
                    pair["valid_channels"] = pair["valid_pixels"]
                elif case == "no_mse":
                    del pair["metrics"]["mse"]
                elif case == "wrong_psnr":
                    pair["metrics"]["psnr"] = 0
                elif case == "incomplete":
                    group["coverage"]["masked"]["mse"]["complete"] = False
                elif case == "missing_peak":
                    del r["peak"]
                elif case == "other_peak":
                    pair["peak"] = 255
                elif case == "wrong_mask":
                    r["plan"]["views"][0]["mask_sha256"] = "0" * 64
                self.check(r, code=2)


if __name__ == "__main__":
    unittest.main()
