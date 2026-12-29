"""Headless Linux replay for RC150. Only fresh synthetic fixtures, never user models."""
from hashlib import sha256
import json
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile


if not __debug__ or len(sys.argv) != 3:
    raise SystemExit("Expected unoptimized Python, RC148 probe and RC150 report probe")
HERE = Path(__file__).resolve().parent
CLI = HERE.parents[1] / "scripts" / "check_display_precision.py"
NATIVE = Path(sys.argv[2]).resolve(strict=True)
BASE = HERE / "rc148-las-survey-coordinate-2026-12-29"
# The published RC148 fixture helper takes argv[1] as its LAS probe.
FIX = runpy.run_path(str(BASE.with_suffix(".py")))
PREVIOUS = json.loads(BASE.with_suffix(".json").read_bytes())["cases"]


def snapshot(root):
    return {p.name: (sha256(p.read_bytes()).digest(), p.stat().st_mtime_ns)
            for p in root.iterdir() if p.is_file()}


def inspect(ply, expected_unit, previous=None):
    report = ply.with_name("測量 坐标.json")
    native = json.loads(subprocess.check_output([NATIVE, ply, report], timeout=15))
    before = snapshot(ply.parent)
    output = subprocess.run([sys.executable, "-I", "-B", CLI, report], timeout=15, capture_output=True)
    assert before == snapshot(ply.parent) and not output.stderr
    assert str(ply).encode() not in output.stdout
    result = json.loads(output.stdout)
    raw = json.loads(report.read_bytes())
    if expected_unit is None:
        assert raw["unitConflict"] and output.returncode == 2 and result["reason"] == "metadata_warning"
        assert "float32_spacing_source_units" not in result
        return {"rejected": result["reason"]}
    assert output.returncode == 0 and result["status"] == "estimate" and result["source_unit"] == expected_unit
    steps = result["float32_spacing_source_units"]
    assert [steps[axis] for axis in "xyz"] == native["gap"]
    distinct = len(set(map(tuple, native["points"])))
    if previous:
        assert [p[:3] for p in previous["points"]] == native["points"]
        assert previous["shift"] == raw["coordinates"]["displayShift"]
    return {"source_unit": expected_unit, "float32_spacing_source_units": steps,
            "records": len(native["points"]), "distinct_in_test_buffer": distinct,
            "automatic_shift": raw["coordinates"]["automaticDisplayShift"]}


def main(root):
    paired, direct = {}, {}
    for key in ("below_first", "at_first", "above_first", "small", "negative_edge", "large_signed"):
        src = root / (key + ".las")
        src.write_bytes(FIX["make_las"](FIX["CASES"][key]))
        twin = src.with_suffix(".laz")
        FIX["run"]("pack", src, twin)
        for path in (src, twin):
            expected = PREVIOUS[key]["files"][path.suffix[1:]]
            assert sha256(path.read_bytes()).hexdigest() == expected["source_sha256"]
            out = root / (path.name + ".result")
            loaded = FIX["run"]("inspect", path, out)
            ply = out / "work.ply"
            assert sha256(ply.read_bytes()).hexdigest() == expected["work_sha256"]
            result = inspect(ply, "u", loaded)
            assert result["distinct_in_test_buffer"] == PREVIOUS[key]["local_unique"]
            assert sha256(path.read_bytes()).hexdigest() == expected["source_sha256"]
            if key in paired:
                assert paired[key] == result
            paired[key] = result
    for unit in ("m", "cm", "mm", "zero", "conflict"):
        folder = root / unit
        folder.mkdir()
        ply = folder / "control.ply"
        units = ["cm", "m"] if unit == "conflict" else [] if unit == "zero" else [unit]
        header = "ply\nformat binary_little_endian 1.0\n" + "".join("comment unit: " + u + "\n" for u in units)
        points = [(0., 0., 0.)] if unit == "zero" else [(0., 0., 0.), (-32768., 2.**-10, 8.), (1., 2., 4.)]
        header += f"element vertex {len(points)}\nproperty double x\nproperty double y\nproperty double z\nend_header\n"
        ply.write_bytes(header.encode() + b"".join(struct.pack("<ddd", *p) for p in points))
        direct[unit] = inspect(ply, {"conflict": None, "zero": "u"}.get(unit, unit))
    print(json.dumps(dict(source="164c5f9cc635403a7a0413f99a2847b1c1a4c080",
                          paired_las_laz=paired, direct_ply=direct,
                          buffers="Test oracle only: count actual distinct local XYZ and check nextafterf gaps",
                          files="Each coordinate report and sibling files unchanged across the diagnostic"),
                     indent=2, sort_keys=True))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="rc150 ") as directory:
        main(Path(directory).resolve())
