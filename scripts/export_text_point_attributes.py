"""Exchange raw XYZ/CSV layer measurements from a saved portable GSW project.

Read only the named layer in source coordinates. See docs/TEXT_POINT_IMPORT.md.
仅导出指定文本图层的源坐标与原始属性。操作说明见 docs/TEXT_POINT_IMPORT.md。
指定したテキストレイヤーの元座標と属性のみを出力します。docs/TEXT_POINT_IMPORT.md 参照。
"""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import struct
import sys
import tempfile
import uuid
import zipfile


MESSAGES = {
    "project": "Check the saved portable .gsw file. / 请核对单文件工程。 / 単一ファイルのプロジェクトを確認してください。",
    "layer": "Select one saved XYZ/CSV layer by ID. / 请用 ID 指定一个已保存的文本图层。 / 保存済みのテキストレイヤーを ID で指定してください。",
    "mapping": "Missing or conflicting raw property mapping. / 原始属性映射缺失或冲突。 / 元属性の割り当てが不明または矛盾しています。",
    "unit": "Explicit m, cm or mm required. / 须明确标注 m、cm 或 mm。 / m、cm、mm の明示が必要です。",
    "ply": "Working PLY and layer disagree. / 工作 PLY 与图层不一致。 / 作業用 PLY とレイヤーが一致しません。",
    "edit": "Cannot verify saved deletions. / 无法核实已保存的删点记录。 / 保存済みの削除記録を確認できません。",
    "empty": "No retained points. / 没有保留点。 / 残った点がありません。",
    "output": "Choose a new CSV in an existing folder. / 请在已有目录选择新 CSV。 / 既存フォルダーに新しい CSV 名を指定してください。",
    "cancelled": "Cancelled. / 已取消。 / キャンセルしました。",
    "io": "Check files and available storage. / 请检查文件及可用空间。 / ファイルと空き容量を確認してください。",
}


class Refused(Exception):
    pass


def require(ok, code):
    if not ok:
        raise Refused(code)


def unique(pairs):
    obj = dict(pairs)
    require(len(obj) == len(pairs), "project")
    return obj


def member(package, name, code, limit=None):
    matches = [i for i in package.infolist() if i.filename == name]
    require(len(matches) == 1, code)
    entry = matches[0]
    require(entry.compress_type == zipfile.ZIP_STORED and not entry.flag_bits & 1
            and entry.compress_size == entry.file_size > 0
            and (limit is None or entry.file_size <= limit), code)
    return entry


def project(package):
    # Read selected members in place. Never unpack or follow a path on the host.
    manifest = member(package, "project.json", "project", 16 << 20)
    doc = json.loads(package.read(manifest).decode("utf-8"), object_pairs_hook=unique)
    require(doc["packageFormat"] in ("gsw.portable_project/1", "gsw.portable_project/2")
            and doc.get("application") == "Gaussian Scene Workbench"
            and doc["rootPath"] == "." and doc["schemaVersion"] == 1
            and "pendingDataRoot" not in doc and uuid.UUID(doc["packageRevision"]).int, "project")
    layers = doc["sceneCollection"]["objects"]
    require(isinstance(layers, list) and all(isinstance(x, dict) for x in layers), "project")
    return doc, layers


def sha_string(s):
    return isinstance(s, str) and re.fullmatch("[a-f0-9]{64}", s) is not None


def mapping(layer):
    m = layer.get("textCloud")
    require(isinstance(m, dict) and m.get("schema") == "gsw.text_points/1"
            and not any(k in layer for k in ("lasCloud", "e57Station", "glbImport")), "layer")
    n, rgb, intensity = m.get("pointCount"), m.get("hasRgb"), m.get("hasIntensity")
    require(type(n) is int and n > 0 and type(layer.get("vertexCount")) is int and layer["vertexCount"] == n
            and type(rgb) is bool and type(intensity) is bool and (rgb or intensity)
            and sha_string(m.get("sourceSha256")), "mapping")
    cols = m.get("columnsZeroBased")
    require(isinstance(cols, list) and len(cols) == 7
            and all(type(c) is int and -1 <= c < 256 for c in cols)
            and [c >= 0 for c in cols] == [True] * 3 + [rgb] * 3 + [intensity], "mapping")
    used = [c for c in cols if c >= 0]
    for role, enabled in (("color", rgb), ("intensity", intensity)):
        k, v = role + "ValidityColumnZeroBased", role + "ValidValue"
        if k in m or v in m:
            require(enabled and type(m.get(k)) is int and 0 <= m[k] < 256
                    and type(m.get(v)) is int and m[v] == 1, "mapping")
            used.append(m[k])
    require(len(set(used)) == len(used), "mapping")
    if rgb:
        require(type(m.get("rgbMaximum")) in (int, float) and m["rgbMaximum"] in (1, 255, 65535), "mapping")
    for key in ("validIntensityCount", "validColorCount"):
        require(type(m.get(key)) is int and 0 <= m[key] <= n, "mapping")
    return m


def deletions(package, doc, layer, n):
    # Match ScenePointEdits.cpp. Validate the bound source digest after streaming the PLY.
    if "pointEditKey" not in layer:
        return b"", None
    key = layer["pointEditKey"]
    require(doc["packageFormat"] == "gsw.portable_project/2" and sha_string(key)
            and n <= (16 << 20) * 8, "edit")
    size = 48 + (n + 7) // 8
    item = member(package, f"data/.gsw/point-edits/{key}.bin", "edit", size)
    data = package.read(item)
    require(len(data) == size and data[:16] == struct.pack("<8sQ", b"GSWEDIT1", n)
            and hashlib.sha256(data).hexdigest() == key and any(data[48:])
            and (n % 8 == 0 or data[-1] >> (n % 8) == 0), "edit")
    return data[48:], data[16:48]


def layout(stream, entry, m, digest):
    # Accept only the exact scalar layout emitted by TextPointImport and TextPointRecord.
    def line():
        raw = stream.readline(128)
        digest.update(raw)
        return raw

    require(line() == b"ply\n" and line() == b"format binary_little_endian 1.0\n", "ply")
    match = re.fullmatch(rb"comment unit (mm|cm|m)\n", line())
    require(match, "unit")
    unit = match[1].decode("ascii")
    n = m["pointCount"]
    require(line() == f"element vertex {n}\n".encode("ascii"), "ply")
    fields = ["double x", "double y", "double z"]
    columns = [f"{axis}[{unit}]" for axis in "XYZ"]
    fmt = "<3d"
    if m["hasRgb"]:
        fields += ["uchar red", "uchar green", "uchar blue", "double text_red",
                   "double text_green", "double text_blue", "uchar text_color_valid"]
        fmt += "3B3dB"
        columns += [f"text_{c}[0..{int(m['rgbMaximum'])}]" for c in ("red", "green", "blue")]
        columns.append("text_color_valid")
    if m["hasIntensity"]:
        fields += ["double intensity", "uchar intensity_valid", "uchar gsw_point_intensity_code"]
        fmt += "dBB"
        columns += ["intensity", "intensity_valid"]
    columns.append("ply_index_0")
    for field in fields:
        require(line() == f"property {field}\n".encode("ascii"), "ply")
    record = struct.Struct(fmt)
    require(line() == b"end_header\n" and entry.file_size == stream.tell() + n * record.size, "ply")
    return record, unit, columns


def number(x):
    return "NA" if math.isnan(x) else repr(x).removesuffix(".0")


def write_rows(package, doc, layer, out, poll):
    m = mapping(layer)
    path = layer["path"]
    require(isinstance(path, str) and path.endswith(".ply") and "\\" not in path
            and not set(path.split("/")) & {"", ".", ".."}, "layer")
    entry = member(package, "data/" + path, "ply")
    n = m["pointCount"]
    mask, expected = deletions(package, doc, layer, n)
    digest = hashlib.sha256()
    maximum = m["rgbMaximum"] if m["hasRgb"] else None
    colors = readings = kept = valid_colors = valid_readings = 0
    lo, hi = math.inf, -math.inf
    with package.open(entry) as stream:
        record, unit, columns = layout(stream, entry, m, digest)
        out.write(",".join(columns) + "\n")
        for start in range(0, n, 4096):
            poll()
            size = min(4096, n - start) * record.size
            block = stream.read(size)
            require(len(block) == size, "ply")
            digest.update(block)
            for index, row in enumerate(record.iter_unpack(block), start):
                require(all(math.isfinite(x) for x in row[:3]), "ply")
                fields = [number(x) for x in row[:3]]
                if maximum is not None:
                    raw, valid = row[6:9], row[9]
                    require(valid in (0, 1), "ply")
                    for x in raw:
                        require((not valid and math.isnan(x)) or
                                (0 <= x <= maximum and (maximum == 1 or x.is_integer())), "ply")
                        fields.append(number(x))
                    if not valid and "colorValidityColumnZeroBased" not in m:
                        require(any(math.isnan(x) for x in raw), "mapping")
                    fields.append(str(valid))
                    colors += valid
                    # Cross-check the declared encoding in the forward direction only.
                    display = tuple(math.floor(x / maximum * 255 + 0.5) for x in raw) if valid else (160,) * 3
                    require(display == row[3:6], "ply")
                if m["hasIntensity"]:
                    x, present, code = row[-3:]
                    require(present in (0, 1) and bool(present) == bool(code)
                            and (math.isfinite(x) or (not present and math.isnan(x))), "ply")
                    if not present and "intensityValidityColumnZeroBased" not in m:
                        require(math.isnan(x), "mapping")
                    if present:
                        readings += 1
                        lo, hi = min(lo, x), max(hi, x)
                    fields.extend((number(x), str(present)))
                if mask and mask[index // 8] & (1 << (index % 8)):
                    continue
                kept += 1
                if maximum is not None:
                    valid_colors += valid
                if m["hasIntensity"]:
                    valid_readings += present
                out.write(",".join(fields) + f",{index}\n")
        require(not stream.read(1), "ply")
    require(expected is None or digest.digest() == expected, "edit")
    # The saved statistics describe all PLY rows, before the deletion mask.
    require(colors == m["validColorCount"] and readings == m["validIntensityCount"]
            and m.get("intensityRange") == ([lo, hi] if readings else None), "mapping")
    require(kept, "empty")
    return {"layer_id": layer["id"], "source_ply_sha256": digest.hexdigest(),
            "recorded_text_sha256": m["sourceSha256"], "unit": unit,
            "rgb_maximum": maximum, "source_points": n, "exported_points": kept,
            "valid_colors": valid_colors if maximum is not None else None,
            "valid_intensities": valid_readings if m["hasIntensity"] else None}


def export(project_path, layer_id, output, cancel_file=None):
    def poll():
        if cancel_file is not None and os.path.lexists(cancel_file):
            raise Refused("cancelled")

    require(project_path.suffix.lower() == ".gsw" and project_path.is_file(), "project")
    if output is not None:
        require(output.suffix.lower() == ".csv" and output.parent.is_dir()
                and not os.path.lexists(output)
                and (cancel_file is None or cancel_file.resolve() != output.resolve()), "output")
    poll()
    before = project_path.stat()
    # Native packages store UTF-8 names. Python 3.11+ also handles archives without the UTF-8 bit.
    options = {"metadata_encoding": "utf-8"} if sys.version_info >= (3, 11) else {}
    with zipfile.ZipFile(project_path, **options) as package:
        doc, layers = project(package)
        if output is None:
            return {"text_layer_candidates": [
                {"layer_id": obj["id"], "name": obj["textCloud"].get("name"), "points": obj["vertexCount"]}
                for obj in layers if obj.get("textCloud", {}).get("schema") == "gsw.text_points/1"
                and "columnsZeroBased" in obj["textCloud"]]}
        selected = [obj for obj in layers if obj.get("id") == layer_id]
        require(layer_id and len(selected) == 1, "layer")
        # Publish a completely closed file without ever replacing an existing name.
        with tempfile.TemporaryDirectory(dir=output.parent, prefix=".gsw-attrs-") as staging:
            temp = Path(staging) / "rows.part"
            with temp.open("x", encoding="ascii", newline="") as staged:
                result = write_rows(package, doc, selected[0], staged, poll)
            after = project_path.stat()
            require(os.path.samestat(before, after) and before.st_size == after.st_size
                    and before.st_mtime_ns == after.st_mtime_ns, "project")
            poll()
            if os.name == "nt":
                os.rename(temp, output)  # Windows refuses an existing destination.
            else:
                os.link(temp, output)
        return result


def main():
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("project", type=Path, metavar="FILE.gsw")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--list", action="store_true", help="Layer IDs / 图层 ID / レイヤー ID")
    mode.add_argument("--layer-id", metavar="ID", help="Exact ID / 精确 ID / 完全一致の ID")
    parser.add_argument("--output", type=Path, metavar="NEW.csv", help="New CSV / 新 CSV / 新規 CSV")
    parser.add_argument("--cancel-file", type=Path, help="Stop if present / 存在时取消 / 存在時に中止")
    args = parser.parse_args()
    if args.list != (args.output is None):
        parser.error("--list | --layer-id ID --output NEW.csv")
    try:
        result = export(args.project, args.layer_id, args.output, args.cancel_file)
    except Refused as exc:
        code = str(exc)
    except KeyboardInterrupt:
        code = "cancelled"
    except FileExistsError:
        code = "output"
    except OSError:
        code = "io"
    except (zipfile.BadZipFile, NotImplementedError, EOFError, KeyError, TypeError, ValueError,
            AttributeError, OverflowError, struct.error):
        code = "project"
    else:
        print(json.dumps(result, ensure_ascii=False))
        return 0
    message = json.dumps({"error": code, "message": MESSAGES[code]}, ensure_ascii=False)
    print(message, file=sys.stderr)
    return 130 if code == "cancelled" else 1


if __name__ == "__main__":
    sys.exit(main())
