# SPDX-License-Identifier: GPL-3.0-only
"""RB-5a: assemble, validate and render deployment D1 of the Owner Board (OWNER_BOARD.md sections 2-4).

Imports the merged collectors read-only. `--fixture <file>` reads one recorded bundle (offline);
live mode does read-only GETs through tools/lab/gh.py. `--json` prints the validated owner-board/v1
document, `--markdown` a view of it. A collector that raises marks its source `ok: false` and its
sections `stale`; the others still build. An invalid document exits non-zero with nothing on stdout.
Unknown is None (JSON null), shown as `unknown`, never `0`.
"""
import argparse
import json
import os
import sys
from datetime import datetime, timezone

_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
if _ROOT not in sys.path:
    sys.path.insert(0, _ROOT)

from tools.report import merge_meta, model, owner, projection, usage_resources  # noqa: E402

D1_SECTIONS = ("owner_actions", "development", "merges", "workflow", "usage", "resources")
BOARD_ISSUE = 855
FILES_PER_PAGE = 100


def _iso(dt):
    return dt.strftime("%Y-%m-%dT%H:%M:%SZ")


def _parse_now(text):
    return datetime.strptime(text, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=timezone.utc)


def _err(e):
    return ("%s: %s" % (type(e).__name__, e))[:200]


def _failed(src_id, section_names, e, with_sources=False):
    srcs = [model.source(src_id, None, False, _err(e) or "error")]
    secs = {}
    for n in section_names:
        s = model.section("stale", [], None)
        if with_sources:
            s["sources"] = [src_id]
        secs[n] = s
    return {"last_tick": None, "sources": srcs, "sections": secs}


def _safe(src_id, names, fn, with_sources=False):
    try:
        return fn()
    except Exception as e:  # failure isolation: one collector never stops the others
        return _failed(src_id, names, e, with_sources)


def assemble(inputs, now, root=_ROOT):
    """Build the validated D1 document from `inputs` (see the bundle keys in `from_bundle`)."""
    def do_proj():
        return projection.project(inputs["board_body"], inputs.get("snapshot"), now)

    def do_usage():
        sec, src, last_tick = usage_resources.usage(inputs["board_body"], now)
        return {"last_tick": last_tick, "sources": [src], "sections": {"usage": sec}}

    def do_resources():
        sec = usage_resources.resources(root)
        return {"last_tick": None, "sources": [], "sections": {"resources": sec}}

    def do_merges():
        out = merge_meta.collect(inputs["fetch_pulls"], inputs["fetch_files"],
                                 previous=inputs.get("previous"), now=_iso(now))
        return {"last_tick": None, "sources": [out["source"]], "sections": {"merges": out["section"]}}

    def do_owner():
        sec = owner.owner_actions_section(inputs["owner_items"], inputs.get("v3_entries"), _iso(now))
        return {"last_tick": None, "sources": [model.source("owner_actions", _iso(now), True)],
                "sections": {"owner_actions": sec}}

    parts = [
        _safe("lab-state", ("development", "workflow"), do_proj),
        _safe("lab-state", ("usage",), do_usage, with_sources=True),
        _safe("resources", ("resources",), do_resources),
        _safe("merges", ("merges",), do_merges),
        _safe("owner_actions", ("owner_actions",), do_owner),
    ]
    sources, sections, last_tick = [], {}, None
    for p in parts:
        last_tick = last_tick or p.get("last_tick")
        sections.update(p["sections"])
        for s in p["sources"]:
            dup = next((x for x in sources if x["id"] == s["id"]), None)
            if dup is None:
                sources.append(s)
            elif not s["ok"] and dup["ok"]:
                dup.update(s)
    full = {}
    for name in model.SECTION_NAMES:
        full[name] = sections[name] if name in D1_SECTIONS and name in sections else model.section("not_implemented")
    doc = model.document(_iso(now), inputs.get("repo_sha") or "0000000", last_tick, sources, full)
    return model.validate(doc)


# ---- inputs ----

def from_bundle(bundle):
    """Fetch callables over one recorded bundle. Keys: now, repo_sha, board_body, snapshot,
    pull_pages (list of pages), files ({"<n>": [file entries]}), owner_items, v3_entries, previous."""
    pages = bundle.get("pull_pages") or []
    files = bundle.get("files") or {}

    def fetch_pulls(page, per_page):
        return pages[page - 1] if page <= len(pages) else []

    def fetch_files(number, page, per_page):
        lst = files.get(str(number))
        if lst is None:
            raise LookupError("no recorded files for PR %s" % number)
        return lst[(page - 1) * per_page:page * per_page]

    return {"board_body": bundle.get("board_body"), "snapshot": bundle.get("snapshot"),
            "fetch_pulls": fetch_pulls, "fetch_files": fetch_files,
            "owner_items": bundle.get("owner_items") or [], "v3_entries": bundle.get("v3_entries"),
            "previous": bundle.get("previous"), "repo_sha": bundle.get("repo_sha")}


def from_live(now):  # pragma: no cover - network, never run in tests
    sys.path.insert(0, os.path.join(_ROOT, "tools", "lab"))
    import block  # noqa: E402
    import gh as ghmod  # noqa: E402
    import snapshot  # noqa: E402
    cfg = block.load_config()
    gh = ghmod.GitHub(repo=cfg["repo"])
    slug = model.repo_slug("lab")
    inputs = {"repo_sha": None, "previous": None, "v3_entries": None}
    try:
        inputs["repo_sha"] = gh.get("/repos/%s/commits/main" % slug)["sha"][:7]
    except Exception:
        pass
    inputs["board_body"] = gh.get("/repos/%s/issues/%d" % (slug, BOARD_ISSUE)).get("body") or ""
    try:
        inputs["snapshot"] = snapshot.build(gh, cfg, now)
    except Exception:
        inputs["snapshot"] = None
    inputs["fetch_pulls"] = lambda page, per: gh.get("/repos/%s/pulls" % slug, state="closed", sort="updated",
                                                     direction="desc", per_page=per, page=page)
    inputs["fetch_files"] = lambda n, page, per: gh.get("/repos/%s/pulls/%d/files" % (slug, n),
                                                        per_page=per, page=page)
    items = []
    for it in gh.get_all("/repos/%s/issues" % slug, state="open"):
        items.append({"repo": "lab", "number": it["number"], "title": it.get("title"),
                      "url": it.get("html_url"), "labels": [l["name"] for l in it.get("labels", [])],
                      "is_pr": "pull_request" in it, "protected_path": False,
                      "created_at": it.get("created_at")})
    inputs["owner_items"] = items
    return inputs


# ---- Markdown ----

TITLES = {"owner_actions": "Owner actions", "development": "Development", "merges": "Merges",
          "workflow": "Workflow", "usage": "Usage", "resources": "Resources"}


def _v(value):
    return "unknown" if value is None else str(value)


def _link(text, url):
    return "[%s](%s)" % (_v(text), url) if url else _v(text)


def _item_line(name, it):
    k = it.get("kind")
    if name == "owner_actions":
        s = "%s: %s (%s), since %s" % (_link(it["id"], it.get("url")), _v(it.get("title")), it["type"], _v(it.get("since")))
        if it.get("urgent"):
            s += ", **urgent**"
        if it.get("conflict"):
            s += ", conflicting labels: " + "; ".join("/".join(p) for p in it["conflict"])
        return s
    if name == "merges":
        sha = it.get("merge_sha")
        return "%s: %s (%s, %s, %s)" % (_link(it["id"], it.get("url")), _v(it.get("title")), _v(it.get("category")),
                                       _v(it.get("merged_at")), _v(sha[:7] if sha else None)) \
            + "\n  - %s" % _v(it.get("summary"))
    if name == "resources":
        return _link(it.get("title"), it.get("url"))
    if k == "counts":
        return "Counts: " + ", ".join("%s %s" % (s.replace("status/", ""), _v(v)) for s, v in it["by_status"].items())
    if k == "pr":
        return "PR %s: %s (head %s, verdict %s, review %s, draft %s)" % (
            it["id"], _v(it.get("title")), _v(it.get("head")), _v(it.get("verdict")), _v(it.get("review")), _v(it.get("draft")))
    if k == "stalled":
        return "Stalled %s: %s (%s, %s min)" % (it["id"], _v(it.get("title")), _v(it.get("label")), _v(it.get("age_min")))
    if k == "tick":
        wl = it.get("waiting_by_label")
        return ("Tick: last %s, age %s min (stale after %s), failed dispatches %s, main CI failures %s, waiting: %s" % (
            _v(it.get("last_tick")), _v(it.get("age_min")), _v(it.get("stale_after_min")),
            _v(it.get("failed_dispatches")), _v(it.get("main_ci_failures")),
            "unknown" if wl is None else (", ".join("%s %s" % (a, b) for a, b in wl.items()) or "none")))
    if k in ("week", "day", "checkpoint"):
        label = k if k != "checkpoint" else "checkpoint %s" % it.get("name")
        return "%s: " % label + ", ".join("%s %s" % (a, _v(b)) for a, b in it.items() if a not in ("kind", "name"))
    return ", ".join("%s %s" % (a, _v(b)) for a, b in it.items())


def render_markdown(doc):
    src = {s["id"]: s for s in doc["sources"]}
    lines = ["# Owner Board", "",
             "Snapshot %s, repo %s, last tick %s." % (doc["snapshot_id"], doc["repo_sha"][:7], _v(doc["last_tick"])), ""]
    for name in D1_SECTIONS:
        sec = doc["sections"][name]
        if sec["status"] == "not_implemented":
            continue
        lines += ["## %s" % TITLES[name], "", "Status: %s, fresh at %s." % (sec["status"], _v(sec["fresh_at"]))]
        for sid in sorted({name} | set(sec.get("sources") or [])):
            s = src.get(sid)
            if s and not s["ok"]:
                lines.append("Source `%s` failed: %s" % (sid, " ".join(str(s["error"]).split())))
        lines.append("")
        for it in sec["items"]:
            lines.append("- " + _item_line(name, it))
        if not sec["items"]:
            lines.append("- none")
        lines.append("")
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Assemble the Owner Board deployment D1.")
    ap.add_argument("--fixture", help="recorded JSON bundle (offline); live GETs when absent")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--markdown", action="store_true")
    args = ap.parse_args(argv)
    try:
        if args.fixture:
            with open(args.fixture, encoding="utf-8") as f:
                bundle = json.load(f)
            now = _parse_now(bundle["now"])
            inputs = from_bundle(bundle)
        else:
            now = datetime.now(timezone.utc).replace(microsecond=0)
            inputs = from_live(now)
        doc = assemble(inputs, now)
    except Exception as e:
        print("owner_board: %s" % _err(e), file=sys.stderr)
        return 1
    out = []
    if args.json or not args.markdown:
        out.append(json.dumps(doc, indent=2, ensure_ascii=False) + "\n")
    if args.markdown:
        out.append(render_markdown(doc))
    sys.stdout.write("\n".join(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
