"""Drive the actual CLI using only synthetic JSON receipts."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "scripts/check_rc28_receipt.py"


def sha(label):
    return hashlib.sha256(label.encode()).hexdigest()


def template(role="product"):
    p = ROOT / "docs/windows-acceptance" / ("rc28." + role + ".template.json")
    return json.loads(p.read_text(encoding="utf8"))


def complete(role="product"):
    data = template(role)
    data["cleanWorktree"] = True
    for slot, item in data["machines"].items():
        item.update(execution="executed", machineTag=sha(slot)[:32], platform="windows-x64",
                    gpuKind="physical", renderer="Example GPU", driver="example-1",
                    gpuEvidenceSha256=sha("gpu" + slot), proofSha256=sha(role + slot),
                    executableSha256=sha(role), photos=["passed"] * 12)
        item["checks"] = dict.fromkeys(item["checks"], "passed")
    return data


class Receipts(unittest.TestCase):
    def invoke(self, data, code, status, role="product", pin=True):
        with tempfile.TemporaryDirectory() as root:
            f = Path(root) / "验收 A.json"
            raw = (data if isinstance(data, str) else json.dumps(data)).encode()
            f.write_bytes(raw)
            args = [sys.executable, "-IBS", str(CLI), str(f)]
            if role == "test-only":
                args.append("--test-only")
            if pin:
                args.extend(["--binary-sha256", sha(role)])
            out = subprocess.run(args, cwd=root, capture_output=True, timeout=8)
            self.assertEqual((out.returncode, out.stderr), (code, b""), out.stdout)
            r = json.loads(out.stdout)
            self.assertEqual((r["status"], r["role"]), (status, role))
            self.assertEqual((r["authorizesUpdate"], r["hardwareVerified"], r["windowsAcceptance"]),
                             (False, False, "unverified"))
            self.assertNotIn(b"Example GPU", out.stdout)
            self.assertEqual({p.name: p.read_bytes() for p in Path(root).iterdir()}, {f.name: raw})
            return r

    def test_templates(self):
        for role in ("product", "test-only"):
            self.invoke(template(role), 3, "unknown", role, False)

    def test_complete_and_unpinned(self):
        self.invoke(complete(), 0, "records_complete")
        self.invoke(complete(), 3, "unknown", pin=False)

    def test_harness_cannot_replace_product(self):
        d = complete("test-only")
        self.invoke(d, 0, "test_only_records_complete", "test-only")
        self.invoke(d, 2, "invalid")
        self.invoke(complete(), 2, "invalid", "test-only")

    def test_photos_and_product_failures(self):
        d = complete()
        d["machines"]["A"]["photos"][-4:] = ["failed"] * 4
        self.assertEqual(self.invoke(d, 1, "failed")["slots"]["A"]["photoPassed"], 8)
        for key in complete()["machines"]["A"]["checks"]:
            x = complete()
            x["machines"]["B"]["checks"][key] = "failed"
            self.invoke(x, 1, "failed")

    def test_source_and_binary(self):
        for field in ("commit", "tree", "cleanWorktree"):
            d = complete()
            d[field] = False if field == "cleanWorktree" else template("test-only")[field]
            self.invoke(d, 2, "invalid")
        d = complete()
        d["machines"]["B"]["executableSha256"] = sha("test-only")
        self.invoke(d, 2, "invalid")

    def test_missing_and_skipped(self):
        d = complete()
        del d["machines"]["B"]
        self.invoke(d, 3, "unknown")
        d = complete()
        d["machines"]["A"]["checks"]["equal_length_rejected"] = "skipped"
        d["machines"]["B"]["photos"].pop()
        self.invoke(d, 3, "unknown")

    def test_hardware_and_duplicate(self):
        for key, value in (("renderer", "Mesa llvmpipe"), ("gpuKind", "software"),
                           ("proofSha256", None), ("driver", None)):
            d = complete()
            d["machines"]["B"][key] = value
            self.invoke(d, 3, "unknown")
        d = complete()
        d["machines"]["B"]["machineTag"] = d["machines"]["A"]["machineTag"]
        self.invoke(d, 2, "invalid")

    def test_contradiction_and_json(self):
        d = complete()
        d["machines"]["A"]["execution"] = "planned"
        self.invoke(d, 2, "invalid")
        self.invoke("{", 2, "invalid")
        self.invoke('{"role":1,"role":2}', 2, "invalid")


if __name__ == "__main__":
    unittest.main()
