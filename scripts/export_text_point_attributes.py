"""Exchange raw XYZ/CSV layer measurements from a portable GSW project or native history snapshot.

Read only the named layer in source coordinates. See docs/TEXT_POINT_IMPORT.md.
仅导出指定文本图层的源坐标与原始属性。操作说明见 docs/TEXT_POINT_IMPORT.md。
指定したテキストレイヤーの元座標と属性のみを出力します。docs/TEXT_POINT_IMPORT.md 参照。
"""
import argparse
import hashlib
import json
import math
import os
from datetime import datetime
from pathlib import Path
import re
import struct
import sys
import tempfile
import uuid
import zipfile


MESSAGES = {
    "legacy": ("Linked JSON has no working PLY digest. Verify originals, then Save Project As a new .gsw. / "
               "旧清单缺少工作 PLY 摘要。核对原件后，请将工程另存为新的 .gsw。 / "
               "旧形式には作業用 PLY のハッシュがありません。原本を確認し、新しい .gsw に別名保存してください。"),
    "snapshot": ("Use an original snapshot with PLY hashes, or verify originals and save a new .gsw. / "
                 "请选含 PLY 摘要的原始快照，或核对原件后另存新 .gsw。 / "
                 "PLY ハッシュ付きのスナップショットを選ぶか、原本を確認し新しい .gsw に別名保存してください。"),
    "selection": ("Use --working-ply only with an explicit snapshot and layer. / "
                  "导出指定快照的图层时才需提供 --working-ply。 / "
                  "指定したスナップショットのレイヤー出力時のみ --working-ply が必要です。"),
    "identity": "PLY differs from the snapshot. / PLY 与快照不一致。 / PLY がスナップショットと一致しません。",
    "mask": "Check --point-edits against point_edit_key. / 请按 point_edit_key 核对 --point-edits。 / point_edit_key と --point-edits を確認してください。",
    "changed": "Input changed during export. / 导出期间输入已变化。 / 出力中に入力が変更されました。",
    "project": "Check the saved portable .gsw file. / 请核对单文件工程。 / 単一ファイルのプロジェクトを確認してください。",
    "revision": ("Check the saved project version and copy its layer reference again. / "
                 "请核对已保存的工程版本，重新复制图层标识。 / "
                 "保存済みのプロジェクトの版を確認し、レイヤー識別子をコピーし直してください。"),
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
    return checked_mask(package.read(item), key, n)


def checked_mask(data, key, n):
    size = 48 + (n + 7) // 8
    require(len(data) == size and data[:16] == struct.pack("<8sQ", b"GSWEDIT1", n)
            and hashlib.sha256(data).hexdigest() == key and any(data[48:])
            and (n % 8 == 0 or data[-1] >> (n % 8) == 0), "edit")
    return data[48:], data[16:48]


def layout(stream, size, m, digest):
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
    require(line() == b"end_header\n" and size == stream.tell() + n * record.size, "ply")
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
    return stream_rows(package.open(entry), entry.file_size, layer, m, mask, expected, out, poll)


def stream_rows(source, size, layer, m, mask, expected, out, poll, mismatch="edit"):
    n = m["pointCount"]
    digest = hashlib.sha256()
    maximum = m["rgbMaximum"] if m["hasRgb"] else None
    colors = readings = kept = valid_colors = valid_readings = 0
    lo, hi = math.inf, -math.inf
    with source as stream:
        record, unit, columns = layout(stream, size, m, digest)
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
    require(expected is None or digest.digest() == expected, mismatch)
    # The saved statistics describe all PLY rows, before the deletion mask.
    require(colors == m["validColorCount"] and readings == m["validIntensityCount"]
            and m.get("intensityRange") == ([lo, hi] if readings else None), "mapping")
    require(kept, "empty")
    return {"layer_id": layer["id"], "source_ply_sha256": digest.hexdigest(),
            "recorded_text_sha256": m["sourceSha256"], "unit": unit,
            "rgb_maximum": maximum, "source_points": n, "exported_points": kept,
            "valid_colors": valid_colors if maximum is not None else None,
            "valid_intensities": valid_readings if m["hasIntensity"] else None}


def snapshot(path):
    """Validate the native envelope and identity table. Stored paths stay inert strings."""
    require(not path.is_symlink() and 0 < path.stat().st_size <= 16 << 20, "snapshot")
    with path.open("rb") as f:
        payload = f.read((16 << 20) + 1)
    require(len(payload) <= 16 << 20, "snapshot")
    try:
        item = json.loads(payload.decode("utf-8"), object_pairs_hook=unique)
        doc = item["project"]
        stamp = item["createdUtc"]
        datetime.strptime(stamp, "%Y-%m-%dT%H:%M:%S.%fZ")
        require(type(item["schemaVersion"]) is int and item["schemaVersion"] == 1
                and uuid.UUID(item["snapshotId"]).int
                and type(doc["schemaVersion"]) is int and doc["schemaVersion"] == 1
                and doc["application"] == "Gaussian Scene Workbench"
                and isinstance(doc["rootPath"], str) and doc["rootPath"]
                and "pendingDataRoot" not in doc, "snapshot")
        objects = doc["sceneCollection"]["objects"]
        identity = doc["snapshotPlyIdentity"]
        assets = identity["assets"]
        require(type(identity["version"]) is int and identity["version"] == 1
                and isinstance(assets, list) and assets and isinstance(objects, list), "snapshot")
        # RecoveryStore::snapshotPly pairs assets in PLY order and retains each scene index.
        refs = [(index, obj) for index, obj in enumerate(objects) if obj["path"].lower().endswith(".ply")]
        require(len(refs) == len(assets) and len({obj["id"] for obj in objects}) == len(objects)
                and not doc.get("scenePath", "").startswith("unavailable-history/")
                and not any(obj["path"].startswith("unavailable-history/") for obj in objects), "snapshot")
        by_id = {}
        for (index, obj), record in zip(refs, assets):
            require(set(record) == {"index", "layerId", "bytes", "sha256"}
                    and type(record["index"]) is int and record["index"] == index
                    and isinstance(obj["id"], str) and obj["id"] and obj["id"] == record["layerId"]
                    and type(record["bytes"]) is int and record["bytes"] > 0
                    and sha_string(record["sha256"]), "snapshot")
            by_id[obj["id"]] = (obj, record)
        version = doc.get("packageFormat")
        require(("packageFormat" not in doc and "packageRevision" not in doc) or
                (version in ("gsw.portable_project/1", "gsw.portable_project/2")
                 and uuid.UUID(doc["packageRevision"]).int), "snapshot")
        require((version == "gsw.portable_project/2") == any("pointEditKey" in o for o in objects)
                and all(sha_string(o["pointEditKey"]) for o in objects if "pointEditKey" in o), "snapshot")
    except (KeyError, TypeError, ValueError, AttributeError, Refused) as exc:
        raise Refused("snapshot") from exc
    return by_id, {"source_scope": "saved_snapshot", "snapshot_id": item["snapshotId"],
                   "snapshot_created_utc": stamp, "snapshot_sha256": hashlib.sha256(payload).hexdigest()}


def snapshot_export(path, layer_id, output, working_ply, point_edits, poll, inputs):
    layers, receipt = snapshot(path)
    if output is None:
        require(working_ply is None and point_edits is None, "selection")
        receipt["text_layer_candidates"] = [
            {"layer_id": key, "name": obj["textCloud"].get("name"), "points": obj["vertexCount"],
             "source_ply_sha256": record["sha256"], "point_edit_key": obj.get("pointEditKey")}
            for key, (obj, record) in layers.items()
            if obj.get("textCloud", {}).get("schema") == "gsw.text_points/1"
            and "columnsZeroBased" in obj["textCloud"]]
        return receipt

    require(layer_id in layers, "layer")
    layer, identity = layers[layer_id]
    m = mapping(layer)
    require(working_ply is not None and working_ply.suffix.lower() == ".ply"
            and not working_ply.is_symlink() and working_ply.is_file(), "selection")
    inputs[working_ply] = working_ply.stat()
    require(inputs[working_ply].st_size == identity["bytes"], "identity")
    key = layer.get("pointEditKey")
    require((point_edits is not None) == (key is not None), "mask")
    mask = b""
    if key is not None:
        require(not point_edits.is_symlink() and point_edits.is_file(), "mask")
        inputs[point_edits] = point_edits.stat()
        n = m["pointCount"]
        size = 48 + (n + 7) // 8
        require(n <= (16 << 20) * 8 and inputs[point_edits].st_size == size, "edit")
        with point_edits.open("rb") as f:
            mask, bound = checked_mask(f.read(size + 1), key, n)
        require(bound.hex() == identity["sha256"], "edit")

    def write(staged):
        poll()
        result = stream_rows(working_ply.open("rb"), identity["bytes"], layer, m, mask,
                             bytes.fromhex(identity["sha256"]), staged, poll, "identity")
        return {**receipt, "point_edit_key": key, **result}

    return publish(output, write, poll, inputs, "changed")


def publish(output, write, poll, inputs, changed_error="project"):
    # Publish a completely closed file without ever replacing an existing name.
    with tempfile.TemporaryDirectory(dir=output.parent, prefix=".gsw-attrs-") as staging:
        temp = Path(staging) / "rows.part"
        with temp.open("x", encoding="ascii", newline="") as staged:
            result = write(staged)
        for path, before in inputs.items():
            after = path.stat()
            require(os.path.samestat(before, after) and before.st_size == after.st_size
                    and before.st_mtime_ns == after.st_mtime_ns, changed_error)
        poll()
        if os.name == "nt":
            os.rename(temp, output)  # Windows refuses an existing destination.
        else:
            os.link(temp, output)
    return result


def export(project_path, layer_id, output, cancel_file=None, working_ply=None, point_edits=None,
           *, saved_layer=None):
    def poll():
        if cancel_file is not None and os.path.lexists(cancel_file):
            raise Refused("cancelled")

    require(project_path.is_file(), "project")
    if output is not None:
        require(output.suffix.lower() == ".csv" and output.parent.is_dir()
                and not os.path.lexists(output)
                and (cancel_file is None or cancel_file.resolve() != output.resolve()), "output")
    poll()
    inputs = {project_path: project_path.stat()}
    if project_path.name.lower().endswith(".snapshot.json"):
        require(saved_layer is None, "revision")
        return snapshot_export(project_path, layer_id, output, working_ply, point_edits, poll, inputs)
    require(project_path.suffix.lower() not in (".json", ".gswjson"), "legacy")
    require(project_path.suffix.lower() == ".gsw", "project")
    with project_path.open("rb") as source:
        require(not source.read(4096).removeprefix(b"\xef\xbb\xbf").lstrip().startswith(b"{"), "legacy")
    require(working_ply is None and point_edits is None, "selection")
    # Native packages store UTF-8 names. Python 3.11+ also handles archives without the UTF-8 bit.
    options = {"metadata_encoding": "utf-8"} if sys.version_info >= (3, 11) else {}
    with zipfile.ZipFile(project_path, **options) as package:
        doc, layers = project(package)
        if saved_layer is not None:
            # A Save As or a new save can keep the layer ID but change its saved deletion mask.
            revision, _, selected_id = saved_layer.partition(".")
            require(output is not None and layer_id is None and revision == doc["packageRevision"]
                    and re.fullmatch(r"[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}", selected_id)
                    and uuid.UUID(selected_id).int, "revision")
            layer_id = selected_id
        if output is None:
            return {"text_layer_candidates": [
                {"layer_id": obj["id"], "name": obj["textCloud"].get("name"), "points": obj["vertexCount"]}
                for obj in layers if obj.get("textCloud", {}).get("schema") == "gsw.text_points/1"
                and "columnsZeroBased" in obj["textCloud"]]}
        selected = [obj for obj in layers if obj.get("id") == layer_id]
        require(layer_id and len(selected) == 1, "layer")
        result = publish(output, lambda staged: write_rows(package, doc, selected[0], staged, poll), poll, inputs)
        if saved_layer is not None:
            result["package_revision"] = doc["packageRevision"]
        return result


def main():
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("project", type=Path, metavar="FILE.gsw|FILE.snapshot.json")
    parser.add_argument("--working-ply", type=Path, help="Snapshot PLY / 快照工作 PLY / スナップショットの PLY")
    parser.add_argument("--point-edits", type=Path, help="Saved deletion record / 删点记录 / 削除記録")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--list", action="store_true", help="Layer IDs / 图层 ID / レイヤー ID")
    mode.add_argument("--layer-id", metavar="ID", help="Exact ID / 精确 ID / 完全一致の ID")
    mode.add_argument("--saved-layer", metavar="KEY",
                      help="Saved .gsw revision and layer / 已保存的工程版本与图层 / 保存済みの版とレイヤー")
    parser.add_argument("--output", type=Path, metavar="NEW.csv", help="New CSV / 新 CSV / 新規 CSV")
    parser.add_argument("--cancel-file", type=Path, help="Stop if present / 存在时取消 / 存在時に中止")
    args = parser.parse_args()
    if args.list != (args.output is None):
        parser.error("--list | (--layer-id ID | --saved-layer KEY) --output NEW.csv")
    try:
        result = export(args.project, args.layer_id, args.output, args.cancel_file, args.working_ply,
                        args.point_edits, saved_layer=args.saved_layer)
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
