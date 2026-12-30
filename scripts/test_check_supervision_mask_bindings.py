# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Synthetic original-grid mask review through the provider and real CLI."""
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

import numpy as np
from PIL import Image

from native.backend import camera_dataset as cd
from native.worker import canonical_training, quality_supervision as qs


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write(path, obj):
    path.write_bytes(json.dumps(obj, ensure_ascii=False, allow_nan=False).encode("utf-8"))


def fixture(root):
    grid = [[8., 0., 3.25], [0., 9., 2.75], [0., 0., 1.]]
    cameras = []
    for pos, key in enumerate(("A", "B", "held")):
        photo = Image.new("RGB", (8, 6), (40 + pos, 80, 50))
        photo.putpixel((0, 0), (0, 0, 0))
        photo.putpixel((1, 0), (220, 10, 170))
        photo.save(root / (key + ".png"))
        pose = np.eye(4)
        pose[0, 3] = pos * .01
        cameras.append(dict(view_id=key, image_path=key + ".png", width=8, height=6, K=grid,
                            split="test" if key == "held" else "train",
                            c2w_opencv=pose.tolist(), pixel_coordinates="pixel_border"))
    path = root / cd.MANIFEST_NAME
    cd.write_camera_dataset({"schema": cd.SCHEMA, "source": {"kind": "synthetic"},
                             "pose_policy": "locked", "scale": {"status": "arbitrary"},
                             "views": cameras, "initialization": {"kind": "random",
                                 "count": 8, "seed": 7, "frame": "source",
                                 "bounds": [[-.02, -.02, 2.], [.02, .02, 3.]]}}, path)
    canonical = cd.load_camera_dataset(path)
    cd.write_camera_dataset(canonical, path)
    # Pin the intended assignment before constructing any candidate manifest.
    labels = {"invalid": 0, "foreground": 255, "background": 127}
    review = dict(schema="gsw.reviewed_mask_bindings/1", dataset_identity=canonical["data_identity"],
                  pixel_coordinates="pixel_border", views=[])
    for key, pair in (("A", (255, 0)), ("B", (0, 255))):
        mask = Image.new("L", (8, 6), 127)
        mask.putpixel((0, 0), pair[0])
        mask.putpixel((1, 0), pair[1])
        asset = root / ("mask-" + key + ".png")
        mask.save(asset)
        review["views"].append(dict(view_id=key, image_sha256=sha(root / (key + ".png")),
                                    width=8, height=6, K=deepcopy(grid),
                                    mask_sha256=sha(asset), labels=labels.copy()))
    write(root / "review.json", review)

    manifest = dict(schema="gsw.quality_supervision/1", dataset_identity=canonical["data_identity"],
                    views=[])
    for camera in canonical["views"]:
        if camera["split"] != "train":
            continue
        asset = root / ("mask-" + camera["view_id"] + ".png")
        manifest["views"].append(dict(
            view_id=camera["view_id"], split="train", image_sha256=camera["sha256"],
            geometry=dict(width=8, height=6, K=deepcopy(camera["K"]), frame="camera",
                          distortion=[], pixel_coordinates="pixel_border"),
            mask=dict(path=asset.name, sha256=sha(asset), labels=labels.copy())))
    write(root / "masks.json", manifest)
    return review, manifest


def alternatives(manifest):
    swapped = deepcopy(manifest)
    a, b = swapped["views"]
    a["mask"], b["mask"] = b["mask"], a["mask"]
    relabeled = deepcopy(manifest)
    relabeled["views"][0]["mask"]["labels"].update(invalid=255, foreground=0)
    return swapped, relabeled


def provider_control(root, manifest):
    """Exercise the full-resolution training camera contract without starting training."""
    dataset = canonical_training.prepare_training_dataset(root / cd.MANIFEST_NAME, resolution=1)
    contract = canonical_training.training_contract(dataset)
    results = []
    for candidate in (manifest, *alternatives(manifest)):
        write(root / "masks.json", candidate)
        provider = qs.load_supervision(root / "masks.json", contract, kind="mask")
        payload = provider.for_view("A")
        results.append(dict(identity=provider.identity, counts=provider.report["counts"],
                            foreground=payload["foreground_weights"][0, :2].tolist(),
                            background=payload["background_weights"][0, :2].tolist()))
    return results


class MaskBindingChecks(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="mask binding ")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "合成画像"
        self.root.mkdir()
        self.review, self.manifest = fixture(self.root)
        self.receipt = self.root / "review.json"
        self.pin = sha(self.receipt)
        self.current = self.root / "masks.json"
        self.target = self.root / "existing.json"
        self.target.write_bytes(b'{"previous":true}\n')

    def snapshot(self):
        return {p.relative_to(self.root): sha(p) if p.is_file() else None
                for p in self.root.rglob("*")}

    def cli(self, reason=None, *, pin=None, extra=()):
        before = self.snapshot()
        args = [sys.executable, "-I", "-B", ROOT / "scripts/check_supervision_mask_bindings.py",
                "--dataset", self.root, "--supervision", self.current, "--receipt", self.receipt,
                "--expected-receipt-sha256", self.pin if pin is None else pin, *extra]
        result = subprocess.run(args, cwd=self.root, capture_output=True, timeout=30)
        self.assertEqual(before, self.snapshot())
        self.assertEqual(result.stderr, b"")
        report = json.loads(result.stdout.decode("utf-8"))
        self.assertNotIn(str(self.root), str(report))
        self.assertEqual(result.returncode, 2 if reason else 3, report)
        self.assertEqual(report["status"], "rejected" if reason else "hold")
        self.assertEqual(report.get("code"), reason)
        for field in ("training_admitted", "fair_scoring_admitted", "masks_applied",
                      "depth_checked", "provenance_verified"):
            self.assertIs(report[field], False)
        for field in ("message", "manual_review"):
            self.assertEqual(set(report[field]), {"en", "zh-CN", "ja"})
        if reason:
            self.assertNotIn("bindings_match", report)
        else:
            self.assertIs(report["bindings_match"], True)
            self.assertEqual(report["train_views"], 2)
            self.assertEqual(report["receipt_sha256"], sha(self.receipt))
            self.assertEqual(report["supervision_sha256"], sha(self.current))
            self.assertEqual(report["counts"], dict(foreground_pixels=2, background_pixels=92,
                                                    invalid_pixels=2))
        return report

    def test_real_provider_new_declarations_reverse_semantics_without_count_change(self):
        with Image.open(self.root / "A.png") as photo:
            self.assertEqual(photo.getpixel((0, 0)), (0, 0, 0))
            self.assertEqual(photo.getpixel((1, 0)), (220, 10, 170))
        rows = provider_control(self.root, self.manifest)
        self.assertEqual([v["foreground"] for v in rows], [[1, 0], [0, 1], [0, 1]])
        self.assertEqual([v["background"] for v in rows], [[0, 0]] * 3)
        self.assertEqual([v["counts"] for v in rows], [rows[0]["counts"]] * 3)
        self.assertEqual(len({v["identity"] for v in rows}), 3)

    def test_original_order_and_reordered_declarations(self):
        self.cli()
        self.manifest["views"].reverse()
        write(self.current, self.manifest)
        self.cli()
        self.review["views"].reverse()
        write(self.receipt, self.review)
        self.cli("receipt_hash_mismatch")
        self.cli(pin=sha(self.receipt))

    def test_two_masks_rehashed_in_place_and_original_restored(self):
        a, b = [self.root / ("mask-" + k + ".png") for k in ("A", "B")]
        original = [a.read_bytes(), b.read_bytes()]
        a.write_bytes(original[1])
        b.write_bytes(original[0])
        self.cli("supervision_asset_hash_mismatch")
        update = deepcopy(self.manifest)
        for row in update["views"]:
            row["mask"]["sha256"] = sha(self.root / row["mask"]["path"])
        write(self.current, update)
        report = self.cli("binding_mismatch")
        self.assertEqual(report["differences"], [dict(view_id=k, fields=["mask_sha256"]) for k in "AB"])
        a.write_bytes(original[0])
        b.write_bytes(original[1])
        write(self.current, self.manifest)
        self.cli()

    def test_swapped_paths_and_redefined_labels(self):
        swapped, relabeled = alternatives(self.manifest)
        write(self.current, swapped)
        self.assertEqual(self.cli("binding_mismatch")["differences"],
                         [dict(view_id=k, fields=["mask_sha256"]) for k in "AB"])
        write(self.current, relabeled)
        self.assertEqual(self.cli("binding_mismatch")["differences"],
                         [dict(view_id="A", fields=["labels"])])
        # A different human declaration AND a replacement pin are not independently authenticatable.
        self.review["views"][0]["labels"].update(invalid=255, foreground=0)
        write(self.receipt, self.review)
        self.cli("receipt_hash_mismatch")
        self.cli(pin=sha(self.receipt))

    def test_changed_image_and_stale_declared_image(self):
        photo = self.root / "A.png"
        original = photo.read_bytes()
        photo.write_bytes((self.root / "B.png").read_bytes())
        self.cli("camera_image_hash_mismatch")
        photo.write_bytes(original)
        self.manifest["views"][0]["image_sha256"] = sha(self.root / "B.png")
        write(self.current, self.manifest)
        self.cli("supervision_image_hash_mismatch")

    def test_wrong_dataset_identity_on_either_side(self):
        self.review["dataset_identity"] = "0" * 64
        write(self.receipt, self.review)
        self.cli("camera_data_identity_mismatch", pin=sha(self.receipt))
        self.review["dataset_identity"] = self.manifest["dataset_identity"]
        write(self.receipt, self.review)
        self.manifest["dataset_identity"] = "0" * 64
        write(self.current, self.manifest)
        self.cli("supervision_dataset_identity_mismatch")

    def test_old_crop_and_exact_original_grid(self):
        g = self.manifest["views"][0]["geometry"]
        g["K"][0][2] -= 1
        write(self.current, self.manifest)
        self.cli("supervision_reprojection_required")
        g["K"][0][2] = 3.25 + 1e-13
        write(self.current, self.manifest)
        self.assertEqual(self.cli("binding_mismatch")["differences"], [dict(view_id="A", fields=["K"])])
        g["K"][0][2], g["K"][1][2] = 2.75, 2.25
        g["pixel_coordinates"] = "opencv_integer"
        write(self.current, self.manifest)
        self.cli()
        g["width"] = 7
        write(self.current, self.manifest)
        self.cli("supervision_reprojection_required")

    def test_independent_geometry_and_image_pins(self):
        pin = self.review["views"][0]
        pin["K"][0][2] -= 1
        pin.update(width=7, height=5, image_sha256="0" * 64)
        write(self.receipt, self.review)
        report = self.cli("binding_mismatch", pin=sha(self.receipt))
        self.assertEqual(report["differences"], [dict(view_id="A", fields=["K", "height", "image_sha256", "width"])])

    def test_manifest_members(self):
        a, b = self.manifest["views"]
        for rows, reason in (([a], "supervision_view_missing"),
                             ([a, b, a], "supervision_view_duplicate_or_invalid"),
                             ([a, b, dict(a, view_id="held")], "supervision_view_not_train")):
            write(self.current, dict(self.manifest, views=rows))
            self.cli(reason)

    def test_receipt_members(self):
        a, b = self.review["views"]
        for rows, missing, extra in (([a], ["B"], []), ([a, b, dict(a, view_id="held")], [], ["held"])):
            write(self.receipt, dict(self.review, views=rows))
            report = self.cli("receipt_members_mismatch", pin=sha(self.receipt))
            self.assertEqual([report["missing"], report["extra"]], [missing, extra])
        write(self.receipt, dict(self.review, views=[a, b, a]))
        self.cli("invalid_receipt_view", pin=sha(self.receipt))

    def test_ambiguous_receipt_and_label_code(self):
        self.review["views"][0]["labels"]["invalid"] = False
        write(self.receipt, self.review)
        self.cli("invalid_receipt_view", pin=sha(self.receipt))
        self.receipt.write_bytes(b'{"views":[],"views":[]}')
        self.cli("supervision_duplicate_json_key", pin=sha(self.receipt))

    def test_unreviewed_geometry_or_weights(self):
        row = self.manifest["views"][0]
        row["registration"] = {}
        write(self.current, self.manifest)
        self.cli("unreviewed_registration_or_weights")
        del row["registration"]
        weight = self.root / "weights.npy"
        np.save(weight, np.ones((6, 8), np.float32), allow_pickle=False)
        row["mask"]["weights"] = dict(path=weight.name, sha256=sha(weight))
        write(self.current, self.manifest)
        self.cli("unreviewed_registration_or_weights")

    def test_independent_digest_and_no_output_option(self):
        self.cli("receipt_hash_mismatch", pin="0" * 64)
        self.cli("expected_receipt_hash_required", pin="")
        self.cli("repeated_option", extra=("--receipt", self.receipt))
        self.cli("invalid_arguments", extra=("--output", self.target))


if __name__ == "__main__":
    unittest.main()
