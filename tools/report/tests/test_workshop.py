# SPDX-License-Identifier: GPL-3.0-only
"""RB-10a: workshop `modules` collector on recorded pages (no network)."""
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(HERE))))
from tools.report import model, workshop  # noqa: E402

NOW = "2026-12-03T10:00:00Z"
URL = "https://github.com/kalharbi11/wirescape-test/pull/%d"


def recorded():
    with open(os.path.join(HERE, "fixtures", "workshop_pages.json"), encoding="utf-8") as f:
        return json.load(f)


def fetchers(rec):
    def fetch_prs(page, per_page):
        return rec["pages"][page - 1] if page <= len(rec["pages"]) else []

    def fetch_files(n):
        return rec["files"][str(n)]
    return fetch_prs, fetch_files


def run():
    return workshop.collect(*fetchers(recorded()), now=NOW)


class WorkshopTest(unittest.TestCase):
    def test_items_match_recorded_pages(self):
        items = run()["section"]["items"]
        self.assertEqual(items, [
            {"id": "test#42", "title": "Add rotary module", "url": URL % 42, "status": "open", "module": "rotary"},
            {"id": "test#41", "title": "Draft: encoder tweaks", "url": URL % 41, "status": "draft", "module": "encoder"},
            {"id": "test#40", "title": "Shared module fixes", "url": URL % 40, "status": "merged", "module": None},
            {"id": "test#37", "title": None, "url": None, "status": "open", "module": "knob"},
        ])

    def test_ids_are_test_n(self):
        for i in run()["section"]["items"]:
            self.assertEqual(i["id"], model.format_id("test", int(i["id"].split("#")[1])))
            self.assertTrue(i["id"].startswith("test#"))

    def test_status_ok_and_source(self):
        out = run()
        self.assertEqual(out["section"]["status"], "ok")
        self.assertEqual(out["section"]["fresh_at"], NOW)
        self.assertEqual(out["source"], model.source("modules", fresh_at=NOW, ok=True))

    def test_failed_fetch_is_stale(self):
        def boom(page, per_page):
            raise OSError("connection\nrefused")
        out = workshop.collect(boom, lambda n: [], now=NOW)
        self.assertEqual(out["section"], {"status": "stale", "fresh_at": None, "items": []})
        self.assertFalse(out["source"]["ok"])
        self.assertEqual(out["source"]["error"], "OSError: connection refused")

    def test_failed_files_fetch_is_stale(self):
        def bad(n):
            raise ValueError("bad")
        out = workshop.collect(fetchers(recorded())[0], bad, now=NOW)
        self.assertEqual(out["section"]["status"], "stale")
        self.assertFalse(out["source"]["ok"])

    def test_validates(self):
        for out in (run(), workshop.collect(lambda p, n: 1 / 0, lambda n: [], now=NOW)):
            doc = model.document(NOW, "a" * 40, sources=[out["source"]], sections={"modules": out["section"]})
            model.validate(doc)

    def test_deterministic(self):
        self.assertEqual(json.dumps(run(), sort_keys=True), json.dumps(run(), sort_keys=True))


if __name__ == "__main__":
    unittest.main()
