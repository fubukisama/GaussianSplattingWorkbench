"""Linux CPU round trips. Only synthetic projects in a new temporary directory."""
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from zipfile import ZipFile


PROBE, TOOL = map(lambda s: str(Path(s).resolve()), sys.argv[1:])
PYTHON = [sys.executable, "-B", TOOL]


def sha(data):
    return hashlib.sha256(data).hexdigest()


def run(cmd, error=None):
    p = subprocess.run(cmd, capture_output=True, timeout=40)
    if error:
        assert p.returncode == (130 if error == "cancelled" else 1) and not p.stdout, (p.stdout, p.stderr)
        assert json.loads(p.stderr)["error"] == error, p.stderr
        return
    assert p.returncode == 0, p.stderr
    return json.loads(p.stdout)


def save(folder, data, maximum, mode="plain"):
    folder.mkdir()
    (folder / "source.csv").write_bytes(data)
    created = run([PROBE, folder, "write", str(maximum), mode])
    assert run([PROBE, folder, "read", "before", "-"]) == created
    assert (folder / "source.csv").read_bytes() == data
    return created


def fixture(unit, maximum, intensity, n=10):
    fields = [f"{c}[{unit}]" if unit else c for c in "XYZ"]
    if maximum:
        fields += ["R", "G", "B", "text_color_valid"]
    if intensity:
        fields += ["intensity", "intensity_valid"]
    lines = [",".join(fields)]
    value = {1: 0.12345678901234566, 255: 123, 65535: 47921, None: 0}[maximum]
    for i in range(n):
        row = [i, 0, 0] if i != 4 else [-123456789.12345679, 1e-11, 1e11]
        if maximum:
            row += {0: [0, 0, 0, 1], 2: [0, 0, 0, 0], 3: [value, "NA", 0, 0],
                    5: [value, maximum, value, 0]}.get(i, [value, maximum, 0, 1])
        if intensity:
            row += {0: [0, 1], 2: [-9999, 0], 3: ["NA", 0], 5: [-0.12345678901234566, 1]}.get(i, [i, 1])
        lines.append(",".join(map(str, row)))
    return ("\r\n".join(lines) + "\r\n").encode("ascii")


def ply(project, which=-1):
    with ZipFile(project) as archive:
        doc = json.loads(archive.read("project.json"))
        layer = doc["sceneCollection"]["objects"][which]
        return archive.read("data/" + layer["path"])


def split(payload, rgb, intensity):
    header, data = payload.split(b"end_header\n", 1)
    width = 24 + 28 * rgb + 10 * intensity
    # The normalized intensity display code may change when the retained range changes.
    return header, [data[i:i+width-intensity] for i in range(0, len(data), width)]


def commands(project, layer, output):
    return PYTHON + [project, "--layer-id", layer["id"], "--output", output]


def check(folder, unit, maximum, intensity, mode):
    data = fixture(unit, maximum, intensity)
    created = save(folder, data, maximum, mode)
    project = folder / "points.gsw"
    before = project.read_bytes()
    layer = created[-1]
    ids = run(PYTHON + [project, "--list"])["text_layer_candidates"]
    assert [o["id"] for o in created] == [o["layer_id"] for o in ids]
    source = ply(project)
    out = folder / "測量 原始属性.csv"
    receipt = run(commands(project, layer, out))
    assert receipt["source_ply_sha256"] == sha(source) and receipt["recorded_text_sha256"] == sha(data)
    assert receipt["unit"] == unit and receipt["rgb_maximum"] == maximum
    assert run([PROBE, folder, "read", "after", "-"]) == created
    for ext in (".csv", ".xyz"):
        assert (folder / ("before" + ext)).read_bytes() == (folder / ("after" + ext)).read_bytes()
    assert before == project.read_bytes() and (folder / "source.csv").read_bytes() == data
    rgb = maximum is not None
    header, original = split(source, rgb, intensity)
    if mode == "crop":
        parent = split(ply(project, 0), rgb, intensity)[1]
        assert original == [parent[i] for i in (0, 1, 2, 3, 5)]
    indices = [i for i in range(len(original)) if mode != "edit" or i not in (1, 8)]
    assert receipt["source_points"] == len(original) and receipt["exported_points"] == len(indices)
    with out.open(newline="", encoding="ascii") as f:
        rows = list(csv.DictReader(f))
    assert [int(row["ply_index_0"]) for row in rows] == indices
    assert f"X[{unit}]" in rows[0]
    if rgb:
        key = f"text_red[0..{maximum}]"
        assert rows[0][key] == rows[indices.index(2)][key] == "0"
        assert rows[0]["text_color_valid"] == "1" and rows[indices.index(2)]["text_color_valid"] == "0"
        assert rows[indices.index(3)][f"text_green[0..{maximum}]"] == "NA"
    else:
        assert "text_color_valid" not in rows[0] and receipt["valid_colors"] is None
    if intensity:
        assert rows[0]["intensity"] == "0" and rows[0]["intensity_valid"] == "1"
        assert rows[indices.index(2)]["intensity"] == "-9999" and rows[indices.index(2)]["intensity_valid"] == "0"
        assert rows[indices.index(3)]["intensity"] == "NA"
    else:
        assert "intensity" not in rows[0] and receipt["valid_intensities"] is None
    again = folder / "再导入"
    mapped = save(again, out.read_bytes(), maximum)[0]["meta"]
    actual_header, actual = split(ply(again / "points.gsw"), rgb, intensity)
    assert actual_header == header.replace(f"element vertex {len(original)}\n".encode(),
                                           f"element vertex {len(indices)}\n".encode())
    assert actual == [original[i] for i in indices]
    if rgb:
        assert mapped["rgbMaximum"] == maximum and mapped["validColorCount"] == receipt["valid_colors"]
    if intensity:
        assert mapped["validIntensityCount"] == receipt["valid_intensities"]
    return {"retained": indices, "csv_sha256": sha(out.read_bytes())}


def no_flags(root, missing):
    # No flag columns in the input. Only missing markers can mean invalid.
    data = b"X[cm],Y[cm],Z[cm],R,G,B,intensity\n"
    if not missing:
        data += b"0,0,0,0,0,0,0\n"
    data += b"1,1,1,0,NA,42,NA\n"
    layer = save(root, data, 255)[0]
    out = root / "attributes.csv"
    project = root / "points.gsw"
    before = project.read_bytes()
    receipt = run(commands(project, layer, out))
    assert receipt["valid_colors"] == receipt["valid_intensities"] == int(not missing)
    assert out.read_bytes().endswith(b"1,1,1,0,NA,42,0,NA,0," + (b"0\n" if missing else b"1\n"))
    assert run([PROBE, root, "read", "after", "-"]) == [layer]
    for ext in (".csv", ".xyz"):
        assert (root / ("before" + ext)).read_bytes() == (root / ("after" + ext)).read_bytes()
    again = root / "reimport"
    save(again, out.read_bytes(), 255)
    assert ply(again / "points.gsw") == ply(project)
    assert project.read_bytes() == before and (root / "source.csv").read_bytes() == data
    return {"retained": list(range(receipt["exported_points"])), "csv_sha256": sha(out.read_bytes())}


def controls(root):
    checked = []
    request = root / "cancel.flag"

    def refuse(tag, cmd, code):
        snapshot = {p: sha(p.read_bytes()) for p in root.rglob("*") if p.is_file()}
        run(cmd, code)
        assert {p: sha(p.read_bytes()) for p in root.rglob("*") if p.is_file()} == snapshot
        assert not list(root.rglob(".gsw-attrs-*"))
        checked.append(tag)

    for name, data, mode, code in [
        ("unknown_unit", fixture("", 255, True), "plain", "unit"),
        ("no_raw_properties", fixture("mm", None, False), "plain", "mapping"),
        ("all_deleted", fixture("mm", 255, True), "all", "empty"),
    ]:
        folder = root / name
        if mode == "all":
            folder.mkdir()
            (folder / "source.csv").write_bytes(data)
            layers = run([PROBE, folder, "write", "255", mode])
        else:
            layers = save(folder, data, 255)
        refuse(name, commands(folder / "points.gsw", layers[0], folder / "no.csv"), code)

    edited = root / "word_edit/points.gsw"
    with ZipFile(edited) as z:
        original = {name: z.read(name) for name in z.namelist()}
    layer = json.loads(original["project.json"])["sceneCollection"]["objects"][0]
    for name, code in [("no_encoding", "mapping"), ("conflicting_encoding", "ply"),
                       ("duplicate_id", "layer"), ("missing_mask", "edit"),
                       ("different_ply", "edit"), ("short_ply", "ply"),
                       ("overlap", "mapping"), ("unknown_polarity", "mapping"),
                       ("ambiguous_color", "mapping"), ("stale_counts", "mapping")]:
        members = dict(original)
        doc = json.loads(members["project.json"])
        obj = doc["sceneCollection"]["objects"][0]
        path = "data/" + obj["path"]
        if name == "no_encoding":
            del obj["textCloud"]["rgbMaximum"]
        elif name == "conflicting_encoding":
            obj["textCloud"]["rgbMaximum"] = 255
        elif name == "overlap":
            obj["textCloud"]["intensityValidityColumnZeroBased"] = 6
        elif name == "unknown_polarity":
            obj["textCloud"]["colorValidValue"] = 0
        elif name == "ambiguous_color":
            del obj["textCloud"]["colorValidValue"]
            del obj["textCloud"]["colorValidityColumnZeroBased"]
        elif name == "stale_counts":
            obj["textCloud"]["validIntensityCount"] -= 1
        elif name == "duplicate_id":
            doc["sceneCollection"]["objects"].append(obj)
        elif name == "missing_mask":
            del members["data/.gsw/point-edits/" + obj["pointEditKey"] + ".bin"]
        elif name == "different_ply":
            members[path] = ply(root / "word_other/points.gsw")
        else:
            members[path] = members[path][:-1]
        members["project.json"] = json.dumps(doc).encode()
        incomplete = root / (name + ".gsw")
        with ZipFile(incomplete, "x") as z:
            for p, b in members.items():
                z.writestr(p, b)
        refuse(name, commands(incomplete, layer, root / "no.csv"), code)
    out = root / "new.csv"
    refuse("missing_id", commands(edited, {"id": "unavailable"}, out), "layer")
    refuse("same_input", commands(edited, layer, edited), "output")
    refuse("already_exists", commands(edited, layer, edited.with_name("source.csv")), "output")
    refuse("missing_parent", commands(edited, layer, root / "absent/new.csv"), "output")
    refuse("wrong_extension", commands(edited, layer, root / "new.xyz"), "output")
    refuse("flag_equals_output", commands(edited, layer, out) + ["--cancel-file", out], "output")
    request.touch()
    refuse("cancel_at_start", commands(edited, layer, out) + ["--cancel-file", request], "cancelled")
    return checked


def interrupt(root):
    folder = root / "stream"
    folder.mkdir()
    data = fixture("cm", 255, True, 32768)
    (folder / "source.csv").write_bytes(data)
    layer = run([PROBE, folder, "write", "255", "plain"])[0]
    project = folder / "points.gsw"
    before = sha(project.read_bytes())
    target, flag = folder / "new.csv", folder / "stop"
    cmd = commands(project, layer, target)
    for race in (False, True):
        call = cmd if race else cmd + ["--cancel-file", flag]
        with subprocess.Popen(call, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as job:
            deadline = time.monotonic() + 15
            while time.monotonic() < deadline and job.poll() is None:
                if any(p.stat().st_size for p in folder.glob(".gsw-attrs-*/rows.part")):
                    if race:
                        with target.open("xb") as f:
                            f.write(b"existing\n")
                    else:
                        flag.touch()
                    break
                time.sleep(.001)
            stdout, stderr = job.communicate(timeout=30)
            assert not stdout and job.returncode == (1 if race else 130), (stdout, stderr)
            assert json.loads(stderr)["error"] == ("output" if race else "cancelled")
        assert not list(folder.glob(".gsw-attrs-*"))
        if race:
            assert target.read_bytes() == b"existing\n"
        else:
            assert not target.exists()
    new = folder / "retry.csv"
    assert run(commands(project, layer, new))["exported_points"] == 32768
    assert before == sha(project.read_bytes()) and data == (folder / "source.csv").read_bytes()
    return {"cancel_during_write": True, "late_occupied_name_preserved": True, "retry_points": 32768}


def main(root):
    os.environ["GSW_UNTITLED_ROOT"] = str(root / "workspaces")
    os.environ["TMPDIR"] = str(root)
    cases = {}
    for name, unit, maximum, intensity, mode in [
        ("byte", "m", 255, True, "plain"), ("word_edit", "mm", 65535, True, "edit"),
        ("unit_rgb", "cm", 1, False, "plain"), ("intensity", "mm", None, True, "plain"),
        ("tile", "mm", 65535, True, "crop"), ("normalized", "m", 1, True, "plain"),
    ]:
        cases[name] = check(root / name, unit, maximum, intensity, mode)
    cases["unflagged"] = no_flags(root / "unflagged", False)
    cases["all_missing"] = no_flags(root / "all_missing", True)
    save(root / "word_other", fixture("mm", 65535, True).replace(b"\r\n1,0,0,", b"\r\n7,0,0,", 1), 65535)
    return {"round_trips": cases, "unchanged_default_outputs": 2 * len(cases),
            "no_publication": controls(root), "stream": interrupt(root)}


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    with tempfile.TemporaryDirectory() as work:
        print(json.dumps(main(Path(work).resolve()), indent=2))
