"""Compare the standalone opt-in with the original worker's geometry on synthetic inputs."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import numpy as np
from PIL import Image

from native.backend import camera_dataset as cd, initialization as init
from native.backend.camera_admission import admit_locked_dataset
from scripts import initialization_projection as fast
from scripts.test_check_training_initialization import TOOL, VIEWS, imported, snapshot


class ReadOnlyProjectionTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def check(self, path, identity, code, *, enabled=True, backend="3dgs", lang="zh_CN", control=b""):
        before = snapshot(self.root)
        command = [sys.executable, "-I", "-B", TOOL, "--dataset", path, "--expected-identity", identity,
                   "--backend", backend, "--language", lang, "--resolution", "1"]
        if enabled:
            command.append("--fast-diagnostic")
        proc = subprocess.run(command, cwd=self.root, input=control, capture_output=True, timeout=20)
        self.assertEqual(proc.returncode, code, (proc.stderr, proc.stdout))
        self.assertEqual(snapshot(self.root), before)
        self.assertNotIn(str(self.root), proc.stdout.decode("utf-8"))
        return json.loads(proc.stdout)

    def compare(self, path, identity, code, **kwargs):
        reference = self.check(path, identity, code, enabled=False, **kwargs)
        result = self.check(path, identity, code, **kwargs)
        info = result.pop("fast_diagnostic", None)
        self.assertEqual(result, reference)
        if result["status"] in ("geometry_pass_only", "rejected"):
            self.assertFalse(result["training_verified"])
            self.assertTrue(result["geometry_only"])
            self.assertEqual(info["full_reference_views"] + info["witness_reference_views"],
                             result["training_views"])
        else:
            self.assertIsNone(info)
        return result

    def test_multilingual_help_with_cp932_parent(self):
        proc = subprocess.run([sys.executable, "-B", TOOL, "--help"], capture_output=True,
                              env=dict(os.environ, PYTHONIOENCODING="cp932"), cwd=self.root, timeout=20)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        for term in ("--fast-diagnostic", "Read-only", "只读", "読み取り専用"):
            self.assertIn(term, proc.stdout.decode("utf-8"))

    def test_all_reasons_and_splits_in_three_languages(self):
        path = imported(self.root)
        identity = admit_locked_dataset(path)["dataset"]["data_identity"]
        for backend in ("3dgs", "2dgs"):
            for lang in ("en_US", "zh_CN", "ja_JP"):
                result = self.compare(path, identity, 2, backend=backend, lang=lang)
                self.assertEqual(result["training_views"], 5)
                self.assertEqual(result["any_training_view"], 4)
                self.assertEqual([r["reason"] for r in result["rejected_views"]],
                                 ["outside", "outside", "near", "behind"])

    def test_pass_witness_cancel_identity_and_image_change(self):
        path = imported(self.root, [VIEWS[0], ("second.png", .02, 0.), VIEWS[-1]])
        data = admit_locked_dataset(path)["dataset"]
        identity = data["data_identity"]
        self.assertEqual(self.compare(path, "0" * 64, 3)["error"], "camera_data_identity_mismatch")
        result = self.check(path, identity, 130, control=b"cancel\n")
        self.assertEqual((result["status"], result["error"]), ("not_checked", "camera_import_cancelled"))
        self.assertEqual(self.compare(path, identity, 0)["status"], "geometry_pass_only")
        self.assertEqual(self.check(path, identity, 0)["fast_diagnostic"]["witness_reference_views"], 1)
        image = path / data["views"][0]["image_path"]
        original = image.read_bytes()
        Image.new("RGB", (64, 48), (66, 22, 99)).save(image)
        self.assertEqual(self.compare(path, identity, 3)["error"], "camera_image_hash_mismatch")
        image.write_bytes(original)
        self.assertEqual(self.compare(path, identity, 0, backend="2dgs")["status"], "geometry_pass_only")

    def test_bounds_missing_uncertain_unrepresentable_and_nonfinite(self):
        Image.new("RGB", (32, 24)).save(self.root / "frame.png")
        doc = {"schema": cd.SCHEMA, "source": {"kind": "synthetic"}, "normalization": {"mode": "none"},
               "scale": {"status": "arbitrary"}, "views": [{"view_id": "a", "image_path": "frame.png",
               "pixel_coordinates": "pixel_border", "split": "train", "c2w_opencv": np.eye(4).tolist(),
               "K": [[16., 0., 16.], [0., 16., 12.], [0., 0., 1.]]}]}
        path = self.root / cd.MANIFEST_NAME
        for bounds, code, status in ((None, 2, "needs_input"),
                  ([[-.01,-.01,.200000001],[.01,.01,.200000002]], 2, "rejected"),
                  ([[-1.,-1.,1.e39],[1.,1.,2.e39]], 3, "not_checked")):
            doc["initialization"] = {"kind": "random", "bounds": bounds, "count": 4, "seed": 17}
            cd.write_camera_dataset(doc, path)
            data = cd.load_camera_dataset(path)
            cd.write_camera_dataset(data, path)
            result = self.compare(path, data["data_identity"], code)
            self.assertEqual(result["status"], status)
            if status == "rejected":
                self.assertEqual(result["rejected_views"][0]["near_boundary_uncertain"], 4)
            else:
                self.assertNotIn("any_training_view", result)
        path.write_text(path.read_text("utf-8").replace("1e+39", "1e+999"), encoding="utf-8")
        self.assertIn("1e+999", path.read_text("utf-8"))
        self.assertEqual(self.compare(path, data["data_identity"], 3)["status"], "not_checked")

    def test_reference_disagreement_is_an_error(self):
        view = {"view_id":"front", "split":"train", "c2w_opencv": np.eye(4).tolist(), "width":32,
                "height":24, "K":[[16.,0.,16.],[0.,16.,12.],[0.,0.,1.]]}
        train = [view, dict(view, view_id="repeat")]
        norm = {"s":1., "R":np.eye(3).tolist(), "t":[0.,0.,0.]}
        points = np.array([[0.,0.,1.], [0.,0.,-1.]])
        rows, witnesses, union = fast._project(train, points, norm, 1, None)
        self.assertEqual((witnesses, union), ([0, 0], 1))
        with self.assertRaisesRegex(init.InitializationError, "initialization_reference_mismatch"):
            fast._confirm(train, points, norm, 1, None, rows, [0, 1], union)
        rows[0]["positive_depth"] = 2
        with self.assertRaisesRegex(init.InitializationError, "initialization_reference_mismatch"):
            fast._confirm(train, points, norm, 1, None, rows, witnesses, union)
        with self.assertRaisesRegex(init.InitializationError, "camera_import_cancelled"):
            fast._project(train, points, norm, 1, lambda: True)

    def test_float32_edges_and_distinct_union(self):
        center = float(np.float32(.2))
        step = float(np.spacing(np.float32(.2)))
        points = [(0., 0., z) for z in [-.1, 0., .05, *(center + step*j for j in
                  (-13, -12, -1, 0, 1, 12, 13)), .4]]
        for axis, limit in ((0, 1.), (1, .75)):
            for sign in (-1, 1):
                edge = np.float32(limit * sign)
                for value in (np.nextafter(edge, np.float32(-2)), edge, np.nextafter(edge, np.float32(2))):
                    points.append((float(value), 0., 1.) if axis == 0 else (0., float(value), 1.))
        points += [(0., 0., 1.)] * 2
        (self.root / "points3D.txt").write_text("".join(f"{i} {x} {y} {z} {i} 0 80 0\n"
            for i, (x,y,z) in enumerate(points, 1)), encoding="ascii")
        views = []
        for i, (ident, split, x, z) in enumerate((("ref","train",0.,0.), ("same","train",0.,0.),
                ("hidden","test",-2.,0.), ("shift","train",2.,0.), ("outside","train",4.,0.),
                ("near","train",0.,.95), ("behind","train",0.,1.5))):
            name = ident + ".png"
            Image.new("RGB", (32,24), (i,70,80)).save(self.root / name)
            views.append({"view_id":ident, "split":split, "image_path":name, "pixel_coordinates":"pixel_border",
                "K":[[16.,0.,16.],[0.,16.,12.],[0.,0.,1.]],
                "c2w_opencv":[[1.,0.,0.,x],[0.,1.,0.,0.],[0.,0.,1.,z],[0.,0.,0.,1.]]})
        doc = {"schema":cd.SCHEMA, "pose_policy":"locked", "source":{"kind":"synthetic"},
               "initialization":{"kind":"sfm_sparse","format":"colmap_txt","path":"points3D.txt"},
               "scale":{"status":"arbitrary"}, "views":views, "transforms":{"canonical_to_training":{
                   "mode":"explicit", "s":1., "R":np.eye(3).tolist(), "t":[0.,0.,0.]}}}
        manifest = self.root / cd.MANIFEST_NAME
        cd.write_camera_dataset(doc, manifest)
        data = cd.load_camera_dataset(manifest)
        cd.write_camera_dataset(data, manifest)
        for backend in ("3dgs", "2dgs"):
            result = self.compare(self.root, data["data_identity"], 2, backend=backend)
            self.assertEqual(result["any_training_view"], 12)
            request = dict(schema=init.REQUEST_SCHEMA, input_data_identity=data["data_identity"],
                           initialization=data["initialization"], backend=backend, resolution=1)
            first = init.inspect_initialization(data, self.root, request)
            second = fast.inspect_diagnostic(data, self.root, request, None)
            self.assertEqual(first["coverage"]["per_view"], second["coverage"]["per_view"])
            rows = second["coverage"]["per_view"]
            self.assertEqual([r["inside_image"] for r in rows], [10,10,3,0,0,0])
            self.assertEqual(rows[0]["near_boundary_uncertain"], 5)


if __name__ == "__main__":
    unittest.main()
