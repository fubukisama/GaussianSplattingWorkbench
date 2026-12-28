"""Run in each isolated plyfile environment. Synthetic, same-byte PLY and CLI controls."""
import hashlib
from importlib import metadata
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def sha(data):
    return hashlib.sha256(data).hexdigest()


def cloud(layout):
    order = ">" if layout in ("big", "2dgs") else "<"
    fmt = "ascii" if layout == "ascii" else "binary_" + ("big" if order == ">" else "little") + "_endian"
    body = ["ply", "format " + fmt + " 1.0", "comment generated", "element vertex 3",
            "property double x", "property double y", "property double z", "property uint tag"]
    gs = layout in ("2dgs", "3dgs")
    if gs:
        attrs = ["opacity", "f_dc_0", "f_dc_1", "f_dc_2"] + [f"scale_{i}" for i in range(int(layout[0]))]
        attrs += ["rot_0", "rot_1", "rot_2", "rot_3"]
        body.extend("property float " + field for field in attrs)
    if layout == "lists":
        body.append("property list uchar short samples")
    if layout == "mesh":
        body.extend(["element face 1", "property list uchar int vertex_indices", "property uchar class_id"])
    payload = bytearray(("\n".join(body) + "\nend_header\n").encode("ascii"))
    for i in range(3):
        row = [4500000.125 + i / 1024., -2. + i, 3. + i * i, 4000000000 + i]
        if layout == "ascii":
            payload.extend((" ".join(map(str, row)) + "\n").encode("ascii"))
            continue
        payload.extend(struct.pack(order + "dddI", *row))
        if gs:
            payload.extend(struct.pack(order + "f" * len(attrs), .5, .25, -.125, .75,
                                       *([-2.] * int(layout[0])), 1., 0., 0., 0.))
        if layout == "lists":
            payload.extend(struct.pack(order + "B" + "h" * (i + 1), i + 1, *range(i + 1)))
    if layout == "mesh":
        payload.extend(struct.pack(order + "BiiiB", 3, 0, 1, 2, 42))
    return bytes(payload)


def fixture(folder, layout):
    data = cloud(layout)
    model = folder / "原件 sample.ply"
    model.write_bytes(data[:-1] if layout in ("short", "changed") else data)
    identity = [[1., 0., 0.], [0., 1., 0.], [0., 0., 1.]]
    contract = dict(schema="gsw.training_camera_contract/1", backend="2dgs" if layout == "2dgs" else "3dgs",
        input_data_identity=sha(b"generated control"), pose_policy="locked",
        scale=dict(status="source_declared", source_unit="cm", meters_per_unit=.01, canonical_unit="m",
                   evidence=[dict(kind="source_declaration")]),
        transforms=dict(source_to_canonical=dict(s=.01, R=identity, t=[0., 0., 0.], applied=True),
                        canonical_to_training=dict(s=2., R=identity, t=[.25, -.5, 1.], applied=True)),
        views=[dict(view_id="one", split="train", width=16, height=12,
                    K=[[12., 0., 8.], [0., 12., 6.], [0., 0., 1.]], training_c2w_opencv=[
                        [1., 0., 0., 0.], [0., 1., 0., 0.], [0., 0., 1., 0.], [0., 0., 0., 1.]])],
        ply_sha256=sha(data if layout == "changed" else model.read_bytes()))
    model.with_suffix(".camera-scale.json").write_text(json.dumps(contract), encoding="utf-8")
    return model


def snapshot(folder):
    return {p.name: sha(p.read_bytes()) if p.is_file() else "directory" for p in sorted(folder.iterdir())}


def exercise(layout, repo):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        model = fixture(root, layout)
        folder = root / "out"
        folder.mkdir()
        target = folder / "metric.ply"
        cancel = root / "cancel.request"
        occupied = target.with_suffix(".cameras.json")
        if layout == "cancel":
            cancel.write_bytes(b"cancel\n")
        if layout == "occupied":
            occupied.write_bytes(b"previous file")
        before, existing = snapshot(root), snapshot(folder)
        kind = "gaussian" if layout in ("2dgs", "3dgs") else "mesh" if layout == "mesh" else "point_cloud"
        args = [sys.executable, "-B", "-m", "native.backend.camera_scale_export", "--input", str(model),
                "--output", str(target), "--coordinates", "metric", "--representation", kind,
                "--cancel-file", str(cancel), "--progress-json", "--unit", "m"]
        run = subprocess.run(args, cwd=repo, capture_output=True, timeout=30)
        lines = run.stdout.splitlines()
        result = json.loads(lines[-1]) if lines else {}
        assert before == snapshot(root)
        if run.returncode == 0:
            files = snapshot(folder)
            assert set(files) == {"metric.ply", "metric.cameras.json", "metric.camera-scale.json"}
            assert result == json.loads(target.with_suffix(".camera-scale.json").read_bytes())
            assert result["success"] and result["vertex_count"] == 3 and result["output_unit"] == "m"
            assert result["output_sha256"] == files["metric.ply"]
            assert result["camera_reference"]["sha256"] == files["metric.cameras.json"]
            raw = target.read_bytes().split(b"end_header\n", 1)[1]
            assert struct.unpack_from("<dddI", raw) == (2250000 - .0625, -.75, 1., 4000000000)
            if layout == "mesh":
                assert result["face_count"] == 1 and raw[-1] == 42
            return dict(exit=0, output=files, stdout=sha(run.stdout))
        assert snapshot(folder) == existing
        return dict(exit=run.returncode, code=result.get("code"), traceback=b"Traceback" in run.stderr,
                    kept=len(existing))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("pass a source root")
    cases = ("little", "big", "2dgs", "3dgs", "ascii", "lists", "mesh", "cancel", "occupied", "changed", "short")
    values = {layout: exercise(layout, Path(sys.argv[1]).resolve()) for layout in cases}
    try:
        version = metadata.version("plyfile")
    except metadata.PackageNotFoundError:
        version = "no-distribution"
    print(json.dumps(dict(plyfile=version, cases=values), sort_keys=True, indent=2))
