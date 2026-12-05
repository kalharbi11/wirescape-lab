# SPDX-License-Identifier: GPL-3.0-only
"""W2a (0034 §6.4, P6, P11, P12): Tick knows lead runs and lead/run-* docs PRs; the lead block is off."""
import json
import unittest

from helpers import APP, NOW, cfg, flight, green_status, ops, pre_v3_cfg, pr, snapshot, t
import tick


def runs_of(kind, titles, workflow=tick.ARCH_WF):
    snap = snapshot(flight=[flight(x, workflow) for x in titles])
    d = tick._Decider(snap, cfg(), NOW)
    return d.runs(kind)


class LeadTickTest(unittest.TestCase):
    def test_lead_run_title_is_its_own_kind(self):
        titles = ["lead batch", "architect batch", "reviewer gate", "review waited"]
        self.assertEqual([r["display_title"] for r in runs_of("lead", titles)], ["lead batch"])
        self.assertEqual([r["display_title"] for r in runs_of("architect", titles)], ["architect batch"])
        self.assertEqual([r["display_title"] for r in runs_of("reviewer", titles)], ["reviewer gate"])
        self.assertEqual([r["display_title"] for r in runs_of("review", titles)], ["review waited"])
        self.assertEqual(runs_of("lead", ["lead x"], tick.BUILD_WF), [])

    def decide(self, p):
        return tick.decide(snapshot(prs=[p]), pre_v3_cfg(), NOW)

    def lead_pr(self, ref, **kw):
        return pr(40, None, ref=ref, verdict=green_status(), **kw)

    def test_lead_docs_pr_tracked_and_merged_on_green(self):
        actions, _, _ = self.decide(self.lead_pr("lead/run-1"))
        self.assertEqual([a["pr"] for a in ops(actions, "merge")], [40])
        base, _, _ = self.decide(self.lead_pr("architect/run-1"))
        self.assertEqual(ops(actions, "merge"), ops(base, "merge"))

    def test_untrusted_or_fork_lead_branch_not_tracked(self):
        for kw in ({"author": "stranger"}, {"same_repo": False}):
            p = self.lead_pr("lead/run-1", **{k: v for k, v in kw.items() if k == "author"})
            p.update({k: v for k, v in kw.items() if k != "author"})
            actions, _, _ = self.decide(p)
            self.assertEqual(ops(actions, "merge"), [], kw)

    def test_lead_block_present_and_off(self):
        lead = cfg()["lead"]
        self.assertIsInstance(lead["enabled"], bool)  # PR-A: type, not value (A227)
        self.assertEqual({k: lead[k] for k in lead if k != "enabled"},
                         {"model": "sonnet", "escalation_model": "opus", "opus_after": 2, "min_gap_minutes": 10,
                          "lock_minutes": 90, "max_turns": 100, "budget_usd": 10, "max_failed_launches": 2,
                          "queue_refill_minutes": 180})

    def test_flag_off_output_identical_without_lead_block(self):
        snap = lambda: snapshot(prs=[pr(40, None, ref="architect/run-1", verdict=green_status())],
                                flight=[flight("architect batch", tick.ARCH_WF)])
        without = pre_v3_cfg()
        without.pop("lead")
        a = tick.decide(snap(), pre_v3_cfg(), NOW)
        b = tick.decide(snap(), without, NOW)
        self.assertEqual(json.dumps(a, sort_keys=True), json.dumps(b, sort_keys=True))

    def test_pack_run_history_reads_the_lines_tick_folds_as_role_runs(self):
        """WH2 (0037 §5): the ledger lines Tick folds as a Lead or an Architect completion are the runs the
        pack's "Your recent runs" counts for that role, and no others."""
        import architect_pack

        def line(cid, mins, kind, role, run):
            return {"_comment_id": cid, "_created_at": t(mins), "t": t(mins), "kind": kind, "role": role,
                    "run": run, "seen": [], "outcome": "ok"}
        lines = [line(1, 50, "architect", "lead", "1"), line(2, 40, "architect", "architect", "2"),
                 line(3, 30, "architect", "review", "3"), line(4, 20, "manual", "lead", "4"),
                 line(5, 10, "job", "builder", "5")]
        _, _, new = tick.decide(snapshot(ledger=lines), cfg(), NOW)
        self.assertEqual((new["lead"]["last_run_at"], new["architect"]["last_run_at"]), (t(50), t(40)))
        self.assertEqual([r["run"] for r in architect_pack.role_runs(lines, "lead", NOW)], ["1"])
        self.assertEqual([r["run"] for r in architect_pack.role_runs(lines, "architect", NOW)], ["2"])


if __name__ == "__main__":
    unittest.main()
