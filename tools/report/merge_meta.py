# SPDX-License-Identifier: GPL-3.0-only
"""RB-2b: category from changed paths, Summary line, cold start and reconcile for `merges`.

Wraps `tools.report.merges.collect` (RB-2a, unchanged). Contract: docs/workflow/OWNER_BOARD.md section 3.
`fetch_files(number, page, per_page)` returns the decoded JSON list of GitHub's PR files for that page
(each entry has `filename`, and `previous_filename` on a rename). No network here: callers supply fetches.
Cold start (no previous section) and the overlap rebuild come from `merges.collect`: records inside the
window are rebuilt and replace the old ones by id (repo and number), so a changed `merge_sha` never duplicates.
"""
from tools.report import merges

FILES_PER_PAGE = 100
FILES_CAP = 3000  # GitHub serves at most 3000 files of a PR
SUMMARY_MAX = 200
SUMMARY_MARK = "**Summary:**"

_WORKFLOW_PREFIXES = (".github/", ".claude/", "tools/lab/", "tools/report/", "docs/roles/", "docs/workflow/")
_WORKFLOW_FILES = ("AGENTS.md", "CLAUDE.md", "CODEX.md")
_EVIDENCE_PREFIXES = ("facts/", "bench/")
_ORDER = ("product", "workflow", "evidence", "docs")


def classify_path(path):
    """One class per path."""
    if path.startswith(_WORKFLOW_PREFIXES) or path in _WORKFLOW_FILES:
        return "workflow"
    if path.startswith(_EVIDENCE_PREFIXES):
        return "evidence"
    if path.startswith(("docs/", "proposals/")) or ("/" not in path and path.endswith(".md")):
        return "docs"
    return "product"


def category_of(paths):
    """First class present in product, workflow, evidence, docs; null for no paths."""
    classes = {classify_path(p) for p in paths}
    for c in _ORDER:
        if c in classes:
            return c
    return None


def summary_of(body, title):
    """The body's first `**Summary:**` line text (at most 200 characters), else the title."""
    for line in (body or "").splitlines():
        line = line.strip()
        if line.startswith(SUMMARY_MARK):
            text = line[len(SUMMARY_MARK):].strip()
            if text:
                return text[:SUMMARY_MAX].rstrip()
            break
    return title


def _category(fetch_files, pr):
    """Category from the PR files list; null when unreadable, empty or truncated."""
    try:
        changed = pr.get("changed_files")
        if changed is not None and changed > FILES_CAP:
            return None
        paths, count = [], 0
        for page in range(1, FILES_CAP // FILES_PER_PAGE + 1):
            files = fetch_files(pr["number"], page, FILES_PER_PAGE)
            count += len(files)
            for f in files:
                paths.append(f["filename"])
                if f.get("previous_filename"):
                    paths.append(f["previous_filename"])
            if len(files) < FILES_PER_PAGE:
                break
        else:
            return None  # filled the cap: cannot tell whether more files exist
        if changed is not None and changed > count:
            return None
        return category_of(paths)
    except Exception:
        return None


def collect(fetch, fetch_files, previous=None, now=None, repo="lab"):
    """Like `merges.collect`, with category and summary filled on every record rebuilt this run."""
    seen = {}

    def spy(page, per_page):
        prs = fetch(page, per_page)
        for pr in prs:
            seen[pr["number"]] = pr
        return prs

    out = merges.collect(spy, previous=previous, now=now, repo=repo)
    kept = {id(i) for i in (previous or {}).get("items") or []}
    prefix = repo + "#"
    for item in out["section"]["items"]:
        if id(item) in kept or not item["id"].startswith(prefix):
            continue
        pr = seen.get(int(item["id"][len(prefix):]))
        if pr is None:
            continue
        item["summary"] = summary_of(pr.get("body"), pr["title"])
        item["category"] = _category(fetch_files, pr)
    return out
