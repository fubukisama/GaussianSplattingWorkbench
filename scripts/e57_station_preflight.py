# SPDX-License-Identifier: MIT
"""Read selected E57 1.0 header and station declarations without decoding point streams.
只读核对 E57 1.0 文件头和扫描站声明。未解码点流。
E57 1.0 のヘッダーとスキャンの宣言を確認します。点データは復号しません。
"""
import argparse
import json
import math
from pathlib import Path
import re
import struct
import sys
import xml.etree.ElementTree as ET


# libE57Format CheckedFile and ImageFileImpl. Addresses are physical, XML length is logical.
HEADER = struct.Struct("<8sIIQQQQ")
PAGE, DATA = 1024, 1020
MAX_XML = 4 * 1024 * 1024
MAX_COUNT = (1 << 63) - 1
NS = "{http://www.astm.org/COMMIT/E57/2010-e57-v1.0}"
CART = ("cartesianX", "cartesianY", "cartesianZ")
SPHERE = ("sphericalRange", "sphericalAzimuth", "sphericalElevation")
RGB = ("colorRed", "colorGreen", "colorBlue")
MASKS = ("cartesianInvalidState", "sphericalInvalidState", "isIntensityInvalid", "isColorInvalid")
LANGUAGES = ("zh_CN", "en_US", "ja_JP")


class Issue(Exception):
    def __init__(self, reason, **details):
        self.data = dict(reason=reason, **details)


def crc_entry(value):
    for _ in range(8):
        value = (value >> 1) ^ (0x82F63B78 if value & 1 else 0)
    return value


TABLE = tuple(map(crc_entry, range(256)))


def crc32c(data):
    value = 0xFFFFFFFF
    for byte in data:
        value = TABLE[(value ^ byte) & 255] ^ (value >> 8)
    return value ^ 0xFFFFFFFF


def checked_page(block, index):
    if len(block) != PAGE:
        raise Issue("short_page", page=index)
    if crc32c(block[:DATA]) != int.from_bytes(block[DATA:], "big"):
        raise Issue("page_crc32c", page=index)
    return block[:DATA]


def metadata(stream, report):
    size = stream.seek(0, 2)
    report["file_bytes"] = size
    if size < HEADER.size:
        raise Issue("short_header")
    stream.seek(0)
    head = stream.read(PAGE)
    signature, major, minor, length, offset, count, width = HEADER.unpack_from(head)
    if signature != b"ASTM-E57":
        raise Issue("signature")
    if (major, minor, width) != (1, 0, PAGE):
        raise Issue("unsupported_profile", version=[major, minor], page_bytes=width)
    if length != size or size % PAGE:
        raise Issue("physical_length", declared_bytes=length)
    first, start = divmod(offset, PAGE)
    total = size // PAGE
    if offset < HEADER.size or start >= DATA or count == 0 or count > (total - first) * DATA - start:
        raise Issue("xml_bounds")
    if count > MAX_XML:
        raise Issue("xml_size_limit", xml_bytes=count, limit=MAX_XML)
    last = first + (start + count - 1) // DATA
    header_page = checked_page(head, 0)
    xml = bytearray()
    for index in range(first, last + 1):
        if index:
            stream.seek(index * PAGE)
            block = checked_page(stream.read(PAGE), index)
        else:
            block = header_page
        pos = start if index == first else 0
        xml.extend(block[pos:pos + count - len(xml)])
    report.update(version=[major, minor], xml_physical_offset=offset, xml_logical_bytes=count,
                  xml_page_range=[first, last], pages=total, crc32c_pages_checked=last - first + 1 + int(first != 0))
    return xml


class Builder(ET.TreeBuilder):
    """Keep the metadata-only profile small. No document type is needed."""
    count = 0

    def doctype(self, *args):
        raise Issue("unsupported_xml")

    def start(self, name, attrs):
        self.count += 1
        if self.count > 100000:
            raise Issue("xml_node_limit")
        return super().start(name, attrs)


def child(parent, name, kind=None, optional=False):
    nodes = parent.findall(NS + name)
    if not nodes and optional:
        return None
    if len(nodes) != 1 or (kind and nodes[0].get("type") != kind):
        raise Issue("declaration", field=name)
    return nodes[0]


def unsigned(token, field):
    if not token or not re.fullmatch(r"[+]?[0-9]{1,19}", token) or int(token) > MAX_COUNT:
        raise Issue("integer", field=field)
    return int(token)


def real(token, field):
    if not re.fullmatch(r"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?", token):
        raise Issue("number", field=field)
    value = float(token)
    if not math.isfinite(value):
        raise Issue("number", field=field)
    return value


def pose_of(scan):
    # ScanFields.h treats rotation and translation as independently optional.
    pose = child(scan, "pose", "Structure", optional=True)
    result = dict(provided=pose is not None, rotation_wxyz=None, translation_xyz=None)
    if pose is None:
        return result
    for name, axes, key in (("rotation", "wxyz", "rotation_wxyz"), ("translation", "xyz", "translation_xyz")):
        node = child(pose, name, "Structure", optional=True)
        if node is None:
            continue
        values = []
        for axis in axes:
            component = child(node, axis, "Float")
            if len(component):
                raise Issue("declaration", field=name)
            # An existing empty Float represents zero. A missing component does not.
            values.append(real((component.text or "0").strip(), name))
        if name == "rotation" and abs(sum(v * v for v in values) - 1) > 1.e-5:
            raise Issue("quaternion_norm", field=name)
        result[key] = values
    return result


def fields_of(proto):
    fields = {}
    for name in CART + SPHERE + RGB + ("intensity",) + MASKS:
        node = child(proto, name, optional=True)
        if node is None:
            continue
        kind = node.get("type")
        if kind not in ("Float", "Integer", "ScaledInteger") or len(node):
            raise Issue("numeric_field", field=name)
        info = dict(type=kind)
        if kind == "Float":
            precision = node.get("precision", "double")
            if precision not in ("single", "double"):
                raise Issue("float_precision", field=name)
            info["precision"] = precision
        if kind == "ScaledInteger":
            # Only explicitly supplied storage parameters. No unit conversion.
            for attr in ("scale", "offset"):
                if attr in node.attrib:
                    info[attr] = real(node.get(attr), name)
        fields[name] = info
    return fields


def station(scan, index, report):
    if scan.tag != NS + "vectorChild" or scan.get("type") != "Structure":
        raise Issue("declaration", field="vectorChild")
    points = child(scan, "points", "CompressedVector")
    count = unsigned(points.get("recordCount"), "recordCount")
    if count == 0:
        raise Issue("empty_station")
    offset = unsigned(points.get("fileOffset"), "fileOffset")
    xml = report["xml_physical_offset"]
    # Compare logical positions so a page trailer cannot move an offset past the XML.
    distance = offset - xml - (offset // PAGE - xml // PAGE) * (PAGE - DATA)
    if (offset < HEADER.size or offset >= report["file_bytes"] or offset % PAGE >= DATA
            or 0 <= distance < report["xml_logical_bytes"]):
        raise Issue("points_offset")
    fields = fields_of(child(points, "prototype", "Structure"))
    # Mirror E57Import.cpp's field preference. This says nothing about valid samples.
    if all(k in fields for k in CART):
        mode = "cartesian"
    elif all(k in fields for k in SPHERE):
        mode = "spherical"
    else:
        raise Issue("incomplete_coordinates")
    return dict(station=index, declared_records=count, points_physical_offset=offset,
                coordinate_choice=mode, pose=pose_of(scan), fields=fields,
                rgb_declared=all(k in fields for k in RGB), intensity_declared="intensity" in fields,
                invalid_fields=[key for key in MASKS if key in fields], valid_points=None)


def declarations(xml, report):
    try:
        root = ET.fromstring(xml, parser=ET.XMLParser(target=Builder()))
    except (ET.ParseError, ValueError, LookupError):
        raise Issue("xml_parse") from None
    if root.tag != NS + "e57Root" or root.get("type") != "Structure":
        raise Issue("unsupported_xml")
    if child(root, "formatName", "String").text != "ASTM E57 3D Imaging Data File":
        raise Issue("format_name")
    version = [unsigned((child(root, k, "Integer").text or "0").strip(), k)
               for k in ("versionMajor", "versionMinor")]
    if version != report["version"]:
        raise Issue("xml_version")
    meta = child(root, "coordinateMetadata", "String", optional=True)
    scans = child(root, "data3D", "Vector")
    if not 1 <= len(scans) <= 4096:
        raise Issue("station_count", count=len(scans))
    stations, total = [], 0
    for index, scan in enumerate(scans, 1):
        try:
            item = station(scan, index, report)
            total += item["declared_records"]
            if total > MAX_COUNT:
                raise Issue("total_records")
        except Issue as error:
            error.data["station"] = index
            raise
        stations.append(item)
    state = "absent" if meta is None else ("present" if (meta.text or "").strip() else "empty")
    report.update(stations=stations, declared_stations=len(stations), declared_records=total,
                  coordinate_metadata=state)


def review(stream):
    report = dict(scope="header_and_station_declarations", point_stream_decoded=False,
                  complete_file_checked=False, pose_applied=False, unit="unknown", crs="unknown",
                  measurement_accuracy="unknown", importability="unknown")
    try:
        declarations(metadata(stream, report), report)
    except Issue as error:
        return dict(report, status="issue", issue=error.data)
    except (OSError, struct.error):
        return dict(report, status="issue", issue=dict(reason="read_error"))
    return dict(report, status="declarations_read")


def summary(report, language):
    index = LANGUAGES.index(language)

    def text(zh, en, ja):
        return (zh, en, ja)[index]

    lines = [text("仅核对头部和扫描站声明，未解码点流。", "Header and declarations only. Point streams not decoded.",
                  "ヘッダーとスキャンの宣言のみを確認。点データは未復号です。")]
    if "issue" in report:
        item = report["issue"]
        reason = item["reason"]
        if "page" in item:
            lines.append(text("物理页 ", "Physical page ", "物理ページ ") + str(item["page"]))
        if "station" in item:
            lines.append(text("扫描站 ", "Station ", "スキャン ") + str(item["station"]))
        if "field" in item:
            lines.append(item["field"])
        if reason in ("short_header", "physical_length", "short_page", "xml_bounds", "page_crc32c"):
            note = text("请核对文件大小、页校验和与传输记录。", "Check the file length, page checksums and transfer.",
                        "ファイル長、ページのチェックサム、転送履歴を確認してください。")
        elif reason in ("number", "quaternion_norm") and item.get("field") in ("rotation", "translation"):
            note = text("请核对原始位姿和四元数长度。", "Check the source pose and quaternion norm.",
                        "元の姿勢と四元数のノルムを確認してください。")
        elif reason.startswith("unsupported") or reason.endswith("_limit"):
            note = text("超出预检范围，请用原生读取器核对。", "Outside preflight scope. Check with a native reader.",
                        "確認範囲外です。ネイティブのリーダーで確認してください。")
        else:
            note = text("请核对输入文件和导出声明。", "Check the input file and export declarations.",
                        "入力ファイルとエクスポート時の宣言を確認してください。")
        lines.append(f"{reason} · {note}")
        return "\n".join(lines)
    lines.append(text("已核对页数 ", "Pages checked ", "確認済みページ数 ")
                 + f"{report['crc32c_pages_checked']}/{report['pages']} · CRC32C")
    lines.append(text("共 {declared_stations} 站，声明 {declared_records} 条记录。",
                      "{declared_stations} stations, {declared_records} declared records.",
                      "スキャン数 {declared_stations}、宣言レコード数 {declared_records}。").format(**report))
    for scan in report["stations"]:
        values = [text("站 ", "Station ", "スキャン ") + str(scan["station"]),
                  text("声明记录 ", "declared records ", "宣言レコード数 ") + str(scan["declared_records"]),
                  text("直角坐标", "Cartesian", "直交座標") if scan["coordinate_choice"] == "cartesian"
                  else text("球坐标", "Spherical", "球座標"),
                  text("有位姿节点", "pose node present", "姿勢ノードあり") if scan["pose"]["provided"]
                  else text("无位姿节点", "pose node absent", "姿勢ノードなし")]
        if scan["intensity_declared"]:
            values.append(text("强度", "intensity", "反射強度"))
        if scan["rgb_declared"]:
            values.append("RGB")
        lines.append(" · ".join(values + scan["invalid_fields"]))
    lines.append(text("有效点数、单位、坐标系和测量精度未知。", "Valid counts, units, CRS and survey accuracy unknown.",
                      "有効点数、単位、座標参照系、測定精度は不明です。"))
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file", type=Path, help="E57")
    parser.add_argument("--summary", choices=LANGUAGES,
                        help="Read a short text report / 查看文本摘要 / テキスト概要を表示")
    args = parser.parse_args(argv)
    try:
        if not args.file.is_file():
            raise OSError
        with args.file.open("rb", buffering=0) as stream:
            result = review(stream)
    except OSError:
        result = dict(status="issue", issue=dict(reason="read_error"))
    print(summary(result, args.summary) if args.summary else json.dumps(result, indent=2, allow_nan=False))
    return 2 if result["status"] == "issue" else 0


if __name__ == "__main__":
    # Redirected summaries, help and diagnostics are UTF-8. Leave terminals
    # and imported main() alone, as in compare_geometry_reports.py.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure") and not stream.isatty():
            stream.reconfigure(encoding="utf-8", errors=stream.errors)
    sys.exit(main())
