"""Small PLY interop check using the Workbench geometry CLI and scale-version API.

Run with Python assertions enabled. The fixture writer and the binary output
oracle use struct rather than the product's PLY reader/writer.
"""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend import model_scale_version as scale

FORMATS = {"ascii": "", "binary_little_endian": "<", "binary_big_endian": ">"}
TRIANGLES = [(0, 1, 2), (2, 1, 3)]
RGB8 = [(0, 127, 253), (1, 44, 172), (191, 18, 231), (255, 0, 11)]
# Include unequal high and low bytes. Replicating an 8-bit channel in both
# bytes of a ushort would hide a byte swap.
RGB16 = [(0, 0x1234, 0xFF01), (0x0123, 0x2C10, 0xABC1), (0x8844, 0x4AD1, 0xF0A5), (65535, 0, 2573)]
OFFSET = 2.0 ** -15  # mm, observable in the doubles but below float32 spacing at 1024
HEIGHT_M = .032  # metres above a separate z=0 control
IDENTITY = [[1, 0, 0], [0, 1, 0], [0, 0, 1]]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write_candidate(path, encoding, wide, faces):
    prefix = FORMATS[encoding]
    xyz, color, face_key = (("double", "ushort", "vertex_index") if wide else
                            ("float", "uchar", "vertex_indices"))
    fields = [f"{xyz} {axis}" for axis in "xyz"] + [f"{color} {ch}" for ch in ("blue", "red", "green")]
    fields += ["uchar alpha", "float confidence", "uint station_id"]
    header = ["ply", "format " + encoding + " 1.0", "comment units mm",
              "comment panel A", "obj_info sample 1", "element vertex 4"]
    header += ["property " + field for field in fields]
    if faces:
        header += [f"element face {len(faces)}", "property list uchar int " + face_key,
                   "property ushort region"]
    out = bytearray(("\n".join(header) + "\nend_header\n").encode("ascii"))

    def emit(layout, row):
        if prefix:
            out.extend(struct.pack(prefix + layout, *row))
        else:
            out.extend((" ".join(map(str, row)) + "\n").encode("ascii"))

    expected = []
    for i, (red, green, blue) in enumerate(RGB16 if wide else RGB8):
        x = 1024 + 2000 * (i % 2)
        y = -512 + 1000 * (i // 2)
        bgr = (blue, red, green)
        tail = (*bgr, 255 - 39 * i, (i + 1) / 8, 3000000001 + 31 * i)
        emit(("dddHHH" if wide else "fffBBB") + "BfI", (x + OFFSET, y, 32, *tail))
        expected.append(((x + (OFFSET if wide else 0.)) * .001, y * .001, HEIGHT_M, *tail))
    for i, row in enumerate(faces):
        emit("B" + "i" * len(row) + "H", (len(row), *row, 400 + i))
    path.write_bytes(out)
    return expected, [f"double {axis}" for axis in "xyz"] + fields[3:], face_key


def write_reference(path, wide, mesh):
    # Independent uncoloured analytical floor in metres, same footprint.
    x = 1.024 + (OFFSET / 1000 if wide else 0.)
    rows = ["ply", "format ascii 1.0", "element vertex 4", "property double x",
            "property double y", "property double z"]
    if mesh:
        rows += ["element face 2", "property list uchar int vertex_indices"]
    rows += ["end_header", f"{x} -0.512 0", f"{x+2} -0.512 0", f"{x} 0.488 0", f"{x+2} 0.488 0"]
    if mesh:
        rows += ["3 0 1 2", "3 2 1 3"]
    path.write_bytes(("\n".join(rows) + "\n").encode("ascii"))


def check_export(source, target, wide, faces, expected, encoding):
    vertices, names, face_key = expected
    envelope = scale.inspect_model_scale_input(source)
    identity = envelope["data_identity"]
    info = scale.model_scale_input_summary(envelope)
    assert info["modelSha256"] == digest(source) and envelope["model"]["header"]["format"] == encoding
    assert info["vertexCount"] == 4 and info["faceCount"] == len(faces) and info["gaussianDimensions"] == 0
    request = dict(schema="gsw.scale_constraints/1", input_data_identity=identity, input_frame="source",
                   mode="scale_only", fit_tolerance_m=1e-8,
                   constraints=[dict(id="panel", kind="distance", role="fit", source_a=[0, 0, 0],
                                     source_b=[2000, 0, 0], reference_distance=2, reference_unit="m",
                                     reference_id="panel-width", provenance=dict(source="synthetic"))])
    out = scale.create_scaled_model_version(source, request, target, expected_identity=identity)
    model = Path(out["modelPath"])
    assert (target / "source/original.ply").read_bytes() == source.read_bytes()
    meta = json.loads(model.with_suffix(".camera-scale.json").read_bytes())
    assert meta["input_model"]["data_identity"] == identity and meta["input_model"]["sha256"] == digest(source)
    assert meta["ply_sha256"] == digest(model) and meta["scale"]["canonical_unit"] == "m"
    assert meta["applied_transform"]["s"] == .001 and meta["model_geometry_accuracy"] == "not_measured"
    header, body = model.read_bytes().split(b"end_header\n", 1)
    lines = header.decode("ascii").splitlines()
    assert lines[:2] == ["ply", "format binary_little_endian 1.0"]
    assert "comment units mm" not in lines and lines.count("comment units m") == 1
    assert "comment panel A" in lines and "obj_info sample 1" in lines
    props = ["property " + n for n in names]
    if faces:
        props.extend(["element face 2", "property list uchar int " + face_key, "property ushort region"])
    assert lines[lines.index("element vertex 4")+1:] == props
    vertex = struct.Struct("<ddd" + ("HHH" if wide else "BBB") + "BfI")
    offset = 0
    for row in vertices:
        assert vertex.unpack_from(body, offset) == row
        offset += vertex.size
    face = struct.Struct("<BiiiH")
    for i, row in enumerate(faces):
        assert face.unpack_from(body, offset) == (3, *row, 400 + i)
        offset += face.size
    assert offset == len(body)
    return identity, model


def config(source, ref, metric, kind):
    def record(path, factor, unit):
        return dict(path=str(path), unit=unit, frame="panel", sha256=digest(path),
                    to_evaluation=dict(input_frame="panel", output_frame="survey",
                                       s=factor, R=IDENTITY, t=[0, 0, 0]))
    candidate = record(source, 1., "m") if metric else record(source, .001, "mm")
    if kind:
        candidate["kind"] = kind
    reference = record(ref, 1., "m")
    reference["provenance"] = dict(role="independent_reference", source="synthetic floor")
    return dict(schema="gsw.geometry_evaluation_request/1", candidate=candidate, reference=reference,
                evaluation_frame=dict(id="survey", unit="m"), sampling=dict(seed=17, count=8),
                coverage_threshold=.04)


def cli(dest, source, ref, *, metric=False, kind=None, replay=None, error=None):
    request = None
    if replay:
        args = ["--replay-report", replay, "--report-sha256", digest(replay),
                "--candidate-input", source, "--reference-input", ref]
    else:
        request = dest.with_suffix(".json")
        request.write_bytes(json.dumps(config(source, ref, metric, kind)).encode())
        args = ["--config", request]
    files = (source, ref, replay if replay else request)
    before = [digest(p) for p in files]
    proc = subprocess.run([sys.executable, "-B", ROOT / "native/worker/geometry_evaluation.py",
                           *args, "--output-directory", dest], input=b"", capture_output=True, timeout=30)
    assert before == [digest(p) for p in files]
    result = json.loads(proc.stdout)
    if error:
        assert proc.returncode == 2 and not result["success"] and result["code"] == error, result
        assert not dest.exists()
        return error
    assert proc.returncode == 0 and result["success"], result
    if replay:
        assert result["replayInputsVerified"]
    report = json.loads((dest / "report.json").read_bytes())
    assert report["status"] == "measured" and not report["physical_model_accuracy_certified"]
    for role, sha in zip(("candidate", "reference"), before):
        item = report[role]
        assert item["sha256"] == sha and item["vertices"] == 4
        ratio = .001 if role == "candidate" and not metric else 1.
        assert item["transform"]["declared_unit_conversion"] == ratio
        assert item["transform"]["scale_relative_to_unit_conversion"] == 1.
    return report


def check_distances(dest, report, mesh, expected):
    n = 8 if mesh else 4
    for role in ("candidate", "reference"):
        assert report[role]["kind"] == ("mesh" if mesh else "points")
        assert report[role]["triangles"] == (2 if mesh else 0)
        other = "reference" if role == "candidate" else "candidate"
        stats = report[role + "_to_" + other]["statistics"]
        assert stats["finite_count"] == n == stats["sample_count"]
        values = [stats[k] for k in ("mean", "rmse", "median")] + [q["value"] for q in stats["quantiles"]]
        np.testing.assert_allclose(values, HEIGHT_M, rtol=0, atol=1e-15)
    complete = report["completeness"]
    assert complete["unit"] == "m" and complete["covered_count"] == n and complete["coverage_fraction"] == 1
    archive = dest / "distances.npz"
    assert digest(archive) == report["artifacts"]["distances"]["sha256"]
    with np.load(archive, allow_pickle=False) as data:
        if not mesh:
            np.testing.assert_array_equal(data["candidate_points"], [row[:3] for row in expected[0]])
        for k in ("candidate_distances", "reference_distances"):
            assert data[k].shape == (n,)
            np.testing.assert_allclose(data[k], HEIGHT_M, rtol=0, atol=1e-15)
        return {k: data[k].tobytes() for k in data.files}

def group(folder, wide, mesh):
    ref = folder / "floor.ply"
    write_reference(ref, wide, mesh)
    faces = TRIANGLES if mesh else []
    profile = dict(kind="mesh" if mesh else "points", xyz="double" if wide else "float",
                   rgb="ushort" if wide else "uchar", cases={})
    controls = {}
    for i, encoding in enumerate(FORMATS):
        path = folder / (encoding + ".ply")
        expected = write_candidate(path, encoding, wide, faces)
        raw = path.read_bytes()
        report_dir = folder / ("report" + str(i))
        report = cli(report_dir, path, ref)
        arrays = check_distances(report_dir, report, mesh, expected)
        ident, model = check_export(path, folder / ("baked" + str(i)), wide, faces, expected, encoding)
        assert raw == path.read_bytes()
        if i == 0:
            first = arrays
            pin = report_dir / "report.json"
            first_hash = digest(model)
            profile.update(indexProperty=expected[2] if mesh else None, exportedSHA256=first_hash,
                           firstRGB=(RGB16 if wide else RGB8)[0],
                           x0Metres=expected[0][0][0], samplesPerDirection=report["completeness"]["covered_count"],
                           archiveSHA256=report["artifacts"]["distances"]["sha256"],
                           meansMetres=[report[k]["statistics"]["mean"] for k in
                                        ("candidate_to_reference", "reference_to_candidate")])
        assert arrays == first and digest(model) == first_hash
        assert report["artifacts"]["distances"]["sha256"] == profile["archiveSHA256"]
        profile["cases"][encoding] = dict(inputSHA256=digest(path), inputIdentity=ident)
    # All three metric outputs are byte-identical. Reopen one per profile.
    reopened = folder / "metric"
    assert check_distances(reopened, cli(reopened, model, ref, metric=True), mesh, expected) == first
    if wide and mesh:
        original = folder / "ascii.ply"
        exact = folder / "exact"
        assert check_distances(exact, cli(exact, original, ref, replay=pin), mesh, expected) == first
        controls["equivalentEncoding"] = cli(folder / "other", path, ref, replay=pin,
                                             error="geometry_replay_input_mismatch")
        try:
            scale.inspect_model_scale_input(path, expected_identity=profile["cases"]["ascii"]["inputIdentity"])
        except scale.ModelScaleVersionError as exc:
            assert exc.code == "model_scale_input_identity_mismatch"
            controls["differentFileIdentity"] = exc.code
        else:
            raise AssertionError("Model identity should remain bound to the input")
        controls["wrongKind"] = cli(folder / "declared", path, ref, kind="points",
                                    error="geometry_declared_input_kind_mismatch")
        quad = folder / "quad.ply"
        write_candidate(quad, "ascii", wide, [(0, 1, 3, 2)])
        controls["ordinaryQuad"] = cli(folder / "nontriangle", quad, ref, error="geometry_triangle_mesh_required")
    return profile, controls


def main():
    evidence = {"profiles": [], "expectedOffsetMetres": HEIGHT_M}
    for wide in (False, True):
        for mesh in (False, True):
            with tempfile.TemporaryDirectory() as temp:
                profile, checks = group(Path(temp).resolve(), wide, mesh)
                evidence["profiles"].append(profile)
                if checks:
                    evidence["refusals"] = checks
    for name in ("inputSHA256", "inputIdentity"):
        assert len({r[name] for p in evidence["profiles"] for r in p["cases"].values()}) == 12
    assert len(evidence["refusals"]) == 4
    print(json.dumps(evidence, indent=2, sort_keys=True))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    main()
