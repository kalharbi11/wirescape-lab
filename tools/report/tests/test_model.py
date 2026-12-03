# SPDX-License-Identifier: GPL-3.0-only
"""RB-1: owner-board/v1 envelope, records, repo-qualified IDs, freshness and unknown rules."""
import copy
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(HERE))))
from tools.report import model  # noqa: E402


def load():
    with open(os.path.join(HERE, "fixtures", "board_min.json"), encoding="utf-8") as f:
        return json.load(f)


class ValidateTest(unittest.TestCase):
    def bad(self, doc, text):
        with self.assertRaises(model.ValidationError) as cm:
            model.validate(doc)
        self.assertIn(text, str(cm.exception))

    def test_minimal_document_passes(self):
        model.validate(load())

    def test_wrong_schema_version(self):
        d = load()
        d["schema_version"] = "owner-board/v2"
        self.bad(d, "schema_version")

    def test_unknown_section_name(self):
        d = load()
        d["sections"]["bogus"] = {"status": "ok", "fresh_at": None, "items": []}
        self.bad(d, "bogus")

    def test_status_outside_four_values(self):
        d = load()
        d["sections"]["owner_actions"]["status"] = "fine"
        self.bad(d, "status")

    def test_missing_top_level_key(self):
        d = load()
        del d["repo_sha"]
        self.bad(d, "repo_sha")

    def test_zero_where_source_failed(self):
        d = load()  # source "merges" failed in the fixture
        d["sections"]["merges"]["items"] = [{"count": 0}]
        self.bad(d, "merges")

    def test_zero_in_stale_section(self):
        d = load()
        d["sections"]["owner_actions"]["status"] = "stale"
        d["sections"]["owner_actions"]["items"] = [{"n": [0]}]
        self.bad(d, "0")

    def test_zero_allowed_where_sources_ok(self):
        d = load()
        d["sections"]["owner_actions"]["items"][0]["count"] = 0
        model.validate(d)

    def test_failed_source_needs_error_text(self):
        d = load()
        d["sources"][1]["error"] = None
        self.bad(d, "error")

    def test_failed_source_cannot_leave_ok_section_empty(self):
        d = load()
        d["sections"]["merges"]["status"] = "ok"
        self.bad(d, "merges")

    def test_null_survives_round_trip(self):
        d = load()
        out = json.loads(json.dumps(d))
        model.validate(out)
        self.assertIsNone(out["last_tick"])
        self.assertIsNone(out["sections"]["owner_actions"]["items"][0]["urgent"])
        self.assertEqual(out, d)


class IdTest(unittest.TestCase):
    def test_round_trip(self):
        self.assertEqual(model.make_id("lab", 1241), "lab#1241")
        self.assertEqual(model.parse_id("lab#1241"), ("lab", 1241))
        for s in ("lab#1", "test#77", "headless#9"):
            self.assertEqual(model.format_id(*model.parse_id(s)), s)

    def test_unknown_repo_key_rejected(self):
        with self.assertRaises(model.ValidationError):
            model.make_id("nope", 1)
        with self.assertRaises(model.ValidationError):
            model.parse_id("nope#1")

    def test_malformed_ids_rejected(self):
        for s in ("1241", "lab#", "lab#x", "lab#0", "#12", "lab#1#2", "lab#-3"):
            with self.assertRaises(model.ValidationError, msg=s):
                model.parse_id(s)

    def test_repo_slug(self):
        self.assertEqual(model.repo_slug("lab"), "kalharbi11/wirescape-lab")


class RecordTest(unittest.TestCase):
    def test_owner_action_defaults_unknown_to_null(self):
        r = model.owner_action("lab#5", "T", "https://x/5", "decision")
        self.assertIsNone(r["urgent"])
        self.assertIsNone(r["since"])
        self.assertEqual(r["conflict"], [])

    def test_owner_action_rejects_bad_type_and_urgent(self):
        with self.assertRaises(model.ValidationError):
            model.owner_action("lab#5", "T", "u", "weird")
        with self.assertRaises(model.ValidationError):
            model.owner_action("lab#5", "T", "u", "decision", urgent=False)

    def test_merge_record(self):
        r = model.merge("lab#9", "T", None, "2026-12-01T00:00:00Z", "abc1234", "docs", "u")
        self.assertIsNone(r["summary"])
        with self.assertRaises(model.ValidationError):
            model.merge("lab#9", "T", None, None, "abc", "other", "u")

    def test_record_ids_are_checked(self):
        with self.assertRaises(model.ValidationError):
            model.owner_action("zzz#5", "T", "u", "decision")


if __name__ == "__main__":
    unittest.main()
