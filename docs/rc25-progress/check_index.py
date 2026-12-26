"""Check the fixed public RC25 progress snapshot. No network or Git required."""
import hashlib
import json
from pathlib import Path
import re
import sys


HERE = Path(__file__).with_name("index.json")
ANCHOR = "4703c9b1aabfce691993e098d3571dece0e783f3"
TARGET = "c1ecc7314d89408c9c73b1357ef0ccd0718c380b"
TARGET_TREE = "00d24022ed532850249fed2dc6dbe0d5add1b24f"
# Pin the normalized snapshot, including trees, labels, evidence paths and scope.
FINGERPRINT = "6f28794d97dd044cb5d0877441d0a6af0188dec3386f79ee0720f69198828a3b"
IDS = ([f"RC{n}" for n in range(19, 26)] +
       ["review_helpers", "scan_cancel", "orbit_center", "windows_records", "ply_spacing", "view_manifest"])


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def unique(pairs):
    obj = dict(pairs)
    require(len(pairs) == len(obj), "duplicate_key")
    return obj


def oid(value):
    return isinstance(value, str) and re.fullmatch(r"[0-9a-f]{40}", value)


def validate(data):
    require(data["schema"] == "gsw.public-progress/1" and data["anchor"] == ANCHOR
            and data["target"] == TARGET, "snapshot")
    require(all(data[k] == "unverified" for k in ("windows", "physicalGPU", "release", "installation")),
            "unsupported_claim")
    rows = data["nodes"]
    nodes = {row["commit"]: row for row in rows}
    require(len(nodes) == len(rows) == 28, "duplicate_or_missing_node")
    refs = [row["branch"] for row in rows if row["branch"] is not None]
    require(len(set(refs)) == len(refs) == 22, "duplicate_or_missing_ref")
    require(nodes[TARGET]["tree"] == TARGET_TREE, "target_tree")
    require(data["previousIndex"]["parents"] == [ANCHOR], "old_index")
    for sha, row in nodes.items():
        parents = row["parents"]
        require(oid(sha) and oid(row["tree"]) and type(parents) is list and parents
                and all(oid(p) for p in parents) and len(set(parents)) == len(parents), "git_record")
        if sha == ANCHOR:
            require(len(parents) == 1 and parents[0] not in nodes, "boundary")
        else:
            require(all(p in nodes for p in parents), "missing_parent")

    # Include all merge parents. Only the parent before RC19 is outside this snapshot.
    cache = {}
    visiting = set()

    def ancestors(sha):
        if sha not in cache:
            require(sha not in visiting, "cycle")
            visiting.add(sha)
            found = {sha}
            if sha != ANCHOR:
                for parent in nodes[sha]["parents"]:
                    found.update(ancestors(parent))
            cache[sha] = found
            visiting.remove(sha)
        return cache[sha]

    target = ancestors(TARGET)
    for sha, row in nodes.items():
        require(ANCHOR in ancestors(sha), "unrooted")
        require(row["inRC25"] is (sha in target), "membership")

    subjects = data["subjects"]
    require([entry["id"] for entry in subjects] == IDS, "subject_list")
    commits = [entry["commit"] for entry in subjects]
    require(len(set(commits)) == len(IDS) and commits[0] == ANCHOR and commits[6] == TARGET, "subjects")
    require(set().union(*(ancestors(c) for c in commits)) == set(nodes), "unlisted_node")
    for i, entry in enumerate(subjects):
        sha = entry["commit"]
        kind = "cumulative" if i < 7 else "candidate" if i < 10 else "tool"
        require(entry["kind"] == kind and (sha in target) == (i < 7), "subject_role")
        if 0 < i < 7:
            require(nodes[sha]["parents"][0] == commits[i - 1], "first_parent")
        source = ancestors(sha)
        common = target & source
        # Each comparison in this snapshot has exactly one best common ancestor.
        best = [base for base in common if common <= ancestors(base)]
        require(len(best) == 1, "merge_base")
        comparison = entry["comparison"]
        require(type(comparison["ahead"]) is int and type(comparison["behind"]) is int
                and comparison == dict(mergeBase=best[0], ahead=len(target - source),
                                       behind=len(source - target),
                                       status="identical" if sha == TARGET else
                                       "ahead" if sha in target else "diverged"), "comparison")

    canonical = json.dumps(data, sort_keys=True, ensure_ascii=False, separators=(",", ":")).encode()
    require(hashlib.sha256(canonical).hexdigest() == FINGERPRINT, "snapshot_digest")
    return dict(status="consistent", target=TARGET, tree=TARGET_TREE, subjects=len(subjects),
                nodes=len(nodes), included=len(target), excluded=len(nodes) - len(target),
                windows="unverified", physicalGPU="unverified", authorizesUpdate=False)


def main():
    try:
        require(len(sys.argv) == 1 and not HERE.is_symlink(), "local_index_only")
        result = validate(json.loads(HERE.read_bytes().decode("utf-8-sig"), object_pairs_hook=unique))
    except (OSError, LookupError, ValueError, TypeError, RecursionError, OverflowError):
        print(json.dumps(dict(status="invalid", authorizesUpdate=False)))
        return 1
    print(json.dumps(result, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
