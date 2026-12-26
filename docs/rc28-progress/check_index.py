"""Check the public RC28 handoff offline, without running the application."""
import hashlib
import json
from pathlib import Path
import sys

HERE = Path(__file__).parent
CURRENT = HERE / "index.json"
PRIOR = HERE.parent / "rc26-final-progress" / "index.json"
PRODUCT = "aba4ad1540495ed7a01639a99a4bb69d1b725729"
TREE = "f8c3c37128699f84707cd5cddea4a23d908e151e"
INDEX_SHA256 = "2c6d75fab611eae1723048185bd4ef17048a1778efefb8cc87bae0b6bbb674bb"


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


def validate(data, prior):
    require(digest(prior) == "fd1ae38ac4dd5711f75489cf48794657520c908240b15361ca86aa280135d858", "prior")
    require(data["product"] == PRODUCT and data["schema"] == "gsw.public-progress/4", "product")
    require(all(data[k] == "not_run" for k in ("windows", "physicalGPU", "installation"))
            and data["authorizesUpdate"] is False, "unverified")
    linux = data["linux"]
    require(linux["originalPhoto"] == dict(passed=8, total=12, exitCode=2)
            and linux["testOnly"] == dict(commit="6a15ab7aca11ae83ab4b9a59acf1ed1b2387ca79", passed=12, total=12,
                                           registered=192, selected=5, prerequisites=2, fullRun=False)
            and linux["navigation"]["fixed"] is False, "scope")
    entries = data["entries"]
    rows = {e["id"]: e for e in entries}
    require(len(rows) == len(entries) == len({e["commit"] for e in entries}) == 15, "duplicate")
    require(rows["rc28"]["tree"] == TREE and rows["rc28"]["commit"] == PRODUCT, "tree")
    for key, parents in [("rc27", ["las", "snapshot"]), ("rc28", ["navigation", "legacy"]),
                         ("tests", ["rc28"]), ("openssl", ["snapshot"])]:
        require(rows[key]["parents"] == [rows[p]["commit"] for p in parents], "parents")
    root = rows["rc26"]["commit"]
    require(root == prior["entries"][0]["commit"], "baseline")
    nodes = {e["commit"]: e for e in entries + [data["extraParent"]]}
    visiting, cache = set(), {}

    def ancestors(key):
        if key in cache:
            return cache[key]
        require(key in nodes and key not in visiting, "graph")
        visiting.add(key)
        found = {key}
        if key != root:
            for parent in nodes[key]["parents"]:
                found.update(ancestors(parent))
        visiting.remove(key)
        cache[key] = found
        return found

    target = ancestors(PRODUCT)
    for row in entries:
        key = row["commit"]
        require(row["inRC28"] is (key in target), "membership")
        # The Windows plan diverged before RC26. Reuse its pinned RC26 comparison.
        if row["id"] == "windows":
            old = next(r for r in prior["entries"] if r["id"] == "windowsPlan")
            require(all(row[k] == old[k] for k in ("commit", "tree", "parents")), "plan")
            comparison = dict(old["comparisons"]["desktop"])
            comparison["ahead"] += len(target) - 1
        else:
            source = ancestors(key)
            common = source & target
            bases = [n for n in common if common <= ancestors(n)]
            require(len(bases) == 1, "base")
            a, b = len(target - source), len(source - target)
            status = "diverged" if a and b else "ahead" if a else "behind" if b else "identical"
            comparison = dict(mergeBase=bases[0], ahead=a, behind=b, status=status)
        require(row["comparison"] == comparison, "comparison")
    require(digest(data) == INDEX_SHA256, "digest")
    return dict(status="consistent", product=PRODUCT, comparisons=len(rows), inRC28=len(target),
                windows="not_run", physicalGPU="not_run", authorizesUpdate=False)


def main():
    try:
        require(len(sys.argv) == 1, "no_arguments")
        result = validate(read(CURRENT), read(PRIOR))
    except (ValueError, LookupError, TypeError, OSError, RecursionError, OverflowError):
        print(json.dumps(dict(status="invalid", authorizesUpdate=False)))
        return 1
    print(json.dumps(result, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
