"""Run under python3 -I -B in the private clean build root. No external inputs."""
import hashlib
from contextlib import redirect_stdout
from pathlib import Path
import io, json, runpy, subprocess, sys, tempfile

assert __debug__
p = Path.cwd()
docs = p / "source/docs/validation"
app = p / "linux/Gaussian Scene Workbench"
fil = p / "filter"
pager = p / "paged"
assert all(f.is_file() for f in (fil, pager, app))
assert p in Path(tempfile.gettempdir()).resolve().parents
filtered = runpy.run_path(str(docs / "rc177-binary-row-filter-throughput-2026-12-29.py"))
n = 8197
sha = filtered["sha"]
raw = filtered["header"](n) + filtered["block"](n)
dense = filtered["expect"](raw, n, "dense")
sparse = filtered["expect"](raw, n, "sparse")
runs = {}
with tempfile.TemporaryDirectory() as folder:
    src = Path(folder) / "input.ply"
    for label, mode, mask, wanted, guard, retry in [
            ("sparse", "filter", "sparse", sparse, False, None),
            ("dense", "export", "dense", dense, False, None),
            ("cancel_new", "cancel", "dense", None, False, dense),
            ("cancel_existing", "late", "dense", None, True, None),
            ("short_existing", "filter", "dense", None, True, None)]:
        source = raw[:-1] if label == "short_existing" else raw
        src.write_bytes(source)
        r = filtered["invoke"](fil, src, n, mode, mask, wanted, guard, retry)
        assert src.read_bytes() == source
        runs[label] = {k: r[k] for k in ("ok","cancelled","exit","progress","kept")}
        if retry is not None:
            runs[label]["retry"] = r["retry"]
        if wanted is not None:
            runs[label]["output"] = sha(wanted)
        runs[label]["source"] = sha(source)
        runs[label]["previousIntact"] = True if guard else None

sys.argv = ["pager", str(pager)]
capture = io.StringIO()
with redirect_stdout(capture):
    paged = runpy.run_path(str(docs / "rc179-paged-cache-throughput-2026-12-29.py"))
profiles = json.loads(capture.getvalue())
archived = (p / "rc179.json").read_bytes()
assert hashlib.sha1(b"blob " + str(len(archived)).encode() + b"\0" + archived).hexdigest() == "ce728bc002e26393812eebc7ce67f26c50b7aee5"
reference = json.loads(archived)["paired"]
pages = {}
for name in ("dense-profile", "sparse-profile", "spill-profile"):
    result = profiles[name]
    keys = ("full", "leaves", "nodes", "source", "payload", "indexWithoutPathOrDataFile")
    pages[name] = {k: result[k] for k in keys}
    assert all(result[k] == reference[name][k] for k in keys)
    for key in ("polls", "temporaryFiles"):
        v = result["samples"][0]["profile"][key]
        assert v == reference[name]["samples"][1]["profile"][key]
        pages[name][key] = v
cancel = profiles["dense-profile"]["samples"][0]["cancel"]
assert cancel == reference["dense-profile"]["samples"][1]["cancel"]
pages["dense-profile"]["cancel"] = cancel
short = paged["run"]("spill", "short")
assert short["samples"][0]["error"] == reference["spill-short"]["samples"][1]["error"]
pages["truncatedRejected"] = True
with tempfile.TemporaryDirectory(prefix="rc179-") as folder:
    root = Path(folder).resolve()
    cache = root / ".gsw-cache"
    src = root / "scan.ply"
    count = paged["generate"](src,"sparse")
    expected = reference["sparse-mask"]
    same = sha(src.read_bytes())
    assert same == expected["source"]
    mask = paged["launch"](0, src, "sparse", "mask")
    info = paged["inspect"](cache,src,count,mask,True)
    info["sourcePath"] = "<fixture>"
    mask["indexWithoutPathOrDataFile"] = sha(json.dumps(info,sort_keys=True).encode())
    assert all(mask[k] == expected[k] for k in keys if k != "source")
    pages["sparse-mask"] = {k: mask[k] for k in keys if k != "source"}
    assert sha(src.read_bytes()) == same
    masked_files = paged["snapshot"](cache)
    marker = root / "stop"
    marker.write_bytes(b"cancel")
    commands = []
    for stop in [False, True, False]:
        flags = ["--cancel-file", str(marker)] if stop else []
        pre = paged["snapshot"](cache)
        proc = subprocess.run([str(app), "--rebuild-point-cache", str(src)] + flags,
                              capture_output=True, timeout=20, preexec_fn=paged["limit"])
        post = paged["snapshot"](cache)
        answer = json.loads(proc.stdout)
        commands.append([proc.returncode, answer["status"], answer.get("points")])
        assert sha(src.read_bytes()) == same
        assert all(post[k] == v for k, v in masked_files.items())
        if stop:
            assert pre == post and proc.returncode == 3 and answer["status"] == "cancelled"
        else:
            assert proc.returncode == 0 and answer["status"] == "rebuilt"
            assert answer["points"] == reference["sparse-profile"]["full"]
            assert answer["source"] == str(src)
            unmasked, = [k for k in post if k.endswith(".json") and k not in masked_files]
            index = json.loads((cache / unmasked).read_bytes())
            assert index["dataFile"] not in pre and post[index["dataFile"]] == reference["sparse-profile"]["payload"]
print(json.dumps(dict(filtered=runs, pages=pages, application=commands), indent=2))
