# SPDX-License-Identifier: GPL-3.0-only
"""RB-3: owner_actions from recorded issues and PRs."""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(HERE))))
from tools.report import model, owner  # noqa: E402


def item(n, labels=(), is_pr=False, **kw):
    d = {"repo": "lab", "number": n, "title": "t%d" % n, "url": "https://example.invalid/%d" % n,
         "labels": list(labels), "is_pr": is_pr, "created_at": "2026-12-01T00:00:00Z"}
    d.update(kw)
    return d


def one(it, **kw):
    out = owner.build_owner_actions([it], **kw)
    assert len(out) == 1
    return out[0]


class MappingTest(unittest.TestCase):
    def test_each_mapping(self):
        self.assertEqual(one(item(1, ["owner-decides"]))["type"], "decision")
        self.assertEqual(one(item(2, ["owner-reviews"]))["type"], "testing")
        self.assertEqual(one(item(3, ["needs/owner"], is_pr=True))["type"], "approval")
        self.assertEqual(one(item(4, ["needs/owner"], protected_path=True))["type"], "approval")
        self.assertEqual(one(item(5, ["owner/setup"]))["type"], "setup")
        self.assertEqual(one(item(6, ["owner/deferred"]))["type"], "deferred")

    def test_needs_owner_on_plain_issue_is_unknown(self):
        self.assertEqual(one(item(7, ["needs/owner"]))["type"], "unknown")

    def test_no_label_unknown_and_urgent_null(self):
        r = one(item(8))
        self.assertEqual(r["type"], "unknown")
        self.assertIsNone(r["urgent"])
        self.assertEqual(r["conflict"], [])
        self.assertEqual(r["since"], "2026-12-01T00:00:00Z")

    def test_urgent_only_with_label_or_v3(self):
        self.assertIs(one(item(9, ["owner/urgent"]))["urgent"], True)
        self.assertIsNone(one(item(10, ["owner-decides"]))["urgent"])
        self.assertIs(one(item(11), v3_entries=[{"id": "lab#11", "urgent": True}])["urgent"], True)
        self.assertIsNone(one(item(12), v3_entries=[{"id": "lab#12", "urgent": False}])["urgent"])

    def test_conflict_pair_kept(self):
        r = one(item(13, ["owner-decides", "owner-reviews"]))
        self.assertEqual(r["type"], "unknown")
        self.assertEqual(r["conflict"], [["owner-decides", "owner-reviews"]])

    def test_duplicate_listed_once(self):
        out = owner.build_owner_actions([item(14, ["owner-decides"]), item(14, ["owner/urgent"])])
        self.assertEqual(len(out), 1)
        self.assertEqual(out[0]["type"], "decision")
        self.assertIs(out[0]["urgent"], True)

    def test_owner_labels_change_nothing_else(self):
        base = one(item(15, ["owner-decides"]))
        more = one(item(15, ["owner-decides", "owner/urgent"]))
        for k in ("id", "title", "url", "type", "since", "conflict"):
            self.assertEqual(base[k], more[k])
        plain = one(item(16, ["status/review", "owner/setup"]))
        self.assertEqual(plain["type"], "setup")
        self.assertEqual(one(item(16, ["status/review"]))["title"], plain["title"])

    def test_section_validates_and_failed_source_is_stale(self):
        sec = owner.owner_actions_section([item(17)])
        self.assertEqual(sec["status"], "ok")
        self.assertEqual(owner.owner_actions_section([], ok=False)["status"], "stale")
        model.validate(model.document("2026-12-03T00:00:00Z", "abcdef0123", sections={"owner_actions": sec}))


if __name__ == "__main__":
    unittest.main()
