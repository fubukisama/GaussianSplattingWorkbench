"""Audit only explicitly mapped IFC GlobalId strings in local glTF 2.0 metadata."""
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import stat
import struct
import sys


LIMIT = 8 * 1024 * 1024
MISSING = object()


class Invalid(ValueError):
    pass


def require(condition, reason):
    if not condition:
        raise Invalid(reason)


def unique(pairs):
    obj = dict(pairs)
    require(len(obj) == len(pairs), "duplicate_key")
    return obj


def reject_constant(_):
    raise Invalid("invalid_json")


def parse(raw):
    require(0 < len(raw) <= LIMIT, "json_size")
    data = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=unique, parse_constant=reject_constant)
    require(isinstance(data, dict), "object_required")
    return data


def load(path, *, mapping=False):
    """Digest the supplied top-level file. Never follow glTF resource URIs."""
    path = Path(path)
    info = path.lstat()
    require(stat.S_ISREG(info.st_mode) and not getattr(info, "st_file_attributes", 0)
            & stat.FILE_ATTRIBUTE_REPARSE_POINT, "regular_file_required")
    suffix = path.suffix.lower()
    require(suffix in ((".json",) if mapping else (".glb", ".gltf")), "file_type")
    h = hashlib.sha256()
    with path.open("rb") as stream:
        def take(size):
            chunk = stream.read(size)
            require(len(chunk) == size, "truncated")
            h.update(chunk)
            return chunk

        if suffix == ".glb":
            magic, version, length = struct.unpack("<4sII", take(12))
            require(magic == b"glTF" and version == 2 and length == info.st_size, "glb_header")
            size, tag = struct.unpack("<I4s", take(8))
            require(tag == b"JSON" and size % 4 == 0 and 0 < size <= LIMIT, "glb_json")
            document = parse(take(size))
            if stream.tell() < length:
                size, tag = struct.unpack("<I4s", take(8))
                require(tag == b"BIN\0" and size % 4 == 0 and stream.tell() + size == length, "glb_chunks")
                while size:
                    size -= len(take(min(size, 65536)))
        else:
            require(info.st_size <= LIMIT, "json_size")
            document = parse(take(info.st_size))
        require(not stream.read(1), "size_changed")
    return document, h.hexdigest()


def global_id(value):
    # Lexical shape only. IFC uses 22 characters for 128 bits.
    return isinstance(value, str) and re.fullmatch(r"[0-3][0-9A-Za-z_$]{21}", value) is not None


def validate(mapping):
    require(set(mapping) == {"schema", "sourceSha256", "fields", "bindings"}
            and mapping["schema"] == "gsw.ifc_extras_map/1", "mapping_schema")
    require(isinstance(mapping["sourceSha256"], str)
            and re.fullmatch("[0-9a-f]{64}", mapping["sourceSha256"]), "source_digest")
    fields = mapping["fields"]
    require(isinstance(fields, dict) and fields and set(fields) <= {"node", "mesh"}, "fields")
    for keys in fields.values():
        require(isinstance(keys, list) and keys and all(isinstance(k, str) and k for k in keys), "field_path")
    rows = mapping["bindings"]
    require(isinstance(rows, list) and rows, "bindings")
    ids, places = set(), set()
    for item in rows:
        require(isinstance(item, dict) and set(item) == {"globalId", "owner", "index"}, "binding")
        value, kind, index = item["globalId"], item["owner"], item["index"]
        require(global_id(value), "global_id_format")
        require(isinstance(kind, str) and kind in fields and type(index) is int and index >= 0, "locator")
        require(value not in ids and (kind, index) not in places, "duplicate_binding")
        ids.add(value)
        places.add((kind, index))
    return ids


def metadata(doc, fields, wanted):
    require(isinstance(doc.get("asset"), dict) and doc["asset"].get("version") == "2.0", "gltf_version")
    groups = {"node": doc.get("nodes", []), "mesh": doc.get("meshes", [])}
    for objects in groups.values():
        require(isinstance(objects, list) and all(isinstance(o, dict) for o in objects), "owner_list")
    uses = Counter()
    for obj in groups["node"]:
        if "mesh" in obj:
            ref = obj["mesh"]
            require(type(ref) is int and 0 <= ref < len(groups["mesh"]), "mesh_reference")
            uses[ref] += 1

    locations, values = defaultdict(list), {}
    counts = {}
    for kind, keys in fields.items():
        stats = dict(total=len(groups[kind]), unnamed=0, missing=0, invalid=0, mapped=0, outsideMap=0)
        for index, obj in enumerate(groups[kind]):
            stats["unnamed"] += int(not obj.get("name"))
            value = obj.get("extras", MISSING)
            for key in keys:
                value = value.get(key, MISSING) if isinstance(value, dict) else MISSING
            values[kind, index] = value
            if value is MISSING:
                stats["missing"] += 1
            elif not global_id(value):
                stats["invalid"] += 1
            else:
                locations[value].append((kind, index))
                stats["mapped" if value in wanted else "outsideMap"] += 1
        counts[kind] = stats
    counts["duplicateIds"] = sum(len(places) > 1 for places in locations.values())

    def locate(value, expected=None):
        places = locations.get(value, [])
        if len(places) > 1:
            state = "duplicate"
        elif expected is not None and expected not in values:
            state = "missing_owner"
        elif expected is not None and values[expected] is MISSING:
            state = "missing_field"
        elif expected is not None and not global_id(values[expected]):
            state = "invalid_field"
        elif expected is not None and value != values[expected]:
            state = "mismatch"
        elif not places:
            state = "not_found"
        elif places[0][0] == "mesh" and uses[places[0][1]] != 1:
            state = "shared_mesh" if uses[places[0][1]] else "unused_mesh"
        else:
            state = "unique"
        return {"state": state, "locations": [{"owner": k, "index": i} for k, i in places]}

    return locate, counts


def audit(mapping_path, source_path, comparison_path=None):
    mapping, map_hash = load(mapping_path, mapping=True)
    wanted = validate(mapping)
    source, digest = load(source_path)
    require(digest == mapping["sourceSha256"], "source_mismatch")
    find, counts = metadata(source, mapping["fields"], wanted)
    result = dict(schema="gsw.ifc_extras_audit/1", mappingSha256=map_hash, sourceSha256=digest,
                  sourceCounts=counts, ifcCorrespondenceVerified=False, rows=[])
    if comparison_path is not None:
        other, output_hash = load(comparison_path)
        lookup, output_counts = metadata(other, mapping["fields"], wanted)
        result.update(comparisonSha256=output_hash, comparisonCounts=output_counts)
    review = False
    for i, item in enumerate(mapping["bindings"]):
        value = item["globalId"]
        original = find(value, (item["owner"], item["index"]))
        row = dict(binding=i, source=original)
        if comparison_path is not None:
            compared = lookup(value)
            row["comparison"] = compared
            review |= compared["state"] != "unique"
        review |= original["state"] != "unique"
        result["rows"].append(row)
    for stats in (counts, result.get("comparisonCounts", {})):
        review |= bool(stats.get("duplicateIds") or any(stats.get(k, {}).get("invalid") for k in ("node", "mesh")))
    result["status"] = "review" if review else "unique_in_selected_fields"
    return int(review), result


def main(args):
    try:
        require(len(args) in (2, 3), "usage: audit_bim_identity.py MAPPING.json SOURCE.glb|gltf [COMPARISON.glb|gltf]")
        code, result = audit(*args)
    except Invalid as error:
        code, result = 2, dict(status="invalid", reason=str(error))
    except (ValueError, OSError, OverflowError, RecursionError):
        code, result = 2, dict(status="invalid", reason="unreadable_or_bad_json")
    print(json.dumps(result, sort_keys=True))
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
