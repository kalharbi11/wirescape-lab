# SPDX-License-Identifier: GPL-3.0-only
"""entries.parse / fold / render on fixtures: no network."""
import copy
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import entries  # noqa: E402

ALL = lambda login: True  # noqa: E731


def cm(id, body, login="owner", at=None):
    return {"id": id, "user": {"login": login}, "body": body, "created_at": at or f"2026-12-02T10:{id % 60:02d}:00Z",
            "html_url": f"https://github.com/x/y/issues/265#issuecomment-{id}"}


def fold(comments, state=None, prefix="IB", trusted=ALL):
    return entries.fold(state or entries.new_state(), comments, prefix, trusted)


class EntriesTests(unittest.TestCase):
    def test_new_entry_minimal(self):
        e = entries.parse(cm(5, "New: question role:lead\nWhy is X slow?"), "IB")
        self.assertEqual((e["type"], e["id"], e["kind"], e["role"], e["urgent"], e["refs"]),
                         ("entry", 5, "question", "lead", False, []))
        self.assertEqual(e["text"], "Why is X slow?")
        self.assertEqual(e["author"], "owner")

    def test_new_entry_urgent_and_refs_any_order(self):
        a = entries.parse(cm(1, "NEW: Flag ROLE:Owner URGENT refs:#3,#4\nx" + "y" * 200), "WA")
        b = entries.parse(cm(1, "New: flag refs:#3,#4 urgent role:owner"), "WA")
        self.assertEqual((a["urgent"], a["refs"], a["role"], a["kind"]), (True, ["#3", "#4"], "owner", "flag"))
        self.assertEqual(len(a["text"]), 100)
        self.assertEqual((b["urgent"], b["refs"]), (True, ["#3", "#4"]))

    def test_bad_kind_or_role_or_duplicate_token_is_unparsed(self):
        for body in ("New: idea role:lead", "New: flag role:boss", "New: flag role:lead role:owner",
                     "New: flag urgent urgent role:lead", "New: flag role:lead refs:#1 refs:#2",
                     "New: flag role:lead extra", "New: flag"):
            self.assertEqual(entries.parse(cm(1, body), "IB")["type"], "unparsed", body)

    def test_resolved_with_link_closes(self):
        st = fold([cm(1, "New: question role:lead"), cm(2, "Update IB-1: resolved #77")])
        self.assertEqual(st["open"], {})
        self.assertEqual(st["closed"][0]["id"], 1)
        self.assertEqual((st["closed"][0]["status"], st["closed"][0]["link"]), ("resolved", "#77"))

    def test_deferred_with_link_closes(self):
        st = fold([cm(1, "New: flag role:owner"), cm(2, "Update IB-1: deferred https://example.com/r")])
        self.assertEqual(st["open"], {})
        self.assertEqual(st["closed"][0]["status"], "deferred")

    def test_resolved_without_link_stays_open_and_is_listed(self):
        st = fold([cm(1, "New: question role:lead"), cm(2, "Update IB-1: resolved"),
                   cm(3, "Update IB-1: resolved http://insecure")])
        self.assertIn(1, st["open"])
        self.assertEqual(st["unparsed_total"], 2)
        self.assertIn("IB-1", entries.render(st, "IB"))

    def test_wrong_prefix_or_unknown_id_is_unparsed(self):
        st = fold([cm(1, "New: question role:lead"), cm(2, "Update WA-1: resolved #7"),
                   cm(3, "Update IB-99: resolved #7"), cm(4, "Update IB-1: resolved #7"),
                   cm(5, "Update IB-1: resolved #8")])
        self.assertEqual(st["open"], {})
        self.assertEqual([u["id"] for u in st["unparsed"]], [2, 3, 5])

    def test_only_newer_than_cursor_are_read(self):
        st = fold([cm(1, "New: question role:lead"), cm(2, "hello")])
        self.assertEqual(st["cursor"], 2)
        st2 = fold([cm(1, "New: flag role:owner"), cm(2, "again"), cm(3, "New: flag role:owner")], st)
        self.assertEqual(sorted(st2["open"]), [1, 3])
        self.assertEqual(st2["unparsed_total"], 1)
        self.assertEqual(entries.since_param(st2), cm(3, "")["created_at"])

    def test_fold_twice_is_idempotent(self):
        cs = [cm(3, "Update IB-1: resolved #7"), cm(1, "New: question role:lead"), cm(2, "junk")]
        once = fold(cs)
        before = copy.deepcopy(once)
        twice = fold(cs, once)
        self.assertEqual(once, twice)
        self.assertEqual(once, before)
        self.assertEqual(entries.new_state()["cursor"], 0)

    def test_untrusted_ignored_and_counted(self):
        st = fold([cm(1, "New: flag role:owner", login="rando"), cm(2, "junk", login="rando")],
                  trusted=lambda l: l == "owner")
        self.assertEqual((st["open"], st["unparsed_total"], st["ignored_untrusted"], st["cursor"]), ({}, 0, 2, 2))

    def test_caps_keep_totals(self):
        cs = []
        for i in range(30):
            cs += [cm(100 + 2 * i, "New: question role:lead"), cm(101 + 2 * i, f"Update IB-{100 + 2 * i}: resolved #1")]
        cs += [cm(1000 + i, "junk") for i in range(60)]
        st = fold(cs)
        self.assertEqual((len(st["closed"]), st["closed_total"]), (20, 30))
        self.assertEqual((len(st["unparsed"]), st["unparsed_total"]), (50, 60))
        self.assertEqual(st["unparsed"][-1]["id"], 1059)
        self.assertIn("10 older", entries.render(st, "IB"))

    def test_render_shows_ib_and_wa_ids(self):
        cs = [cm(7, "New: flag role:owner urgent\nhas a | pipe"), cm(8, "New: question role:lead"),
              cm(9, "Update IB-8: resolved #2")]
        self.assertIn("IB-7", entries.render(fold(cs), "IB"))
        wa = entries.render(fold(cs[:1], prefix="WA"), "WA")
        self.assertIn("WA-7", wa)
        self.assertNotIn("IB-", wa)
        empty = entries.render(entries.new_state(), "IB")
        self.assertEqual(empty.count("none"), 3)

    def test_owner_entries(self):
        st = fold([cm(1, "New: flag role:owner"), cm(2, "New: flag role:lead"), cm(3, "New: question role:owner")])
        self.assertEqual([e["id"] for e in entries.owner_entries(st)], [1, 3])
        self.assertEqual([e["id"] for e in entries.role_entries(st, "lead")], [2])


if __name__ == "__main__":
    unittest.main()
