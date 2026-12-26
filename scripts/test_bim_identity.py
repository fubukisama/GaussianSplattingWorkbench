"""Synthetic metadata controls. Never run Workbench or read a referenced URI."""
from contextlib import redirect_stdout
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import struct
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
EXAMPLES = HERE.parent / "docs" / "bim-identity"
SPEC = importlib.util.spec_from_file_location("audit", HERE / "audit_bim_identity.py")
audit = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(audit)


def glb(doc):
    # Both sample meshes reference one synthetic float32 point at the origin.
    doc = dict(doc, buffers=[{"byteLength": 12}])
    payload = json.dumps(doc, separators=(",", ":")).encode()
    payload += b" " * (-len(payload) % 4)
    return (struct.pack("<4sIIII", b"glTF", 2, 40 + len(payload), len(payload), 0x4E4F534A)
            + payload + struct.pack("<I4s", 12, b"BIN\0") + bytes(12))


class Identity(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.doc = json.loads((EXAMPLES / "source.gltf").read_bytes())
        self.mapping = json.loads((EXAMPLES / "mapping.json").read_bytes())

    def check(self, code, paths):
        def snapshot():
            return [(path.read_bytes(), path.stat().st_mtime_ns) for path in paths]

        original = snapshot()
        text = io.StringIO()
        with redirect_stdout(text):
            self.assertEqual(audit.main([str(p) for p in paths]), code, text.getvalue())
        self.assertEqual(original, snapshot())
        for private in (str(self.root), "Wall", self.mapping["bindings"][0]["globalId"]):
            self.assertNotIn(private, text.getvalue())
        result = json.loads(text.getvalue())
        if code != 2:
            self.assertIs(result["ifcCorrespondenceVerified"], False)
        return result

    def run_case(self, code, other=None, bind=True):
        source = self.root / "source.glb"
        source.write_bytes(glb(self.doc))
        if bind:
            self.mapping["sourceSha256"] = hashlib.sha256(source.read_bytes()).hexdigest()
        mapping = self.root / "mapping.json"
        mapping.write_text(json.dumps(self.mapping), encoding="utf-8")
        paths = [mapping, source]
        if other is not None:
            output = self.root / "comparison.glb"
            output.write_bytes(glb(other))
            paths.append(output)
        return self.check(code, paths)

    def test_published_examples(self):
        paths = [EXAMPLES / name for name in ("mapping.json", "source.gltf", "comparison.gltf")]
        self.check(0, paths[:2])
        rows = self.check(1, paths)["rows"]
        self.assertEqual(rows[0]["comparison"], dict(state="unique", locations=[dict(owner="node", index=1)]))
        self.assertEqual(rows[1]["comparison"]["state"], "not_found")

    def test_binary_and_anonymous_parent(self):
        result = self.run_case(0, self.doc)
        self.assertEqual(result["sourceCounts"]["node"]["unnamed"], 1)
        self.assertEqual(result["sourceCounts"]["mesh"]["missing"], 1)
        self.assertEqual(result["sourceSha256"], result["comparisonSha256"])

    def test_reordered_nodes(self):
        other = json.loads(json.dumps(self.doc))
        other["nodes"].reverse()
        other["scenes"][0]["nodes"] = [0]
        other["nodes"][0]["children"] = [2, 1]
        other["nodes"][2].pop("name")
        result = self.run_case(0, other)
        self.assertEqual(result["rows"][0]["comparison"]["locations"][0]["index"], 2)

    def test_no_extras(self):
        other = json.loads(json.dumps(self.doc))
        del other["nodes"][0]["extras"]
        del other["meshes"][1]["extras"]
        other["extras"] = {"gswAppliedModelTransform": True}
        rows = self.run_case(1, other)["rows"]
        self.assertEqual([r["comparison"]["state"] for r in rows], ["not_found", "not_found"])

    def test_duplicate_across_owners(self):
        self.doc["meshes"][0]["extras"] = {"IfcGUID": self.mapping["bindings"][0]["globalId"]}
        result = self.run_case(1)
        self.assertEqual(result["sourceCounts"]["duplicateIds"], 1)
        self.assertEqual(result["rows"][0]["source"]["state"], "duplicate")

    def test_duplicated_on_export(self):
        other = json.loads(json.dumps(self.doc))
        other["nodes"][1]["extras"] = other["nodes"][0]["extras"]
        self.assertEqual(self.run_case(1, other)["rows"][0]["comparison"]["state"], "duplicate")

    def test_missing_owner_and_wrong_index(self):
        self.mapping["bindings"][0]["index"] = 4
        self.assertEqual(self.run_case(1)["rows"][0]["source"]["state"], "missing_owner")
        self.mapping["bindings"][0]["index"] = 1
        self.assertEqual(self.run_case(1)["rows"][0]["source"]["state"], "missing_field")

    def test_wrong_id_and_invalid_value(self):
        values = self.doc["nodes"][0]["extras"]["BIM"]
        values["GlobalId"] = "2C12345678901234567890"
        self.assertEqual(self.run_case(1)["rows"][0]["source"]["state"], "mismatch")
        values["GlobalId"] = "unnumbered"
        self.assertEqual(self.run_case(1)["rows"][0]["source"]["state"], "invalid_field")

    def test_shared_or_unused_mesh(self):
        self.doc["nodes"][0]["mesh"] = 1
        self.assertEqual(self.run_case(1)["rows"][1]["source"]["state"], "shared_mesh")
        for node in self.doc["nodes"][:2]:
            node["mesh"] = 0
        self.assertEqual(self.run_case(1)["rows"][1]["source"]["state"], "unused_mesh")

    def test_mapping_is_one_to_one(self):
        a, b = self.mapping["bindings"]
        original = dict(b)
        b["globalId"] = a["globalId"]
        self.assertEqual(self.run_case(2)["reason"], "duplicate_binding")
        b.update(original, owner="node", index=0)
        self.assertEqual(self.run_case(2)["reason"], "duplicate_binding")

    def test_explicit_field_paths_only(self):
        self.mapping["fields"]["node"] = ["BIM.GlobalId"]
        self.assertEqual(self.run_case(1)["rows"][0]["source"]["state"], "missing_field")

    def test_source_container_digest(self):
        self.assertEqual(self.run_case(2, bind=False)["reason"], "source_mismatch")

    def test_global_id_lexical_shape(self):
        self.assertTrue(audit.global_id("3$1234567890123456789_"))
        self.mapping["bindings"][0]["globalId"] = "4A12345678901234567890"
        self.assertEqual(self.run_case(2)["reason"], "global_id_format")

    def test_unrelated_buffer_is_not_opened(self):
        self.doc["buffers"][0]["uri"] = "not-provided.bin"
        src = self.root / "sample.gltf"
        src.write_text(json.dumps(self.doc), encoding="utf-8")
        self.mapping["sourceSha256"] = hashlib.sha256(src.read_bytes()).hexdigest()
        mapping = self.root / "map.json"
        mapping.write_text(json.dumps(self.mapping), encoding="utf-8")
        self.check(0, [mapping, src])

    def test_incomplete_copy(self):
        src = self.root / "incomplete.glb"
        src.write_bytes(glb(self.doc)[:-1])
        result = self.check(2, [EXAMPLES / "mapping.json", src])
        self.assertEqual(result["reason"], "glb_header")


if __name__ == "__main__":
    unittest.main()
