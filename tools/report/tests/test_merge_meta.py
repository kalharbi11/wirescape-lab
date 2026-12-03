# SPDX-License-Identifier: GPL-3.0-only
"""RB-2b: merges category, summary, cold start and reconcile on recorded fixtures (no network)."""
import copy
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(HERE))))
from tools.report import merge_meta  # noqa: E402

NOW = "2026-12-03T10:00:00Z"


def fixture():
    with open(os.path.join(HERE, "fixtures", "merge_files.json"), encoding="utf-8") as f:
        return json.load(f)


def fetchers(prs, files):
    def fetch(page, per_page):
        return prs[(page - 1) * per_page:page * per_page]

    def fetch_files(number, page, per_page):
        names = files[str(number)]
        return [{"filename": n} for n in names[(page - 1) * per_page:page * per_page]]
    return fetch, fetch_files


def run(previous=None, now=NOW, prs=None, files=None):
    fx = fixture()
    fetch, ff = fetchers(prs if prs is not None else fx["prs"], files if files is not None else fx["files"])
    return merge_meta.collect(fetch, ff, previous=previous, now=now)


def by_id(section):
    return {i["id"]: i for i in section["items"]}


class CategoryTest(unittest.TestCase):
    def test_one_pr_per_class(self):
        items = by_id(run()["section"])
        self.assertEqual(items["lab#2002"]["category"], "workflow")
        self.assertEqual(items["lab#2003"]["category"], "evidence")
        self.assertEqual(items["lab#2004"]["category"], "docs")

    def test_mixed_product_and_docs_is_product(self):
        self.assertEqual(by_id(run()["section"])["lab#2001"]["category"], "product")

    def test_truncated_file_list_is_null(self):
        self.assertIsNone(by_id(run()["section"])["lab#2005"]["category"])

    def test_unreadable_file_list_is_null(self):
        fx = fixture()
        fetch, _ = fetchers(fx["prs"], fx["files"])

        def boom(number, page, per_page):
            raise OSError("down")
        items = by_id(merge_meta.collect(fetch, boom, now=NOW)["section"])
        self.assertTrue(all(i["category"] is None for i in items.values()))

    def test_path_rules(self):
        c = merge_meta.classify_path
        self.assertEqual(c("AGENTS.md"), "workflow")
        self.assertEqual(c("docs/roles/X.md"), "workflow")
        self.assertEqual(c("docs/other.md"), "docs")
        self.assertEqual(c("NOTES.md"), "docs")
        self.assertEqual(c("sub/NOTES.md"), "product")
        self.assertEqual(c("bench/a.csv"), "evidence")
        self.assertEqual(merge_meta.category_of(["docs/a.md", ".github/x"]), "workflow")
        self.assertEqual(merge_meta.category_of(["facts/a", "docs/a.md"]), "evidence")


class SummaryTest(unittest.TestCase):
    def test_summary_line_used_markdown_kept_first_line(self):
        self.assertEqual(by_id(run()["section"])["lab#2001"]["summary"], "Fix the **glitch** in `engine`")

    def test_title_without_summary_line(self):
        items = by_id(run()["section"])
        self.assertEqual(items["lab#2002"]["summary"], "Tune workflow")
        self.assertEqual(items["lab#2003"]["summary"], "Add facts")
        self.assertEqual(items["lab#2004"]["summary"], "Update docs")  # empty Summary line

    def test_summary_capped_at_200(self):
        self.assertEqual(len(merge_meta.summary_of("**Summary:** " + "x" * 500, "t")), 200)


class ColdStartReconcileTest(unittest.TestCase):
    def test_cold_start_covers_30_days(self):
        fx = fixture()
        old = dict(fx["prs"][0], number=2100, changed_files=1, merged_at="2026-11-10T09:00:00Z", updated_at="2026-11-10T09:05:00Z")
        older = dict(fx["prs"][0], number=2101, changed_files=1, merged_at="2026-10-01T09:00:00Z", updated_at="2026-10-01T09:05:00Z")
        files = dict(fx["files"], **{"2100": ["docs/a.md"], "2101": ["docs/a.md"]})
        sec = run(prs=fx["prs"] + [old, older], files=files)["section"]
        ids = by_id(sec)
        self.assertIn("lab#2100", ids)
        self.assertNotIn("lab#2101", ids)
        self.assertEqual(ids["lab#2100"]["category"], "docs")

    def test_reconcile_changed_sha_replaces_without_duplicate(self):
        first = run()["section"]
        fx = fixture()
        prs = copy.deepcopy(fx["prs"])
        prs[1]["merge_commit_sha"] = "f" * 40
        prs[1]["body"] = "**Summary:** Reworded"
        second = run(previous=first, now="2026-12-03T11:00:00Z", prs=prs)["section"]
        ids = [i["id"] for i in second["items"]]
        self.assertEqual(len(ids), len(set(ids)))
        rec = by_id(second)["lab#2002"]
        self.assertEqual(rec["merge_sha"], "f" * 40)
        self.assertEqual(rec["summary"], "Reworded")
        self.assertEqual(rec["category"], "workflow")

    def test_records_outside_overlap_keep_their_metadata(self):
        first = run()["section"]
        second = run(previous=first, now="2026-12-03T11:00:00Z", prs=[])["section"]
        self.assertEqual(by_id(second)["lab#2001"]["category"], "product")


if __name__ == "__main__":
    unittest.main()
