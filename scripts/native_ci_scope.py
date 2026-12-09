"""Route only audited, existing presentation edits to the focused CI lane."""
from __future__ import annotations

import json
import os
from pathlib import Path
import re
import subprocess


SHA = re.compile(r"[0-9a-f]{40}\Z")
PRESENTATION = {
    "native/src/AppTheme.cpp", "native/src/AppTheme.h",
    "native/src/WorkbenchIcons.cpp", "native/src/WorkbenchIcons.h",
}
DOCUMENTATION = {
    "README.md", "README.zh-CN.md", "README.ja.md",
    "CHANGELOG.md", "CHANGELOG.zh-CN.md", "CHANGELOG.ja.md",
}


def is_sha(value):
    return isinstance(value, str) and bool(SHA.fullmatch(value)) and value != "0" * 40


def git(*args):
    return subprocess.run(["git", *args], capture_output=True, check=True, timeout=25).stdout


def comparison(event_name, event, head):
    if event_name == "push":
        if (event.get("ref") != "refs/heads/main" or event.get("after") != head
                or event.get("forced") is not False or event.get("created") or event.get("deleted")):
            return None
        return event.get("before")
    if event_name == "pull_request":
        review = event["pull_request"]
        base, candidate = review["base"], review["head"]
        base_sha, candidate_sha = base["sha"], candidate["sha"]
        if base["ref"] != "main" or not is_sha(base_sha) or not is_sha(candidate_sha):
            return None
        # Compare the source actually built (the provider's merge commit) to
        # its verified first parent. Do not classify the PR's display list.
        parents = git("show", "-s", "--format=%P", head).decode("ascii").split()
        if parents == [base_sha, candidate_sha]:
            return base_sha
    return None


def plan(event_name, event, head):
    if event_name == "workflow_dispatch":
        return "full", "explicit_full_dispatch"
    if not is_sha(head) or git("rev-parse", "HEAD").decode("ascii").strip() != head:
        return "full", "checkout_identity_uncertain"
    base = comparison(event_name, event, head)
    if not is_sha(base) or base == head:
        return "full", "comparison_unavailable"
    try:
        git("cat-file", "-e", base + "^{commit}")
    except subprocess.CalledProcessError:
        if os.environ.get("GITHUB_ACTIONS") != "true":
            return "full", "base_unavailable"
        # The complete before tree of a multi-commit push may not be one of
        # the shallow checkout's parents. Use only the validated commit ID.
        git("fetch", "--no-tags", "--depth=1", "origin", base)
    raw = git("diff", "--raw", "--no-abbrev", "--no-renames", "--no-ext-diff",
              "-z", base, head, "--")
    fields = raw.split(b"\0")
    if not raw or len(fields) % 2 != 1 or fields[-1] or len(raw) > 1024 * 1024:
        return "full", "empty_or_unbounded_diff"
    paths = set()
    for header, path in zip(fields[0:-1:2], fields[1:-1:2]):
        modes = header.split()
        if (len(modes) != 5 or modes[:2] != [b":100644", b"100644"] or modes[-1] != b"M"):
            return "full", "not_an_existing_regular_edit"
        paths.add(path.decode("utf-8"))
    if paths <= DOCUMENTATION:
        return "documentation", "known_prose_only"
    if paths <= PRESENTATION | DOCUMENTATION and paths & PRESENTATION:
        return "scoped-ui", "audited_theme_and_icon_scope"
    return "full", "unclassified_or_mixed_scope"


def main():
    head = os.environ.get("GITHUB_SHA", "")
    event_name = os.environ.get("GITHUB_EVENT_NAME", "")
    try:
        event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
        lane, reason = plan(event_name, event, head)
    except (KeyError, TypeError, AttributeError, OSError, ValueError, subprocess.SubprocessError):
        # Missing/incomplete evidence is never permission to skip full jobs.
        lane, reason = "full", "comparison_unavailable"
    print(json.dumps({"lane": lane, "reason": reason, "source": head}, ensure_ascii=True))
    if output := os.environ.get("GITHUB_OUTPUT"):
        with open(output, "a", encoding="utf-8") as stream:
            stream.write(f"lane={lane}\n")


if __name__ == "__main__":
    main()
