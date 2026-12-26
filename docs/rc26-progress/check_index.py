"""Verify the fixed RC26 handoff against its unchanged RC25 predecessor offline."""
import hashlib
import json
from pathlib import Path
import sys

HERE = Path(__file__).parent
PREVIOUS = HERE.parent / "rc25-progress" / "index.json"
CURRENT = HERE / "index.json"
PRIOR_SHA256 = "6f28794d97dd044cb5d0877441d0a6af0188dec3386f79ee0720f69198828a3b"
INDEX_SHA256 = "a079a690cef4dc6caf2dad536c2573156f4752a73c2df3343b2d895641200999"
TARGET = "a31f9bbcc05b48abb639d8768d6861ca0ab2be2f"
TREE = "f174a35d047768472ec3904de62644315e132967"
IDS = "RC26 RC25 helpers scans picking windows25 spacing manifest measurement bim windows26".split()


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


def validate(prior, data):
    require(digest(prior) == PRIOR_SHA256 == data["previousIndex"]["normalizedSha256"], "previous_index")
    require(data["schema"] == "gsw.public-progress/2" and data["target"] == TARGET
            and data["targetTree"] == TREE, "identity")
    require(all(data[k] == "unverified" for k in ("windows", "physicalGPU", "release", "installation")),
            "unsupported_claim")
    entries = data["entries"]
    require([e["id"] for e in entries] == IDS, "subject_list")
    by_id = {e["id"]: e for e in entries}
    commits = [e["commit"] for e in entries]
    require(len(set(commits)) == len(entries), "duplicate_commit")
    require(commits[0] == TARGET and entries[0]["tree"] == TREE and commits[1] == prior["target"],
            "baseline")
    require(entries[0]["parents"] == commits[1:5], "four_parents")
    require(by_id["windows26"]["parents"] == [by_id["windows25"]["commit"]]
            and by_id["windows26"]["branch"] == by_id["windows25"]["branch"], "tool_history")
    tips = [e for e in entries if e["id"] != "windows25"]
    require(len(set(e["branch"] for e in tips)) == len(tips), "duplicate_tip")

    # Reuse old edges, never the old inclusion flag.
    nodes = {r["commit"]: r for r in prior["nodes"]}
    for e in entries:
        old = nodes.get(e["commit"])
        if old:
            require(all(old[k] == e[k] for k in ("tree", "parents", "branch")), "old_record")
        nodes[e["commit"]] = e
    visiting, cache = set(), {}

    def ancestors(key):
        if key in cache:
            return cache[key]
        require(key in nodes and key not in visiting, "graph")
        visiting.add(key)
        found = {key}
        if key != prior["anchor"]:
            for parent in nodes[key]["parents"]:
                found.update(ancestors(parent))
        visiting.remove(key)
        cache[key] = found
        return found

    target = ancestors(TARGET)
    for i, e in enumerate(entries):
        key = e["commit"]
        source = ancestors(key)
        require(e["inRC26"] is (key in target) and (key in target) == (i < 5), "membership")
        common = source & target
        best = [k for k in common if common <= ancestors(k)]
        require(len(best) == 1, "merge_base")
        status = "identical" if key == TARGET else "ahead" if key in target else "diverged"
        expected = dict(mergeBase=best[0], ahead=len(target - source), behind=len(source - target),
                        status=status)
        require(e["comparison"] == expected, "comparison")
    require(len(nodes) == 32 and len(target) == 25, "closure")
    require(digest(data) == INDEX_SHA256, "snapshot_digest")
    return dict(status="consistent", target=TARGET, tree=TREE, nodes=len(nodes), included=len(target),
                tools=5, openLinuxIssues=data["linuxHandoff"]["openIssues"],
                windows="unverified", physicalGPU="unverified", authorizesUpdate=False)


def main():
    try:
        require(len(sys.argv) == 1, "no_arguments")
        result = validate(read(PREVIOUS), read(CURRENT))
    except (ValueError, LookupError, TypeError, OSError, RecursionError, OverflowError):
        print(json.dumps(dict(status="invalid", authorizesUpdate=False)))
        return 1
    print(json.dumps(result, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
