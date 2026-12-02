# SPDX-License-Identifier: GPL-3.0-only
"""0034 §8.1 acceptance, first half (W2k-a, #1262): rows 1a, 2a, 3 and P7, whose code is merged.

Every row runs with the stage's flags ON. `v3_cfg()` below is the fixture config: the shipped config with
`surfaces`, `owner_answers`, `lead` and `merge_check` enabled, plus the two `architect_apply` flags
(`approval_role_marker`, `reviewer_needs_lead`). A green suite with the flags off is not activation evidence.

Rows that an existing test already proves with the flag on are not copied: `existing()` runs the named test
here, so the row fails if that test fails or is renamed. Rows that need the flags together are written here.
The checkpoint and W2n rows are W2k-b (#1236). Results are in docs/workflow/V3_ACCEPTANCE.md.
"""
import io
import json
import unittest
from unittest import mock

from helpers import APP, HEAD, NOW, cfg, comment, issue, labels_added, ops, pr, run as ci_run, snapshot, t
import architect_apply as aa
import test_architect_apply as taa
import test_tick_merge_check as tmc
import tick

NL = "needs/lead"


def v3_cfg() -> dict:
    c = cfg()
    c["surfaces"] = {"enabled": True, "inbox_issue": 265, "assessment_issue": 1195}
    c["owner_answers"] = {"enabled": True, "close_window_seconds": 120}
    c["lead"] = dict(c["lead"], enabled=True)
    c["merge_check"] = {"enabled": True}
    c["approval_role_marker"] = True
    c["reviewer_needs_lead"] = True
    return c


def existing(case: type, *names: str) -> None:
    """Run existing test methods and require them all to pass (no copy, no skip)."""
    suite = unittest.TestSuite(case(n) for n in names)
    for n in names:
        assert hasattr(case, n), f"{case.__name__}.{n} no longer exists"
    out = io.StringIO()
    result = unittest.TextTestRunner(stream=out, verbosity=0).run(suite)
    if not result.wasSuccessful():
        raise AssertionError(f"{case.__name__} {names} failed:\n{out.getvalue()}")


def _owner(module, name: str) -> type:
    """The TestCase class in `module` that defines test `name`."""
    for obj in vars(module).values():
        if isinstance(obj, type) and issubclass(obj, unittest.TestCase) and name in vars(obj):
            return obj
    raise AssertionError(f"{module.__name__} has no test {name}")


class Fixture(unittest.TestCase):
    def test_fixture_flags_are_on_and_shipped_config_untouched(self):
        c = v3_cfg()
        for key in ("surfaces", "owner_answers", "lead", "merge_check"):
            self.assertTrue(c[key]["enabled"], key)
        self.assertTrue(c["approval_role_marker"] and c["reviewer_needs_lead"])
        self.assertFalse(cfg()["lead"]["enabled"])  # the fixture copies; it never edits the shipped file


class Row1a(unittest.TestCase):
    """Surfaces: test_tick_surfaces.FoldTest (its on_cfg sets surfaces.enabled)."""

    def test_1a_malformed_entry_listed(self):
        import test_tick_surfaces as m
        existing(m.FoldTest, "test_malformed_entry_listed_as_unparsed")

    def test_1a_resolved_without_link_stays_open(self):
        import test_tick_surfaces as m
        existing(m.FoldTest, "test_resolved_without_link_stays_open")

    def test_1a_api_error_shows_scan_failed_not_empty(self):
        import test_tick_surfaces as m
        existing(m.FoldTest, "test_api_error_shows_scan_failed_not_empty", "test_truncated_read_is_a_failed_scan")

    def test_1a_only_newer_comments_read(self):
        import test_tick_surfaces as m
        existing(m.FoldTest, "test_only_newer_comments_read")


class Row2a(unittest.TestCase):
    """Owner answers: test_tick_owner.OwnerAnswers (its answers_cfg sets owner_answers.enabled)."""

    def test_2a_app_agent_and_on_behalf_comments_are_not_answers(self):
        import test_tick_owner as m
        existing(m.OwnerAnswers, "test_app_posted_comment_is_not_answer", "test_signed_agent_comment_is_not_answer",
                 "test_recorded_on_behalf_is_not_answer")

    def test_2a_close_with_agent_comment_is_not_an_answer(self):
        import test_tick_owner as m
        existing(m.OwnerAnswers, "test_close_with_agent_comment_in_window_is_not_answer")

    def test_2a_null_never_becomes_zero(self):
        """§6.7 ledger fields (A189): an unknown value is null, never 0 (test_ledger, test_ledger_identity)."""
        import test_ledger as a
        import test_ledger_identity as b
        existing(_owner(a, "test_unknown_values_are_null_not_zero"), "test_unknown_values_are_null_not_zero")
        for name in ("test_null_and_zero_preserved", "test_missing_key_and_invalid_values_become_null"):
            existing(_owner(b, name), name)


class Row3Apply(unittest.TestCase):
    """The Lead's apply rules: test_architect_apply.LeadTest (ctx and cfg carry the flags)."""

    def test_3_each_lead_op_accepted(self):
        existing(taa.LeadTest, "test_lead_accepts_each_lead_op", "test_lead_ops_and_signer")

    def test_3_each_architect_only_op_refused(self):
        existing(taa.LeadTest, "test_lead_cannot_remove_needs_architect_or_add_needs_lead",
                 "test_lead_approve_refused_on_needs_architect", "test_lead_approve_refused_on_protected_file")

    def test_3_design_reviewer_may_add_needs_lead_with_flag_on(self):
        a = {"op": "set_labels", "number": 40, "add": [NL], "remove": ["needs/design-review"]}
        ctx = {**taa.LEAD_CTX, "reviewer_needs_lead": v3_cfg()["reviewer_needs_lead"]}
        valid, skipped = aa.validate([a], "reviewer", taa.LEAD_PACK, ctx)
        self.assertEqual((len(valid), skipped), (1, []))
        existing(taa.LeadTest, "test_reviewer_needs_lead_only_with_flag")  # and only with the flag

    def test_3_review_role_cannot_approve(self):
        existing(taa.LeadTest, "test_review_and_reviewer_cannot_approve")


class Row3Merge(unittest.TestCase):
    """Tick's merge decisions with the full v3 fixture config (merge_check on, role marker written)."""

    def decide(self, p, c=None):
        return tmc.decide(c or v3_cfg(), p)

    def test_3_push_after_approval_is_not_merged(self):
        stale = tmc.approved_pr(appr=tmc.approval(sha="bbbbbbb"), approval_carry=False)
        self.assertFalse(ops(self.decide(stale)[0], "merge"))
        self.assertEqual(len(ops(self.decide(tmc.approved_pr())[0], "merge")), 1)  # control: same PR, head approved

    def test_3_protected_file_pr_is_not_merged_in_any_class(self):
        for path in (".github/workflows/x.yml", "AGENTS.md", "docs/roles/LEAD.md", ".claude/settings.json"):
            with self.subTest(class_="architect", path=path):
                actions, md, _ = self.decide(tmc.approved_pr(changed=(path,)))
                self.assertFalse(ops(actions, "merge"))
                self.assertIn("protected path", tmc.nxt(md))
            with self.subTest(class_="lead", path=path):
                actions, md, _ = tmc.decide_lead(v3_cfg(), tmc.lead_pr((path,)))
                self.assertFalse(ops(actions, "merge"))
                self.assertIn("protected path", tmc.nxt(md))
            with self.subTest(class_="lead run docs", path=path):
                actions, _, _ = tmc.decide_lead(v3_cfg(), tmc.lead_pr(("docs/workflow/TASKS.md", path), ref="lead/run-3"))
                self.assertFalse(ops(actions, "merge"))

    def test_3_design_reviewer_still_dispatched_on_needs_design_review(self):
        c = v3_cfg()
        snap = snapshot(issues=[issue(1, "status/review", review="design-gate")],
                        prs=[pr(10, 1, labels=["needs/design-review"])],
                        state={"reviewer": {"last_run_at": t(300)}, "architect": {"last_run_at": t(60)}})
        actions, _, new = tick.decide(snap, c, NOW)
        got = [a["inputs"] for a in ops(actions, "dispatch") if a["inputs"].get("role") == "reviewer"]
        self.assertEqual([(g["role"], g["reason"]) for g in got], [("reviewer", "gate")])
        self.assertFalse([a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "lead"])
        self.assertEqual(new["day"]["reviewer_runs"], 1)


class Row3Model(unittest.TestCase):
    def test_3_opus_chosen_on_each_trigger(self):
        import test_tick_lead_model as m
        existing(m.LeadModelTest, "test_each_trigger_picks_opus", "test_default_is_sonnet",
                 "test_below_threshold_stays_sonnet", "test_pending_verdict_dated_from_status_like_the_pack")


class Row3LedgerFold(unittest.TestCase):
    def test_3_lead_ledger_line_leaves_architect_state_unchanged(self):
        """W2h #1233: lock, seen and sightings unchanged, any order, on replay (cites LeadLedgerFoldTest)."""
        import test_tick_lead_wake as m
        existing(m.LeadLedgerFoldTest, "test_lead_line_leaves_architect_state_alone",
                 "test_order_independent_and_idempotent", "test_later_lead_dispatch_keeps_its_lock",
                 "test_reviewer_and_review_folds_unchanged", "test_no_lead_lines_no_lead_state")


class Row3StaleWake(unittest.TestCase):
    """W2f2 #1239: a PR whose lab/verdict has been pending past `verdict_stuck_minutes`, and nothing else."""

    def stale_pr_snap(self, state, status_ago):
        task = issue(60, status="status/review")
        p = pr(61, 60, runs=[ci_run(status="in_progress", minutes_ago=status_ago)], pushed_minutes_ago=status_ago,
               verdict={"state": "pending", "description": "x", "since": t(status_ago)})
        return snapshot(issues=[task], prs=[p], state=state)

    @staticmethod
    def lead_runs(actions):
        return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "lead"]

    def test_3_stale_pr_verdict_wakes_live_lead_once(self):
        c = v3_cfg()
        stuck = c["verdict_stuck_minutes"]
        arch = {"architect": {"last_run_at": t(60)}}
        # Not yet stale: no run.
        young = tick.decide(self.stale_pr_snap(dict(arch), stuck - 30), c, NOW)[0]
        self.assertEqual(self.lead_runs(young), [])
        # Stale and alone: the live Lead wakes once, the Architect does not.
        actions, _, new = tick.decide(self.stale_pr_snap(dict(arch), stuck + 30), c, NOW)
        self.assertEqual(len(self.lead_runs(actions)), 1)
        self.assertFalse([a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "architect"])
        # A second tick with no change starts no run, with the run still locked ...
        again = tick.decide(self.stale_pr_snap(json.loads(json.dumps(new)), stuck + 30), c, NOW)[0]
        self.assertEqual(self.lead_runs(again), [])
        # ... and after the run has ended and the gap has passed: the same state is not woken twice.
        done = json.loads(json.dumps(new))
        done["lead"]["dispatched_at"], done["lead"]["last_run_at"] = None, t(200)
        later = tick.decide(self.stale_pr_snap(done, stuck + 30), c, NOW)[0]
        self.assertEqual(self.lead_runs(later), [])


class RowP7(unittest.TestCase):
    """P7 on path: `architect_apply` writes the approval, Tick's `merge_check` reads it."""

    def written_approval(self, role, c) -> dict:
        gh = taa.FakeGitHub()
        action = {"op": "approve", "pr": 10, "sha": HEAD, "note": "ok"}
        with mock.patch.object(aa, "et_date", return_value="2026-12-02"):
            aa.apply_action(gh, action, role, [], c)
        method, path, body = gh.calls[0]
        self.assertTrue(path.endswith("/issues/10/comments"), path)
        return {"author": APP, "body": body["body"], "created_at": t(5)}

    def test_p7_architect_apply_approval_is_merged_by_tick(self):
        c = v3_cfg()
        for role in ("architect", "lead"):
            with self.subTest(role=role):
                written = self.written_approval(role, c)
                self.assertIn(f"Lab role: {role}", written["body"])
                p = tmc.approved_pr(appr=written)
                if role == "lead":  # a lead approval merges a `merge: lead` PR, not an architect one
                    actions, _, _ = tmc.decide_lead(c, tmc.lead_pr(("tools/lab/x.py",), appr=written, reviewed=True))
                else:
                    actions, _, _ = tmc.decide(c, p)
                self.assertEqual(len(ops(actions, "merge")), 1, written["body"])

    def test_p7_unmarked_app_approval_is_refused(self):
        c = v3_cfg()
        c["approval_role_marker"] = False  # what an App approval looks like before the marker existed
        unmarked = self.written_approval("architect", c)
        self.assertNotIn("Lab role", unmarked["body"])
        actions, md, _ = tmc.decide(v3_cfg(), tmc.approved_pr(appr=unmarked))
        self.assertFalse(ops(actions, "merge"))
        self.assertIn("merge check: no role-marked approval", tmc.nxt(md))


if __name__ == "__main__":
    unittest.main()
