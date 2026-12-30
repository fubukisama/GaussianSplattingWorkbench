"""Run the standalone CLI against temporary, synthetic, regular files only."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


TOOL = Path(__file__).with_name("audit_snapshot_identity.py").resolve()
HEADER = b"ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nend_header\n"
PLY = HEADER + b"0 0 0\n1 0 0\n0 1 0\n"
OTHER = HEADER + b"0 0 0\n2 0 0\n0 1 0\n"


def points(data):
    if not data.startswith(HEADER):
        raise ValueError()
    rows = [list(map(float, line.split())) for line in data[len(HEADER):].splitlines()]
    if len(rows) != 3 or any(len(row) != 3 for row in rows):
        raise ValueError()
    return rows


class Audit(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.snap = self.root / "sample.snapshot.json"
        self.ply = self.root / "cloud.ply"
        self.receipt = self.root / "receipt.json"
        self.scale = self.root / "cloud.camera-scale.json"
        self.rows = [{"id": i, "path": i + "/cloud.ply", "vertexCount": 3, "visible": True}
                     for i in ("layer-a", "layer-b")]
        self.state = {"schemaVersion": 1, "snapshotId": "sample-id",
                      "createdUtc": "2026-01-01T00:00:00.000Z",
                      "sourceProjectFilePath": str(self.root / "synthetic.gsw"),
                      "project": {"schemaVersion": 1, "rootPath": str(self.root),
                                  "sceneCollection": {"objects": self.rows, "activeId": "layer-a"}}}
        self.save()
        self.ply.write_bytes(PLY)

    def save(self):
        self.snap.write_text(json.dumps(self.state), encoding="utf8")

    def invoke(self, code, status, *options, layer="layer-a"):
        def files():
            return {p: p.read_bytes() for p in self.root.rglob("*") if p.is_file()}
        before = files()
        cmd = [sys.executable, "-IB", str(TOOL), "--snapshot", str(self.snap), "--ply", str(self.ply)]
        if layer:
            cmd.extend(["--layer", layer])
        result = subprocess.run(cmd + list(options), cwd=self.root, capture_output=True, text=True)
        self.assertEqual(files(), before)
        self.assertEqual(result.returncode, code, result.stdout + result.stderr)
        self.assertEqual(result.stderr, "")
        for value in (str(self.root), "sample-id", "layer-a", "cloud.ply"):
            self.assertNotIn(value, result.stdout)
        data = json.loads(result.stdout)
        self.assertEqual(data["status"], status)
        return data

    def baseline(self, layer="layer-a"):
        data = self.invoke(0, "recorded_only", "--record", layer=layer)
        self.assertEqual(data["snapshot_sha256"], hashlib.sha256(self.snap.read_bytes()).hexdigest())
        self.assertEqual(data["ply_sha256"], hashlib.sha256(PLY).hexdigest())
        self.assertEqual(data["bytes"], len(PLY))
        self.receipt.write_text(json.dumps(data), encoding="utf8")
        return "--trusted-receipt", str(self.receipt)

    def test_equal_length_different_valid_points_and_restored_copy(self):
        self.assertEqual(len(PLY), len(OTHER))
        self.assertNotEqual(points(PLY), points(OTHER))
        args = self.baseline()
        self.invoke(0, "snapshot_and_selected_ply_match", *args)
        self.ply.write_bytes(OTHER)
        self.invoke(1, "ply_mismatch", *args)
        self.ply = self.root / "relocated" / "cloud.ply"
        self.ply.parent.mkdir()
        self.ply.write_bytes(PLY)
        self.invoke(0, "snapshot_and_selected_ply_match", *args)

    def test_receipt_binds_exact_envelope_and_slot(self):
        args = self.baseline()
        self.invoke(1, "snapshot_or_layer_mismatch", *args, layer="layer-b")
        self.state["snapshotId"] = "later"
        self.save()
        self.invoke(1, "snapshot_or_layer_mismatch", *args)

    def test_scale_digest_only_and_no_auto_discovery(self):
        args = "--trusted-scale", str(self.scale)
        self.scale.write_text(json.dumps({"schema": "gsw.coordinate_export/1",
                                          "ply_sha256": hashlib.sha256(PLY).hexdigest()}))
        self.invoke(3, "unverified_no_baseline")
        self.invoke(3, "ply_matches_scale_snapshot_unverified", *args)
        self.ply.write_bytes(OTHER)
        self.invoke(1, "ply_mismatch", *args)

    def test_legacy_scene_path(self):
        del self.state["project"]["sceneCollection"]
        self.state["project"]["scenePath"] = "copy/cloud.ply"
        self.save()
        args = self.baseline(layer=None)
        self.invoke(0, "snapshot_and_selected_ply_match", *args, layer=None)

    def test_invalid_or_missing_evidence(self):
        error = "invalid_or_unreadable_input_or_selection"
        args = self.baseline()
        self.invoke(2, error, *args, layer="unknown")
        self.invoke(2, error, *args, layer=None)
        self.receipt.write_text("{}")
        self.invoke(2, error, *args)
        self.rows[1]["id"] = "layer-a"
        self.save()
        self.invoke(2, error, "--record")
        self.rows.pop()
        self.save()
        self.ply.unlink()
        self.invoke(2, error, "--record")


if __name__ == "__main__":
    unittest.main()
