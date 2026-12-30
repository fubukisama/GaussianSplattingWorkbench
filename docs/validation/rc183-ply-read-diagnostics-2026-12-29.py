"""Supply before then after triples of readback probe, QM directory and application."""
import hashlib
import os
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

assert __debug__ and len(sys.argv) == 7
head = (b"ply\nformat ascii 1.0\nelement vertex 3\nproperty double X\n"
        b"property float y\nproperty float z\n")
plain = head + b"end_header\n"
lists = head + b"property list uchar short samples\nend_header\n"
mesh = head + b"element face 2\nproperty list uchar int vertex_indices\nend_header\n"
start = b"0 0 0\n \t\r\n1 0 0\r\n\n"
good = start + b" 0\t2 0"
listed = b"0 0 0 2 3 4\n1 0 0 0\r\n \n0 2 0 "
# Context is within the declared element. Blank lines never advance a record index.
cases = {
    "full": (plain+start+b"5 bad 0\n", ("vertex", 3, "y")),
    "short": (plain+start+b"5 1\n", ("vertex", 3, "z")),
    "first": (plain+b"\nwrong 0 0\n1 0 0\n0 1 0\n", ("vertex", 1, "X")),
    "eof": (plain+start, ("vertex", 3, None)),
    "list_count": (lists+listed+b"1.5 4\n", ("vertex", 3, "samples")),
    "list_short": (lists+listed+b"2 4\n", ("vertex", 3, "samples")),
    "list_item": (lists+listed+b"2 4 bad\n", ("vertex", 3, "samples")),
    "face": (mesh+good+b"\n3 0 1 2\n\n3 0 1 bad\n", ("face", 2, "vertex_indices")),
    "valid_list": (lists+listed+b"2 4 5\n", None),
    "nan": (plain+start+b"nan 1 0\n", None),
    "binary": (plain.replace(b"ascii", b"binary_big_endian") +
               b"".join(struct.pack(">dff", i, -1, 2) for i in range(3)), None),
}


def run(exe, catalog, lang, root, data, paged=False):
    root.mkdir()
    path, target = root/"入力 test.ply", root/"checked.csv"
    path.write_bytes(data)
    env = os.environ.copy()
    env.pop("GSW_FORCE_POINT_PAGING", None)
    if paged:
        env["GSW_FORCE_POINT_PAGING"] = "1"
        env["XDG_CACHE_HOME"] = str(root.parent/(root.name+"-cache"))
    call = subprocess.run([exe, path, catalog/f"workbench_{lang}.qm", target],
                          timeout=10, check=True, capture_output=True, env=env)
    result = json.loads(call.stdout)
    assert path.read_bytes() == data and result["csv"] == target.exists()
    expected = {path, target} if target.exists() else {path}
    if paged:
        cache = root/".gsw-cache"
        assert cache.is_dir() and not list(cache.iterdir())
        expected.add(cache)
    assert set(root.iterdir()) == expected
    result["input"] = hashlib.sha256(data).hexdigest()
    if target.exists():
        result["output"] = hashlib.sha256(target.read_bytes()).hexdigest()
    return result


def suite(exe, catalog):
    out = {}
    with tempfile.TemporaryDirectory(prefix="rc183-") as tmp:
        for lang in ("en_US", "zh_CN", "ja_JP"):
            results = out[lang] = {}
            for name, (data, context) in cases.items():
                root = Path(tmp)/(lang+name)
                results[name] = run(exe, catalog, lang, root, data)
            for name in ("first", "full", "short", "eof"):
                root = Path(tmp)/(lang+"paged_"+name)
                results["paged_"+name] = run(exe, catalog, lang, root, cases[name][0], True)
            # Retry the failed export name from an independently prepared complete source.
            parent = Path(tmp)/(lang+"full")
            src, dest = parent/"corrected.ply", parent/"checked.csv"
            assert not dest.exists()
            src.write_bytes(plain+good)
            retry = json.loads(subprocess.run([exe, src, catalog/f"workbench_{lang}.qm", dest],
                               capture_output=True, check=True, timeout=10).stdout)
            assert retry["loaded"] and retry["visited"] and retry["csv"]
            assert (parent/"入力 test.ply").read_bytes() == cases["full"][0] and src.read_bytes() == plain+good
            results["retry"] = hashlib.sha256(dest.read_bytes()).hexdigest()
    return out


slots = {"first": (1, "X"), "full": (3, "y"), "short": (3, "z"), "eof": (3, "X")}
reasons = {
    "full": "ASCII PLY record contains an invalid number.",
    "first": "ASCII PLY record contains an invalid number.",
    "short": "ASCII PLY record has fewer values than its header declares.",
    "eof": "Unexpected end of ASCII PLY data.",
    "list_count": "ASCII PLY list length is invalid.",
    "list_short": "ASCII PLY list property is truncated.",
    "list_item": "ASCII PLY list contains an invalid number.",
    "face": "ASCII PLY list contains an invalid number.",
}
location = "Element %1, record %2, property %3."
missing = "Expected record %2 of element %1."
paged_error = "Invalid or missing ASCII PLY value. Expected vertex %1, property %2."
translations = json.loads((Path(__file__).resolve().parents[2]/"native/i18n/catalog.json").read_bytes())


def fill(message, lang, *args):
    result = translations[message][lang]
    for n, value in enumerate(args, 1):
        result = result.replace("%"+str(n), str(value))
    return result


def validate(before, after):
    for lang, reports in after.items():
        for key, current in reports.items():
            previous = before[lang][key]
            name = key.removeprefix("paged_")
            if name not in reasons:
                assert previous == current
                if name == "nan":
                    assert current["loaded"] and current["preview"] == 2
                    assert not current["visited"] and not current["csv"]
                elif name != "retry":
                    assert current["loaded"] and current["visited"] and current["csv"]
                continue
            element, i, prop = cases[name][1]
            reason = fill(reasons[name], lang)
            detail = fill(location if prop else missing, lang, element, i, prop)
            error = reason+" "+detail
            assert previous["visitorError"] == previous["csvError"] == reason
            assert not current["loaded"] and not current["visited"] and not current["csv"]
            assert current["preview"] == 0
            assert current["importCheck"] == (name in ("first", "full", "list_item", "face"))
            loaded_error = error
            if name != key:
                loaded_error = fill(paged_error, lang, *slots[name])
                if lang == "en_US":
                    assert previous["loadError"] == f"ASCII PLY vertex {i-1} has an invalid or missing value."
            else:
                assert previous["loadError"] == reason
            assert dict(previous, loadError=loaded_error, visitorError=error, csvError=error) == current, key


def application(app, changed):
    results = {}
    with tempfile.TemporaryDirectory(prefix="rc183-app-") as tmp:
        for name, (i, prop) in slots.items():
            root = Path(tmp)/name
            root.mkdir()
            src = root/"input.ply"
            data = cases[name][0]
            src.write_bytes(data)
            cmd = [app, "--rebuild-point-cache", src]
            r = subprocess.run(cmd, capture_output=True, timeout=10)
            error = (fill(paged_error, "en_US", i, prop) if changed
                     else f"ASCII PLY vertex {i-1} has an invalid or missing value.")
            assert r.returncode == 1 and json.loads(r.stdout) == {"status": "failed", "error": error}, r
            assert src.read_bytes() == data and not list((root/".gsw-cache").iterdir())
            results[name] = dict(json.loads(r.stdout), exit=r.returncode)
        fixed = root/"good.ply"
        fixed.write_bytes(plain+good)
        marker = root/"cancel"
        marker.write_bytes(b"1")
        cmd = [app, "--rebuild-point-cache", fixed]
        r = subprocess.run(cmd+["--cancel-file", marker], timeout=10, capture_output=True)
        assert r.returncode == 3 and json.loads(r.stdout) == {"status": "cancelled"}
        assert not list((root/".gsw-cache").iterdir())
        results["cancel"] = dict(json.loads(r.stdout), exit=r.returncode)
        r = subprocess.run(cmd, timeout=10, capture_output=True, check=True)
        obj = json.loads(r.stdout)
        assert obj.pop("source") == str(fixed) and obj["status"] == "rebuilt" and obj["points"] == 3
        assert fixed.read_bytes() == plain+good and marker.read_bytes() == b"1"
        results["success"] = dict(obj, exit=r.returncode)
    return results


if __name__ == "__main__":
    first, qm1, app1, last, qm2, app2 = [Path(p).resolve(strict=True) for p in sys.argv[1:]]
    old, new = suite(first, qm1), suite(last, qm2)
    validate(old, new)
    old_app, new_app = application(app1, False), application(app2, True)
    for label in ("cancel", "success"):
        assert old_app[label] == new_app[label]
    print(json.dumps(dict(before=old, after=new, oldApp=old_app, newApp=new_app), ensure_ascii=False))
