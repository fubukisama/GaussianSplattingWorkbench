"""Independent projected observations. Run the packaged review entry, never a trainer."""
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
NAMES = ("left/frame.png", "right/frame.png", "three.png", "four.png", "loose.png")
IDS = (5, 13, 21, 37)


def dataset(root, binary=False, bad=False, model="PINHOLE"):
    # One calibration, four parallel cameras, 48 known targets at Z=5.
    # A forged point.error deliberately disagrees with the image residuals.
    group = root / "sparse/0"
    group.mkdir(parents=True)
    board = Image.new("L", (160, 120))
    board.putdata([255*((x//6+y//6) % 2) for y in range(120) for x in range(160)])
    for i, name in enumerate(NAMES):
        for folder in ("input", "images"):
            if i == 4 and folder == "images":
                continue
            path = root / folder / name
            path.parent.mkdir(parents=True, exist_ok=True)
            (board.filter(ImageFilter.GaussianBlur(2)) if i == 1 else board).convert("RGB").save(path)
    observations = [[] for _ in IDS]
    points = []
    for j in range(48):
        pid = 2**33 + j
        x, y = (j%8-3.5)/3, (j//8-2.5)/3
        links = []
        for i, cx in enumerate((-1., -.5, .5, 1.)):
            if j%8 < 2 and i >= 2:
                continue
            links.append((IDS[i], len(observations[i])))
            dx, dy = ((3., 4.), (0., 0.), (0., 1.), (0., 0.))[i]
            observations[i].append((80+20*(x-cx)+dx, 60+20*y+dy, pid))
        if bad:
            links[0] = (IDS[0], 999999)
        points.append((pid, x, y, 5., links))
    if binary:
        (group/"cameras.bin").write_bytes(struct.pack("<QiiQQdddd", 1, 9, 1, 160, 120, 100., 100., 80., 60.))
        with (group/"images.bin").open("wb") as out:
            out.write(struct.pack("<Q", 4))
            for i, tx in enumerate((1., .5, -.5, -1.)):
                out.write(struct.pack("<i7di", IDS[i], 1., 0., 0., 0., tx, 0., 0., 9))
                out.write(NAMES[i].encode()+b"\0"+struct.pack("<Q", len(observations[i])))
                for v in observations[i]:
                    out.write(struct.pack("<ddq", *v))
        with (group/"points3D.bin").open("wb") as out:
            out.write(struct.pack("<Q", len(points)))
            for p, x, y, z, links in points:
                out.write(struct.pack("<QdddBBBdQ", p,x,y,z,1,2,3,.123,len(links)))
                for link in links:
                    out.write(struct.pack("<ii", *link))
    else:
        (group/"cameras.txt").write_text("9 "+model+" 160 120 100 100 80 60\n", encoding="utf8")
        with (group/"images.txt").open("w", encoding="utf8") as out:
            for i, tx in enumerate((1., .5, -.5, -1.)):
                out.write(f"{IDS[i]} 1 0 0 0 {tx} 0 0 9 {NAMES[i]}\n")
                out.write(" ".join(str(n) for v in observations[i] for n in v)+"\n")
        with (group/"points3D.txt").open("w", encoding="utf8") as out:
            for p, x, y, z, links in points:
                out.write(f"{p} {x} {y} {z} 1 2 3 .123 "+" ".join(str(n) for pair in links for n in pair)+"\n")


def snapshot(root):
    return {p.relative_to(root): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in root.rglob("*") if p.is_file()}


class DiagnosticsTests(unittest.TestCase):
    def inspect(self, root, *args, detailed=True):
        before = snapshot(root)
        cmd = [sys.executable, "-B", str(ROOT/"native/worker/reconstruction_review.py"),
               "--backend-root", str(ROOT), "--dataset", str(root), *args]
        def run(extra):
            return subprocess.run(cmd+extra, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
        result = run(["--diagnostics"] if detailed else [])
        if result.returncode == 2 and b"unrecognized arguments: --diagnostics" in result.stderr:
            result = run([])  # Measure the unchanged product at the same public boundary.
        self.assertEqual(result.returncode, 0, (result.stderr, result.stdout[:300]))
        report = json.loads(result.stdout)
        self.assertEqual(snapshot(root), before)
        self.assertTrue(report["ready"])
        return report

    def test_photo(self):
        for binary in (False, True):
            with tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                dataset(root, binary)
                report = self.inspect(root)
                rows = {r["name"]: r for r in report["rows"]}
                self.assertIsNotNone(rows[NAMES[0]]["perImageError"], "MISSING_photo")
                for i, error in enumerate((5., 0., 1., 0.)):
                    row = rows[NAMES[i]]
                    self.assertAlmostEqual(row["perImageError"], error, places=6)
                    self.assertEqual(row["quality"]["matches"], 48 if i < 2 else 36)
                    self.assertAlmostEqual(row["quality"]["p95"], error, places=6)
                self.assertGreater(rows[NAMES[0]]["quality"]["sharpness"],
                                   rows[NAMES[1]]["quality"]["sharpness"])
                self.assertIsNone(rows[NAMES[4]]["perImageError"])
                self.assertIsNone(rows[NAMES[4]]["quality"]["matches"])
                self.assertEqual(report["trainingCount"], 4)
                self.assertNotIn("diagnostics", self.inspect(root, detailed=False))
                print("KNOWN_PHOTO", binary, [(r["name"], r["perImageError"], r["quality"]["sharpness"])
                                             for r in rows.values()])

    def test_unmatched_links_and_missing_image(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dataset(root, True, bad=True)
            (root/"input"/NAMES[1]).unlink()
            r = {item["name"]:item for item in self.inspect(root)["rows"]}
            self.assertIsNone(r[NAMES[0]]["perImageError"])
            self.assertGreater(r[NAMES[0]]["quality"]["rejected"], 0)
            self.assertIsNone(r[NAMES[1]]["quality"]["sharpness"])
            self.assertAlmostEqual(r[NAMES[2]]["perImageError"], 1., places=6)

    def test_coverage(self):
        for binary in (False, True):
            with tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                dataset(root, binary)
                report = self.inspect(root)
                q = report["diagnostics"]
                self.assertIn("coverage", q, "MISSING_coverage")
                heat = q["coverage"]
                self.assertEqual(heat["kind"], "tie_points")
                self.assertEqual((heat["total"], heat["weak"]), (48, 12))
                self.assertEqual(heat["histogram"], [0, 0, 12, 0, 36, 0])
                self.assertEqual(len(heat["samples"]), 48)
                self.assertTrue(all(p[3] == (2 if p[0] < -.7 else 4) for p in heat["samples"]))
                self.assertTrue(heat["regions"] and all(r["center"][0] < -.7 for r in heat["regions"]))
                self.assertGreater(heat["regions"][0]["count"], 1)
                print("KNOWN_SUPPORT", binary, heat["histogram"])

    def test_render_support_is_separate_and_visibility_aware(self):
        from plyfile import PlyData, PlyElement
        import numpy as np
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dataset(root)
            model = root / "trained"
            model.mkdir()
            (model/"cfg_args").write_text("Namespace(source_path="+repr(str(root))+")")
            for dim in (2, 3):
                directory = model / f"point_cloud/iteration_{dim}"
                directory.mkdir(parents=True)
                names = ["x","y","z","opacity","rot_0","rot_1","rot_2","rot_3",
                         "f_dc_0","f_dc_1","f_dc_2"] + [f"scale_{i}" for i in range(dim)]
                p = np.zeros(4, dtype=[(k,"f4") for k in names])
                p["x"] = [0,1,80,0]
                p["z"] = [5,10,5,2]
                p["opacity"] = [3,3,3,-20]
                p["rot_0"] = 1
                for i in range(dim):
                    p[f"scale_{i}"] = -4
                PlyData([PlyElement.describe(p, "vertex")], text=False).write(str(directory/"point_cloud.ply"))
                args = ["--model-directory",str(model),"--iteration",str(dim)]
                report = self.inspect(root, *args)
                heat = report["diagnostics"]["surface"]
                self.assertEqual(heat["kind"], "visible_centers")
                self.assertEqual(heat["backend"], f"{dim}dgs")
                self.assertEqual(heat["iteration"], dim)
                self.assertEqual([v[3] for v in heat["samples"]], [4,3,0])
                self.assertEqual(heat["weak"], 1)
                self.assertEqual(heat["inputCount"], 4)
                print("KNOWN_VISIBLE", dim, heat["samples"])
            missing = self.inspect(root,"--model-directory",str(model),"--iteration","70")
            self.assertNotIn("surface", missing["diagnostics"])
            self.assertEqual(missing["diagnostics"]["surfaceStatus"], "model_unavailable")
            # Hand the same independently verified inputs to the real Windows UI.
            if os.getenv("GSW_DIAGNOSTICS_EVIDENCE") and os.getenv("GSW_REVIEW_JOB"):
                import shutil
                fixture = Path(os.environ["GSW_REVIEW_JOB"])/"diagnosis"
                shutil.copytree(root, fixture)
                (fixture/"trained/cfg_args").write_text("Namespace(source_path="+repr(str(fixture))+")")

    def test_advice(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dataset(root)
            report = self.inspect(root)
            q = report["diagnostics"]
            self.assertIn("risk", q, "MISSING_advice")
            rows = {r["name"]: r for r in report["rows"]}
            self.assertIn("reprojection", rows[NAMES[0]]["quality"]["flags"])
            self.assertIn("soft", rows[NAMES[1]]["quality"]["flags"])
            self.assertIn("unregistered", rows[NAMES[4]]["quality"]["flags"])
            self.assertNotIn("soft", rows[NAMES[3]]["quality"]["flags"])
            self.assertIn("more_angles", q["risk"]["actions"])
            self.assertIn("check_focus", q["risk"]["actions"])
            self.assertIn("check_alignment", q["risk"]["actions"])
            self.assertFalse(q["risk"]["accuracyVerified"])
            self.assertEqual(q["risk"]["severity"], "high" if not report["groups"][0]["usable"] else "review")
            self.assertEqual(self.inspect(root, detailed=False)["groups"], report["groups"])
            print("KNOWN_ADVICE", q["risk"])

    def test_textureless_inputs_and_no_solution_are_not_zero_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/"input").mkdir()
            Image.new("RGB",(128,128),"white").save(root/"input/white.png")
            (root/"input/broken.png").write_bytes(b"bad")
            result = self.inspect(root)
            self.assertEqual(result["diagnostics"]["risk"]["severity"], "insufficient")
            self.assertNotIn("coverage", result["diagnostics"])
            a, b = result["rows"]
            self.assertEqual(a["quality"]["sharpnessStatus"], "decode_failed")
            self.assertEqual(b["quality"]["sharpnessStatus"], "low_texture")
            self.assertIsNone(b["quality"]["sharpness"])
            self.assertIsNone(b["perImageError"])
            self.assertNotIn("soft", b["quality"]["flags"])
            self.assertNotIn("unregistered", b["quality"]["flags"])

    def test_wrong_frame_must_not_reuse_estimate(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dataset(root)
            model = root/"output"
            model.mkdir()
            (model/"cfg_args").write_text("Namespace(source_path="+repr(str(root))+", eval=True)")
            p = model/"point_cloud/iteration_17"
            p.mkdir(parents=True)
            (p/"point_cloud.ply").write_bytes(b"unknown")
            r = self.inspect(root,"--model-directory",str(model),"--iteration","17")
            self.assertIsNone(r["trainingCount"])
            self.assertNotIn("surface",r["diagnostics"])
            self.assertIn("unknown_input", r["diagnostics"]["risk"]["reasons"])

    def test_existing_poses_do_not_fabricate_tracks(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for split in ("train","val","test"):
                Image.new("RGB",(64,48),"gray").save(root/(split+".png"))
                (root/f"transforms_{split}.json").write_text(json.dumps(dict(camera_angle_x=.8,
                    frames=[dict(file_path="./"+split,transform_matrix=[
                        [1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]])])))
            r = self.inspect(root)
            self.assertEqual(r["trainingCount"],1)
            self.assertIsNone(r["registeredCount"])
            self.assertTrue(all(row["perImageError"] is None for row in r["rows"]))
            self.assertIn("known_poses",r["diagnostics"]["risk"]["reasons"])
            self.assertNotIn("coverage",r["diagnostics"])

    def test_brief_preflight_reflects_the_full_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dataset(root)
            report = self.inspect(root)
            summary = self.inspect(root, "--summary-only")
            self.assertEqual(summary["risk"],report["diagnostics"]["risk"])
            self.assertEqual(summary["identity"],report["identity"])
            self.assertNotIn("rows", summary)
            self.assertNotIn("points", summary)

    def test_rotation_and_distorted_sensor_coordinates(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dataset(root)
            g = root/"sparse/0"
            (g/"cameras.txt").write_text("9 SIMPLE_RADIAL 160 120 100 80 60 0.1\n")
            # World (1,0,5), first camera rotates 90 degrees around Z.
            # Radial factor 1 + 0.1 * 0.2**2 = 1.004.
            (g/"images.txt").write_text(
                "5 0.7071067811865476 0 0 0.7071067811865476 0 0 0 9 left/frame.png\n80 80.08 123\n"
                "13 1 0 0 0 0 0 0 9 right/frame.png\n100.08 62 123\n"
                "21 1 0 0 0 0 0 -8 9 three.png\n80 60 123\n")
            (g/"points3D.txt").write_text("123 1 0 5 20 25 40 0.1 5 0 13 0 21 0\n")
            report = self.inspect(root)
            rows = {r["name"]: r for r in report["rows"]}
            self.assertAlmostEqual(rows[NAMES[0]]["perImageError"],0.,places=6)
            self.assertAlmostEqual(rows[NAMES[1]]["perImageError"],2.,places=6)
            self.assertIsNone(rows[NAMES[2]]["perImageError"])
            self.assertIsNone(rows[NAMES[1]]["pose"])  # no new unsupported training camera
            self.assertEqual(report["diagnostics"]["coverage"]["histogram"],[0,0,1,0,0,0])

    def test_display_sampling_is_not_the_observation_denominator(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dataset(root)
            count=12011
            g=root/"sparse/0"
            with (g/"images.txt").open("w") as f:
                for i in range(2):
                    f.write(f"{IDS[i]} 1 0 0 0 {i} 0 0 9 {NAMES[i]}\n")
                    f.write(" ".join(f"{80+20*(j/count+i)} 60 {j+1}" for j in range(count))+"\n")
            with (g/"points3D.txt").open("w") as f:
                for j in range(count):
                    f.write(f"{j+1} {j/count} 0 5 100 20 90 0.1 5 {j} 13 {j}\n")
            report=self.inspect(root)
            heat=report["diagnostics"]["coverage"]
            self.assertEqual((heat["total"],heat["weak"],len(heat["samples"])),(count,count,12000))
            self.assertEqual([r["quality"]["matches"] for r in report["rows"] if r["registered"]], [count,count])
            print("KNOWN_DISPLAY", heat["total"], len(heat["samples"]))
