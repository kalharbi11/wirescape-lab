# SPDX-License-Identifier: GPL-3.0-only
"""architect_pack: the lead pack, recovery list, v3 role-file names and settings (0034 V3-14)."""
import os
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import architect_pack as ap  # noqa: E402
from helpers import NOW, cfg, t  # noqa: E402


def raw(n, *labels, pr=False):
    d = {"number": n, "title": f"T{n}", "body": "", "labels": [{"name": x} for x in labels],
         "user": {"login": "owner"}, "created_at": t(10)}
    if pr:
        d["pull_request"] = {}
    return d


def conf(**kw):
    return dict(cfg(), **kw)


def nums(items):
    return [i["number"] for i in items]


class SelectionTest(unittest.TestCase):
    ISSUES = [raw(1, "needs/lead"), raw(2, "needs/lead", "needs/architect"), raw(3, "needs/architect"), raw(4, "x")]

    def test_lead_selects_needs_lead_not_needs_architect(self):
        self.assertEqual(nums(ap.select_items(self.ISSUES, conf(), "lead")), [1])

    def test_architect_selection_unchanged_when_lead_disabled(self):
        self.assertEqual(nums(ap.select_items(self.ISSUES, conf(), "architect")), [1, 2, 3])
        self.assertEqual(nums(ap.select_items(self.ISSUES, conf(lead={"enabled": False}), "architect")), [1, 2, 3])

    def test_packs_disjoint_when_lead_enabled(self):
        c = conf(lead={"enabled": True})
        a, ld = nums(ap.select_items(self.ISSUES, c, "architect")), nums(ap.select_items(self.ISSUES, c, "lead"))
        self.assertEqual(a, [2, 3])
        self.assertEqual(ld, [1])
        self.assertFalse(set(a) & set(ld))


class RecoveryTest(unittest.TestCase):
    def test_recovery_expired_claim_failed_dispatch_stuck_verdict(self):
        env = {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"}

        def c(body, mins=30, login="lab-app[bot]"):
            return {"body": body, "user": {"login": login}, "created_at": t(mins)}
        ip = ["status/in-progress"]
        issues = [
            {"number": 1, "labels": ip, "comments": [c(f"Claimed: builder/claude; {t(60)}; expires {t(30)}")]},
            {"number": 2, "labels": ip, "comments": [c(f"Claimed: builder/claude; {t(60)}; expires {t(-30)}")]},
            {"number": 3, "labels": ip, "comments": [c(f"Claimed: builder/claude; {t(60)}; expires {t(-30)}", 60),
                                                    c(f"Released: dispatch failed; canceled claim {t(60)}", 20)]},
            {"number": 4, "labels": ip, "comments": [c(f"Claimed: builder/claude; {t(60)}; expires {t(30)}",
                                                      login="stranger")]},
            {"number": 5, "labels": ["status/ready"], "comments": [c(f"Claimed: builder/claude; {t(60)}; expires {t(30)}")]},
            {"number": 6, "labels": ip, "comments": [c(f"Claimed: builder/claude; {t(60)}; expires {t(5)}")]},
        ]
        prs = [{"number": 10, "verdict": "pending", "since": t(100)}, {"number": 11, "verdict": "pending", "since": t(30)},
               {"number": 12, "verdict": "success", "since": t(300)}]
        with mock.patch.dict(os.environ, env):
            rows = ap.recovery_items(issues, prs, NOW, cfg())
        self.assertEqual([(r["number"], r["kind"]) for r in rows], [(1, "issue"), (3, "issue"), (10, "pr")])


class RollbackShapeTest(unittest.TestCase):
    ENV = {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"}

    @staticmethod
    def released(mins=5):
        return {"body": f"Released: dispatch failed; canceled claim {t(mins)}",
                "user": {"login": "lab-app[bot]"}, "created_at": t(mins)}

    def test_recovery_lists_failed_dispatch_on_ready_task(self):
        claim = {"body": f"Claimed: builder/claude; {t(60)}; expires {t(30)}",
                 "user": {"login": "lab-app[bot]"}, "created_at": t(60)}
        issues = [{"number": 7, "labels": ["status/ready"], "comments": [claim, self.released()]},
                  {"number": 8, "labels": ["status/ready"], "comments": [claim]}]
        with mock.patch.dict(os.environ, self.ENV):
            rows = ap.recovery_items(issues, [], NOW, cfg())
        self.assertEqual([(r["number"], r["kind"]) for r in rows], [(7, "issue")])

    def test_gather_recovery_reads_ready_task_comments(self):
        class FakeGh:
            def get(self, path):
                raise AssertionError(path)

            def get_all(self, path):
                return {"/repos/{repo}/issues/7/comments": [RollbackShapeTest.released()]}[path]
        issues = [raw(7, "status/ready"), raw(9, "status/blocked")]
        with mock.patch.dict(os.environ, self.ENV):
            rows = ap.gather_recovery(FakeGh(), issues, NOW, cfg())
        self.assertEqual([r["number"] for r in rows], [7])


class ReadmeTest(unittest.TestCase):
    def test_lead_readme_lists_lead_ops_and_pause_line(self):
        text = ap.render_readme("lead", [{"number": 3, "kind": "issue"}], set(), "x", recovery=[])
        self.assertIn("lead_doc_paths", text)
        self.assertIn("recovery.md", text)
        self.assertIn('"op":"approve"', text)
        self.assertIn("needs/architect", text)
        self.assertNotIn("agents/paused", text)
        self.assertIn("agents/paused", ap.render_readme("lead", [], set(), "x", paused=True))
        self.assertNotIn("agents/paused", ap.render_readme("architect", [], set(), "x", paused=True))

    def test_reviewer_readme_needs_lead_only_with_flag(self):
        base = ap.render_readme("reviewer", [], set(), "x")
        self.assertNotIn("needs/lead", base)
        self.assertIn("`needs/lead`", ap.render_readme("reviewer", [], set(), "x", reviewer_needs_lead=True))

    def test_architect_recovery_line_only_when_given(self):
        self.assertNotIn("recovery.md", ap.render_readme("architect", [], set(), "x"))


class RoleFileTest(unittest.TestCase):
    def test_role_file_prefers_new_name_only_if_present(self):
        with tempfile.TemporaryDirectory() as d:
            roles = os.path.join(d, "docs", "roles")
            os.makedirs(roles)
            self.assertEqual([ap.role_file(r, d) for r in ("review", "reviewer", "lead")],
                             ["REVIEW.md", "REVIEWER.md", "LEAD.md"])
            for name in ("TECHNICAL_REVIEWER.md", "DESIGN_REVIEWER.md"):
                open(os.path.join(roles, name), "w").close()
            self.assertEqual([ap.role_file(r, d) for r in ("review", "reviewer", "lead")],
                             ["TECHNICAL_REVIEWER.md", "DESIGN_REVIEWER.md", "LEAD.md"])
            self.assertIn("docs/roles/TECHNICAL_REVIEWER.md", ap.prompt_text("review", d, "/x", "r"))
        self.assertIn("docs/roles/REVIEW.md", ap.PROMPTS["review"])


class SettingsTest(unittest.TestCase):
    def test_lead_settings_fallback_and_model_override(self):
        self.assertEqual(ap.role_settings({}, "lead"), {"model": "sonnet", "max_turns": 100, "budget_usd": 10})
        self.assertEqual(ap.role_settings({"lead": {"model": "m", "max_turns": 1, "budget_usd": 2}}, "lead")["model"], "m")
        self.assertEqual(ap.role_settings({}, "lead", "opus")["model"], "opus")
        self.assertEqual(ap.role_settings(cfg(), "architect")["model"], cfg()["architect"]["model"])


if __name__ == "__main__":
    unittest.main()
