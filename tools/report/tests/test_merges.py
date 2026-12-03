# SPDX-License-Identifier: GPL-3.0-only
"""RB-2a: lab merged-PR collector on recorded pages (no network)."""
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(HERE))))
from tools.report import merges, model  # noqa: E402

NOW = "2026-12-03T10:00:00Z"


def pages():
    with open(os.path.join(HERE, "fixtures", "merges_pages.json"), encoding="utf-8") as f:
        return json.load(f)["pages"]


def fetcher(recorded):
    def fetch(page, per_page):
        return recorded[page - 1] if page <= len(recorded) else []
    return fetch


def synthetic_page(n, start):
    return [{"number": start + i, "title": "t%d" % (start + i), "merged_at": "2026-12-03T09:00:00Z",
             "updated_at": "2026-12-03T09:00:00Z", "merge_commit_sha": "e" * 40, "html_url": "u"}
            for i in range(n)]


class CollectTest(unittest.TestCase):
    def test_unmerged_closed_pr_is_skipped(self):
        out = merges.collect(fetcher(pages()), now=NOW)
        ids = [i["id"] for i in out["section"]["items"]]
        self.assertEqual(ids, ["lab#1203", "lab#1201"])  # 1202 unmerged; 1100 is outside 30 days
        self.assertEqual(out["section"]["status"], "ok")
        self.assertTrue(out["source"]["ok"])

    def test_record_fields_are_facts_or_null(self):
        item = merges.collect(fetcher(pages()), now=NOW)["section"]["items"][0]
        self.assertEqual(item["merge_sha"], "aaaaaaa1111111111111111111111111111111aa")
        self.assertEqual(item["merged_at"], "2026-12-03T09:00:00Z")
        self.assertEqual(item["summary"], "Add widget")
        self.assertIsNone(item["category"])

    def test_overlap_does_not_duplicate(self):
        first = merges.collect(fetcher(pages()), now=NOW)["section"]
        second = merges.collect(fetcher(pages()), previous=first, now="2026-12-03T11:00:00Z")["section"]
        ids = [i["id"] for i in second["items"]]
        self.assertEqual(sorted(ids), sorted(set(ids)))
        self.assertEqual(ids, ["lab#1203", "lab#1201"])

    def test_cursor_advances_and_bounds_next_window(self):
        first = merges.collect(fetcher(pages()), now=NOW)["section"]
        self.assertEqual(first["cursor"], "2026-12-03T09:05:00Z")
        newer = [{"number": 1210, "title": "Later", "merged_at": "2026-12-03T12:00:00Z",
                  "updated_at": "2026-12-03T12:10:00Z", "merge_commit_sha": "f" * 40, "html_url": "u"}]
        second = merges.collect(fetcher([newer + pages()[0]]), previous=first, now="2026-12-03T13:00:00Z")["section"]
        self.assertEqual(second["cursor"], "2026-12-03T12:10:00Z")
        self.assertEqual(second["items"][0]["id"], "lab#1210")
        # 1201 (updated 2026-12-02) is older than cursor - 2h: not re-read, kept from previous
        self.assertIn("lab#1201", [i["id"] for i in second["items"]])

    def test_cap_gives_partial_and_keeps_cursor(self):
        recorded = [synthetic_page(100, 2000 + 100 * p) for p in range(10)]
        calls = []

        def fetch(page, per_page):
            calls.append(page)
            return recorded[page - 1] if page <= 10 else []
        prev = {"status": "ok", "fresh_at": NOW, "items": [], "cursor": "2026-12-01T00:00:00Z"}
        out = merges.collect(fetch, previous=prev, now="2026-12-03T10:00:00Z")
        self.assertEqual(calls, list(range(1, 11)))
        self.assertEqual(out["section"]["status"], "partial")
        self.assertEqual(len(out["section"]["items"]), 1000)
        self.assertEqual(out["section"]["cursor"], "2026-12-01T00:00:00Z")
        self.assertTrue(out["source"]["ok"])

    def test_failed_fetch_keeps_previous_items(self):
        first = merges.collect(fetcher(pages()), now=NOW)["section"]

        def boom(page, per_page):
            raise OSError("HTTP 502")
        out = merges.collect(boom, previous=first, now="2026-12-03T11:00:00Z")
        self.assertFalse(out["source"]["ok"])
        self.assertIn("502", out["source"]["error"])
        self.assertEqual(out["section"]["status"], "stale")
        self.assertEqual(out["section"]["items"], first["items"])
        self.assertEqual(out["section"]["cursor"], first["cursor"])

    def test_output_validates_in_a_document(self):
        out = merges.collect(fetcher(pages()), now=NOW)
        doc = model.document(NOW, "abcdef0123", sources=[out["source"]], sections={"merges": out["section"]})
        model.validate(doc)


if __name__ == "__main__":
    unittest.main()
