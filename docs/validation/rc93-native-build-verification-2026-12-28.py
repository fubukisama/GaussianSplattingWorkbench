"""RC93: exercise RC91's documented QtCore crop path on a new six-row fixture only.

Pass a trusted, locally built Workbench binary and a never-used output directory.
Leaves the source and results for inspection. Does not inspect existing projects.
"""
from hashlib import sha256
from pathlib import Path
import json
import subprocess
import sys


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: python smoke.py TRUSTED_WORKBENCH_BINARY NEW_DIRECTORY")
    exe = Path(sys.argv[1]).resolve(strict=True)
    require(exe.is_file(), "expected a trusted executable")
    exe_hash = digest(exe)
    root = Path(sys.argv[2]).absolute()
    root.mkdir()
    source = root / "合成 入力.ply"
    header = b"""ply
format ascii 1.0
comment unit=m
element vertex 6
property double x
property double y
property double z
property uchar red
property uchar green
property uchar blue
property uchar text_color_valid
property double intensity
property uchar intensity_valid
property uint row_id
end_header
"""
    rows = [
        b"-1 0 0 10 20 30 1 1 1 10\n",
        b"0 0 0 0 0 0 1 0 1 11\n",
        b"0.5 0.25 0.25 91 92 93 0 500 0 12\n",
        b"1 0.5 0.5 20 40 60 1 2.5 1 13\n",
        b"2 1 1 80 60 40 1 3 1 14\n",
        b"3 0 0 90 30 70 1 9 1 15\n",
    ]
    with source.open("xb") as out:
        out.write(header + b"".join(rows))
    src_hash = digest(source)
    codes = []

    def run(folder, expected):
        p = subprocess.run([str(exe), "--crop-point-cloud", str(source), str(folder),
                            "--bounds", "0,0,0,2,1,1", "--grid", "2,1,1"],
                           cwd=root, capture_output=True, timeout=45)
        codes.append(p.returncode)
        require(p.returncode == expected, f"unexpected exit {p.returncode}")
        msg = json.loads(p.stdout if expected == 0 else p.stderr)
        require(msg["ok"] is (expected == 0), "unexpected CLI status")
        require(digest(source) == src_hash, "fixture changed")
        if expected:
            require(msg["error"] and not msg["result"], "missing refusal")
            return None
        receipt = msg["result"]
        require(receipt == json.loads((folder / "crop.json").read_bytes()), "file vs CLI")
        require(receipt["schema"] == "gsw.source_cloud_crop/1" and
                receipt["sourceSha256"] == src_hash and receipt["sourceName"] == source.name,
                "source identity")
        require((receipt["sourcePoints"], receipt["keptPoints"], receipt["grid"]) ==
                (6, 4, [2, 1, 1]), "point counts")
        tiles = sorted(receipt["tiles"], key=lambda x: x["cell"])
        require([t["cell"] for t in tiles] == [0, 1], "tile order")
        files = {"crop.json": digest(folder / "crop.json")}
        for i, t in enumerate(tiles):
            require((t["count"], t["validColorCount"], t["validIntensityCount"]) ==
                    (2, 1 + i, 1 + i), "attribute validity")
            require(t["intensityRange"] == [[0, 0], [2.5, 3]][i], "intensity range")
            require(t["file"] == Path(t["file"]).name, "expected a local tile name")
            path = folder / t["file"]
            require(path.read_bytes() == header.replace(b"vertex 6", b"vertex 2") +
                    b"".join(rows[1 + 2*i:3 + 2*i]), "tile bytes, boundary or row IDs")
            files[t["file"]] = digest(path)
        return files

    dest = root / "分块 出力"
    first = run(dest, 0)
    run(dest, 2)
    require(first == {p.name: digest(p) for p in dest.iterdir()}, "old result changed")
    second = run(root / "另存 再試行", 0)
    require(second == first, "retry outputs changed")
    require(digest(exe) == exe_hash, "executable changed")
    print(json.dumps({"executable_sha256": exe_hash, "source_sha256": src_hash,
                      "result_sha256": first, "exit_codes": codes, "source_rows": 6,
                      "kept_rows": 4, "tile_rows": [2, 2], "same_on_retry": True},
                     sort_keys=True))


if __name__ == "__main__":
    main()
