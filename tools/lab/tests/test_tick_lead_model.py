# SPDX-License-Identifier: GPL-3.0-only
"""P15 (0034 §6.4): Tick passes the model chosen by model_select to the hosted Lead dispatch."""
import unittest

from helpers import NOW, cfg, comment, issue, pre_v3_cfg, pr, run as ci_run, snapshot, t
from test_tick_lead_wake import NL, fail, lead_dispatches, on_cfg, run
import tick

CLAIM = lambda ago: comment(f"Claimed: builder/claude; {t(ago + 30)}; expires {t(ago - 30)}", ago)  # noqa: E731


def item(n=50, labels=(NL,), effort="standard", comments=(), status=None, body_extra=""):
    it = issue(n, status=status, labels=list(labels), label_since={lb: t(60) for lb in labels},
               comments=list(comments), effort=effort)
    it["body"] += body_extra
    return it


def model_of(actions):
    got = lead_dispatches(actions)
    assert len(got) == 1, got
    return got[0]["inputs"]["model"]


class LeadModelTest(unittest.TestCase):
    def test_default_is_sonnet(self):
        self.assertEqual(model_of(run(on_cfg(), [item()])[0]), "sonnet")
        c = on_cfg(model="haiku")
        self.assertEqual(model_of(run(c, [item()])[0]), "haiku")

    def test_each_trigger_picks_opus(self):
        claims = [CLAIM(300), CLAIM(200)]
        cases = {
            "attempts": item(status="status/in-progress", comments=claims),
            "fix_rounds": item(labels=(NL, "fix-round/1", "fix-round/2")),
            "heavy": item(effort="heavy"),
            "failed": item(status="status/ready",
                           comments=[comment("Released: dispatch failed; canceled claim x", 5)]),
            "stale": item(status="status/in-progress", comments=[CLAIM(120)]),
            "escalate": item(comments=[comment("escalate: opus", 5)]),
        }
        # 0040 §3 step 3 (A275): only heavy and `escalate: opus` pick Opus.
        want = {"heavy": "opus", "escalate": "opus"}
        for why, it in cases.items():
            with self.subTest(why):
                self.assertEqual(model_of(run(on_cfg(), [it])[0]), want.get(why, "sonnet"))
        self.assertEqual(model_of(run(on_cfg(escalation_model="big"), [cases["heavy"]])[0]), "big")

    def test_below_threshold_stays_sonnet(self):
        it = item(status="status/in-progress", labels=(NL, "fix-round/1"), comments=[CLAIM(100)])
        # one attempt, one round, a live claim
        it["comments"] = [comment(f"Claimed: builder/claude; {t(10)}; expires {t(-30)}", 10)]
        self.assertEqual(model_of(run(on_cfg(), [it])[0]), "sonnet")

    def test_mixed_pack_takes_opus(self):
        mixed = [item(50), item(51, effort="heavy"), item(52)]
        self.assertEqual(model_of(run(on_cfg(), mixed)[0]), "opus")

    def test_seen_heavy_item_still_in_pack(self):
        # Fresh keys only wake the Lead; the pack holds every current item, so a seen heavy item counts.
        _, _, st = run(on_cfg(), [item(51, effort="heavy")])
        st["lead"]["dispatched_at"] = t(200)
        actions, _, _ = run(on_cfg(), [item(51, effort="heavy"), item(52)], st)
        self.assertEqual(model_of(actions), "opus")

    def test_unlabelled_recovery_items_count(self):
        # A fresh normal item plus a stale / failed task that carries no needs/lead label.
        stale = item(70, labels=(), status="status/in-progress", comments=[CLAIM(120)])
        failed = item(71, labels=(), status="status/ready",
                      comments=[comment("Released: dispatch failed; canceled claim x", 5)])
        live = item(72, labels=(), status="status/in-progress",
                    comments=[comment(f"Claimed: builder/claude; {t(10)}; expires {t(-30)}", 10)])
        for why, extra, want in (("stale", stale, "sonnet"), ("failed", failed, "sonnet"), ("live", live, "sonnet")):
            with self.subTest(why):
                self.assertEqual(model_of(run(on_cfg(), [item(52), extra])[0]), want)

    def _pending_pr(self, status_ago, run_ago):
        """A pending PR whose lab/verdict status is `status_ago` minutes old (None: no timestamp) and whose
        unfinished run is `run_ago` minutes old, beside one normal fresh item."""
        task = issue(60, status="status/in-progress")
        since = {"since": t(status_ago)} if status_ago is not None else {}
        p = pr(61, 60, runs=[ci_run(status="in_progress", minutes_ago=run_ago)], pushed_minutes_ago=run_ago,
               verdict={"state": "pending", "description": "x", **since})
        actions, _, _ = tick.decide(snapshot(issues=[task, item(52)], prs=[p],
                                             state={"architect": {"last_run_at": t(60)}}), on_cfg(), NOW)
        return model_of(actions)

    def test_pending_verdict_dated_from_status_like_the_pack(self):
        self.assertEqual(self._pending_pr(200, 10), "sonnet")  # stale no longer picks Opus (A275)
        self.assertEqual(self._pending_pr(10, 200), "sonnet")  # new status, old run: not stale
        self.assertEqual(self._pending_pr(None, 200), "sonnet")  # no status timestamp: not stale

    def test_dispatch_records_model_and_wake_reason(self):
        """0040 §3 steps 3 and 5: the dispatch keeps the model, its reason, the item and why the Lead woke."""
        _, md, st = run(on_cfg(), [item(50), item(51, effort="heavy")])
        d = st["lead"]["last_dispatch"]
        self.assertEqual((d["model"], d["model_reason"], d["model_item"], d["wake"]), ("opus", "heavy", 51, "fresh"))
        self.assertEqual(d["fresh_count"], 2)
        self.assertIn("last start: fresh, opus (heavy on #51)", md)
        _, _, st = run(on_cfg(), [item(50)])
        d = st["lead"]["last_dispatch"]
        self.assertEqual((d["model"], d["model_reason"], d["model_item"]), ("sonnet", None, None))

    def test_ledger_op_keeps_model_reason_and_wake(self):
        """A281: the dispatch's ledger op carries the model, its reason and the wake; the inputs do not."""
        actions = run(on_cfg(), [item(51, effort="heavy")])[0]
        got = lead_dispatches(actions)[0]
        self.assertEqual(got["inputs"], {"role": "lead", "reason": "item", "model": "opus"})
        op = tick._compact(got)
        self.assertEqual((op["model"], op["model_reason"], op["wake"]), ("opus", "heavy", "fresh"))

    def test_stale_untrusted_and_old_escalation_ignored(self):
        old = comment("escalate: opus", 500)
        stranger = comment("escalate: opus", 5, author="stranger")
        junk = comment("please escalate: opus soon", 5)
        _, _, st = run(on_cfg(), [item(50, comments=[old])])
        st["lead"]["dispatched_at"] = t(200)  # old escalation predates the last dispatch
        a, _, _ = run(on_cfg(), [item(50, comments=[old]), item(52)], st)
        self.assertEqual(model_of(a), "sonnet")
        for c in (stranger, junk):
            self.assertEqual(model_of(run(on_cfg(), [item(comments=[c])])[0]), "sonnet")

    def test_new_escalation_on_seen_item_once(self):
        c = on_cfg()
        _, _, st = run(c, [item()])
        st["lead"]["dispatched_at"] = t(200)
        self.assertEqual(lead_dispatches(run(c, [item()], st)[0]), [])
        esc = item(comments=[comment("escalate: opus", 100)])
        actions, _, st2 = run(c, [esc], st)
        self.assertEqual(model_of(actions), "opus")
        self.assertEqual(st2["lead"]["dispatched_at"], tick.iso(NOW))
        # The same escalation does not dispatch again once the gap has passed.
        st2["lead"]["dispatched_at"] = t(60)
        st2["lead"]["last_run_at"] = t(50)
        self.assertEqual(lead_dispatches(run(c, [esc], st2)[0]), [])

    def test_escalation_waits_for_gap_and_survives_failed_dispatch(self):
        c = on_cfg()
        _, _, st = run(c, [item()])
        st["lead"]["dispatched_at"] = t(2)  # inside min_gap
        esc = item(comments=[comment("escalate: opus", 1)])
        self.assertEqual(lead_dispatches(run(c, [esc], st)[0]), [])
        st["lead"]["dispatched_at"] = t(200)
        actions, _, st2 = run(c, [esc], st)
        self.assertEqual(model_of(actions), "opus")
        st3 = fail(c, actions, st2)
        self.assertEqual(st3["lead"]["dispatched_at"], t(200))
        self.assertEqual(model_of(run(c, [esc], st3)[0]), "opus")

    def test_pr_item_uses_task_issue_and_pr_labels(self):
        task = issue(60, status="status/in-progress", effort="heavy")
        p = pr(61, 60, labels=["merge:architect"])
        p["labels"] = [NL, "fix-round/1", "fix-round/2"]
        actions, _, _ = tick.decide(snapshot(issues=[task], prs=[p], state={"architect": {"last_run_at": t(60)}}),
                                    on_cfg(), NOW)
        self.assertEqual(model_of(actions), "opus")

    def test_off_path_and_other_roles_have_no_model(self):
        a, _, _ = run(pre_v3_cfg(), [item(effort="heavy")])
        self.assertEqual(lead_dispatches(a), [])
        for x in a:
            if x["op"] == "dispatch":
                self.assertNotIn("model", x["inputs"])
        a, _, _ = run(on_cfg(), [item(60, labels=("needs/architect",))])
        for x in a:
            if x["op"] == "dispatch" and x["inputs"].get("role") != "lead":
                self.assertNotIn("model", x["inputs"])


if __name__ == "__main__":
    unittest.main()
