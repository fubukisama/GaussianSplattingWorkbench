"""Check the RC26 desktop, validation and optional CLI snapshot offline."""
import hashlib
import json
from pathlib import Path
import sys

HERE = Path(__file__).parent
OLDER = HERE.parent / "rc25-progress" / "index.json"
PRIOR = HERE.parent / "rc26-progress" / "index.json"
CURRENT = HERE / "index.json"
OLDER_SHA256 = "6f28794d97dd044cb5d0877441d0a6af0188dec3386f79ee0720f69198828a3b"
PRIOR_SHA256 = "a079a690cef4dc6caf2dad536c2573156f4752a73c2df3343b2d895641200999"
INDEX_SHA256 = "fd1ae38ac4dd5711f75489cf48794657520c908240b15361ca86aa280135d858"
IDS = "desktop validation photos diagnostic cli previousKit resource snapshot windowsReview windowsPlan".split()
TARGETS = ("desktop", "validation", "cli")


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def unique(pairs):
    obj = dict(pairs)
    require(len(pairs) == len(obj), "duplicate_key")
    return obj


def read(path):
    require(not path.is_symlink() and path.is_file(), "local_index")
    return json.loads(path.read_bytes().decode("utf-8-sig"), object_pairs_hook=unique)


def digest(obj):
    normalized = json.dumps(obj, sort_keys=True, ensure_ascii=False, separators=(",", ":"))
    return hashlib.sha256(normalized.encode()).hexdigest()


def validate(older, prior, data):
    require(digest(older) == OLDER_SHA256 and digest(prior) == PRIOR_SHA256, "previous_index")
    require(data["schema"] == "gsw.public-progress/3" and data["authorizesUpdate"] is False
            and all(data[k] == "unverified" for k in ("windows", "physicalGPU", "installation", "release")),
            "unsupported_claim")
    entries = data["entries"]
    require([r["id"] for r in entries] == IDS, "subjects")
    require(len({r["commit"] for r in entries}) == len(entries), "duplicate_commit")
    by_id = {r["id"]: r for r in entries}
    require(by_id["desktop"]["commit"] == prior["target"], "desktop")
    require(by_id["validation"]["parents"] == [by_id[k]["commit"] for k in ("desktop", "photos", "diagnostic")]
            and by_id["cli"]["parents"] == [by_id[k]["commit"] for k in ("previousKit", "resource", "snapshot")],
            "parents")
    require(by_id["previousKit"]["branch"] == by_id["cli"]["branch"] and
            all((r["refAtSnapshot"] == "historical") == (r["id"] == "previousKit") for r in entries),
            "historical")
    nodes = {}
    for r in older["nodes"] + prior["entries"]:
        nodes[r["commit"]] = r
    for r in data["additionalNodes"]:
        require(r["commit"] not in nodes, "duplicate_node")
        nodes[r["commit"]] = r
    for r in entries:
        require(all(nodes[r["commit"]][k] == r[k] for k in ("tree", "parents")), "identity")

    visiting, cache = set(), {}

    def ancestors(key):
        if key in cache:
            return cache[key]
        require(key in nodes and key not in visiting, "graph")
        visiting.add(key)
        found = {key}
        if key != older["anchor"]:
            for parent in nodes[key]["parents"]:
                found.update(ancestors(parent))
        visiting.remove(key)
        cache[key] = found
        return found

    for r in entries:
        source = ancestors(r["commit"])
        included = []
        for name in TARGETS:
            target = ancestors(by_id[name]["commit"])
            if r["commit"] in target:
                included.append(name)
            common = source & target
            bases = [c for c in common if common <= ancestors(c)]
            require(len(bases) == 1, "merge_base")
            ahead, behind = len(target - source), len(source - target)
            status = ("diverged" if ahead and behind else "ahead" if ahead
                      else "behind" if behind else "identical")
            require(r["comparisons"][name] == dict(mergeBase=bases[0], ahead=ahead, behind=behind,
                                                   status=status), "comparison")
        require(r["includedIn"] == included, "membership")
    require(set(cache) == set(nodes), "unreachable")
    require(digest(data) == INDEX_SHA256, "snapshot_digest")
    return dict(status="consistent", nodes=len(nodes), comparisons=len(entries) * len(TARGETS),
                targets={name: by_id[name]["commit"] for name in TARGETS},
                windows="unverified", physicalGPU="unverified", authorizesUpdate=False)


def main():
    try:
        require(len(sys.argv) == 1, "no_arguments")
        result = validate(read(OLDER), read(PRIOR), read(CURRENT))
    except (ValueError, LookupError, TypeError, OSError, RecursionError, OverflowError):
        print(json.dumps(dict(status="invalid", authorizesUpdate=False)))
        return 1
    print(json.dumps(result, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
