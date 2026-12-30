"""Read-only comparison of one explicitly paired history snapshot and working PLY."""
import argparse
import hashlib
import json
from pathlib import Path
import re


RECEIPT = "gsw.snapshot_ply_receipt/1"
SCALE_SCHEMAS = ("gsw.training_camera_contract/1", "gsw.coordinate_export/1",
                 "gsw.model_scale_export/1")


def require(condition):
    if not condition:
        raise ValueError("invalid input or selection")


def read_json(path):
    require(path.is_file())
    raw = path.read_bytes()
    data = json.loads(raw.decode("utf-8-sig"))
    require(isinstance(data, dict))
    return data, hashlib.sha256(raw).hexdigest()


def select(snapshot, layer):
    project = snapshot["project"]
    for obj in (snapshot, project):
        require(isinstance(obj, dict) and type(obj["schemaVersion"]) is int
                and obj["schemaVersion"] == 1)
    for field in ("snapshotId", "createdUtc", "sourceProjectFilePath"):
        require(isinstance(snapshot[field], str) and snapshot[field].strip())
    collection = project.get("sceneCollection", {})
    require(isinstance(collection, dict))
    rows = collection.get("objects", [])
    require(isinstance(rows, list) and all(isinstance(r, dict) for r in rows))
    if not rows:
        require(layer is None)
        return "scenePath", project["scenePath"]
    matches = [i for i, row in enumerate(rows) if row.get("id") == layer]
    require(layer and len(matches) == 1)
    index = matches[0]
    return "objects/" + str(index), rows[index]["path"]


def valid_hash(value):
    return isinstance(value, str) and re.fullmatch("[0-9a-fA-F]{64}", value)


def compare(args):
    snapshot, snapshot_hash = read_json(args.snapshot)
    slot, stored = select(snapshot, args.layer)
    # Never open a path obtained from JSON. The caller pairs a specific backup copy.
    require(isinstance(stored, str) and stored.lower().endswith(".ply")
            and stored.replace("\\", "/").split("/")[-1] == args.ply.name)
    require(args.ply.is_file())
    if args.trusted_receipt:
        old, _ = read_json(args.trusted_receipt)
        require(old["schema"] == RECEIPT and valid_hash(old["snapshot_sha256"])
                and valid_hash(old["ply_sha256"]) and type(old["bytes"]) is int
                and old["bytes"] > 0 and isinstance(old["slot"], str))
        if old["snapshot_sha256"].lower() != snapshot_hash or old["slot"] != slot:
            return 1, {"status": "snapshot_or_layer_mismatch"}
    elif args.trusted_scale:
        require(args.trusted_scale.name == args.ply.stem + ".camera-scale.json")
        old, _ = read_json(args.trusted_scale)
        require(old["schema"] in SCALE_SCHEMAS and valid_hash(old["ply_sha256"]))
    elif not args.record:
        return 3, {"status": "unverified_no_baseline"}

    digest = hashlib.sha256()
    size = 0
    with args.ply.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
            size += len(chunk)
    if args.record:
        require(size > 0)
        return 0, {"schema": RECEIPT, "slot": slot, "snapshot_sha256": snapshot_hash,
                   "bytes": size, "ply_sha256": digest.hexdigest(), "status": "recorded_only"}
    if digest.hexdigest() != old["ply_sha256"].lower() or (
            args.trusted_receipt and old["bytes"] != size):
        return 1, {"status": "ply_mismatch"}
    if args.trusted_scale:
        return 3, {"status": "ply_matches_scale_snapshot_unverified"}
    return 0, {"status": "snapshot_and_selected_ply_match"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--snapshot", type=Path, required=True, help="RC26 .snapshot.json")
    parser.add_argument("--layer", help="exact object id, omit only for legacy scenePath")
    parser.add_argument("--ply", type=Path, required=True, help="explicit copy of the working PLY")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--record", action="store_true", help="emit a new receipt only")
    group.add_argument("--trusted-receipt", type=Path, help="independent receipt saved at backup")
    group.add_argument("--trusted-scale", type=Path, help="trusted old .camera-scale.json, PLY only")
    args = parser.parse_args()
    try:
        code, result = compare(args)
    except (OSError, KeyError, ValueError, TypeError, RecursionError):
        code, result = 2, {"status": "invalid_or_unreadable_input_or_selection"}
    print(json.dumps(result, sort_keys=True))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
