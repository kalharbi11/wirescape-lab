# SPDX-License-Identifier: GPL-3.0-only
"""W2b (0034 §6.3, §6.4 Pace and Fallback, P13, P16): Tick wakes the hosted Lead behind `lead.enabled`."""
import json
import unittest

from helpers import BOARD, comment, NOW, cfg, flight, issue, ops, pre_v3_cfg, snapshot, t
import tick

NL, NA = "needs/lead", "needs/architect"


def on_cfg(**over) -> dict:
    c = cfg()
    c["lead"] = dict(c["lead"], enabled=True, **over)
    return c


def lead_item(n=50, labels=(NL,), minutes_ago=60, body=None):
    return issue(n, status=None, labels=list(labels), label_since={lb: t(minutes_ago) for lb in labels},
                 body=body if body is not None else f"Decide {n}.")


def lead_dispatches(actions):
    return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "lead"]


def arch_dispatches(actions):
    return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "architect"]


def filler(c):
    """Queued tasks up to `queue_low`, so the Lead's own queue wake (W1 QFILL) stays quiet."""
    return [issue(900 + i, status="status/queued") for i in range(c["queue_low"])]


def run(c, issues=(), state=None, flight_=()):
    """An Architect run an hour ago: no daily or queue wake, the 30-minute gap has passed."""
    state = dict(state or {})
    state.setdefault("architect", {"last_run_at": t(60)})
    return tick.decide(snapshot(issues=list(issues) + filler(c), state=state, flight=list(flight_)), c, NOW)


def fail(c, actions, new_state):
    """What write_board does with a failed dispatch: restore the undo state entries."""
    results = [(a, "HTTP 500" if a["op"] == "dispatch" and a["inputs"].get("role") == "lead" else None)
               for a in actions]
    tick.reconcile_dispatches(None, c, new_state, results)
    return new_state


def stale_claim(ago=120):
    return comment(f"Claimed: builder/claude; {t(ago + 30)}; expires {t(ago - 30)}", ago)


def stale_task(n=70, ago=120):
    return issue(n, status="status/in-progress", comments=[stale_claim(ago)])


class LeadStaleWakeTest(unittest.TestCase):
    def test_stale_only_wakes_once_then_new_state_wakes_again(self):
        c = on_cfg()
        actions, _, new = run(c, [stale_task()])
        self.assertEqual(len(lead_dispatches(actions)), 1)
        again, _, new2 = run(c, [stale_task()], new)
        self.assertEqual(lead_dispatches(again), [])
        # A new claim that expires is a new stale state.
        new["lead"]["dispatched_at"] = t(200)
        actions, _, _ = run(c, [stale_task(ago=90)], new)
        self.assertEqual(len(lead_dispatches(actions)), 1)

    def test_failed_item_wakes(self):
        failed = issue(71, status="status/ready", comments=[comment("Released: dispatch failed; x", 5)])
        self.assertEqual(len(lead_dispatches(run(on_cfg(), [failed])[0])), 1)

    def test_live_claim_does_not_wake(self):
        live = issue(72, status="status/in-progress",
                     comments=[comment(f"Claimed: builder/claude; {t(10)}; expires {t(-30)}", 10)])
        self.assertEqual(lead_dispatches(run(on_cfg(), [live])[0]), [])

    def test_failed_dispatch_keeps_stale_key_unseen(self):
        c = on_cfg()
        actions, _, new = run(c, [stale_task()])
        new = fail(c, actions, new)
        self.assertFalse(any(k.startswith("70:stale:") for k in new["lead"].get("seen") or []))

    def test_disabled_ignores_stale(self):
        actions, _, new = run(pre_v3_cfg(), [stale_task()])
        self.assertEqual(lead_dispatches(actions), [])
        self.assertNotIn("seen", new.get("lead") or {})


class LeadWakeTest(unittest.TestCase):
    def test_disabled_changes_nothing(self):
        cases = [
            ([lead_item()], None, ()),
            ([lead_item(), lead_item(51, labels=(NA,))], None, ()),
            ([lead_item(minutes_ago=5)], {"lead": {"seen": ["x"], "failed_launches": 3}}, ()),
            ([lead_item()], None, [flight("lead item", tick.ARCH_WF)]),
        ]
        for issues, state, fl in cases:
            off = pre_v3_cfg()
            self.assertIs(off["lead"]["enabled"], False)
            without = pre_v3_cfg()
            without.pop("lead")
            a = run(off, issues, state, fl)
            b = run(without, issues, state, fl)
            self.assertEqual(json.dumps(a, sort_keys=True), json.dumps(b, sort_keys=True))
            self.assertEqual(lead_dispatches(a[0]), [])
            self.assertNotIn("**Lead:**", a[1])
            self.assertEqual(a[2].get("lead"), (state or {}).get("lead"))
            self.assertEqual(a[0], run(off, issues, state, fl)[0])

    def test_lead_item_dispatches_lead_run(self):
        c = on_cfg()
        actions, md, st = run(c, [lead_item()])
        got = lead_dispatches(actions)
        self.assertEqual(len(got), 1)
        self.assertEqual(got[0]["workflow"], tick.ARCH_WF)
        self.assertEqual(got[0]["inputs"], {"role": "lead", "reason": "item", "model": "sonnet"})
        self.assertRegex(got[0]["inputs"]["reason"], r"^[a-z_-]{1,20}$")
        self.assertEqual(st["lead"]["dispatched_at"], tick.iso(NOW))
        self.assertEqual(st["lead"]["seen"], [tick.item_key(lead_item())])
        undo = got[0]["undo"]
        self.assertEqual({tuple(e["path"]) for e in undo["state"]},
                         {("lead", "dispatched_at"), ("lead", "seen"), ("lead", "last_dispatch"),
                          ("lead", "failed_launches")})
        self.assertIn("**Lead:** on", md)
        lines = md.splitlines()
        arch = next(i for i, x in enumerate(lines) if x.startswith("**Last Architect run:**"))
        self.assertTrue(lines[arch + 1].startswith("**Lead:** on (0 failed launches); last run "))
        # The Architect is not woken for the Lead's item.
        self.assertEqual(arch_dispatches(actions), [])

    def test_same_item_state_not_redispatched(self):
        c = on_cfg()
        _, _, st = run(c, [lead_item()])
        st["lead"]["dispatched_at"] = t(200)  # gap and lock long gone
        actions, _, st2 = run(c, [lead_item()], st)
        self.assertEqual(lead_dispatches(actions), [])
        # A new state of the same item (a changed body) starts one more run.
        changed = lead_item(body="Decide 50, now with more facts.")
        actions, _, st3 = run(c, [changed], st2)
        self.assertEqual(len(lead_dispatches(actions)), 1)
        self.assertEqual(st3["lead"]["seen"], sorted([tick.item_key(lead_item()), tick.item_key(changed)]))
        # Keys of items no longer open are dropped.
        _, _, st4 = run(c, [], dict(st3, lead=dict(st3["lead"], seen=st3["lead"]["seen"] + ["77:x:needs/lead"])))
        self.assertEqual(st4["lead"]["seen"], [])

    def test_min_gap_and_in_flight_hold(self):
        c = on_cfg()
        new = lead_item(52)
        # Within min_gap_minutes of the last dispatch: hold.
        st = {"lead": {"seen": [], "dispatched_at": t(5), "last_run_at": t(4)}}
        self.assertEqual(lead_dispatches(run(c, [new], st)[0]), [])
        # Gap passed, but the lock holds: no lead run seen since the dispatch, lock_minutes not passed.
        st = {"lead": {"seen": [], "dispatched_at": t(30)}}
        self.assertEqual(lead_dispatches(run(c, [new], st)[0]), [])
        # Lock expired.
        st = {"lead": {"seen": [], "dispatched_at": t(c["lead"]["lock_minutes"] + 1)}}
        self.assertEqual(len(lead_dispatches(run(c, [new], st)[0])), 1)
        # A run was seen after the dispatch: the lock is released, the gap has passed.
        st = {"lead": {"seen": [], "dispatched_at": t(30), "last_run_at": t(25)}}
        self.assertEqual(len(lead_dispatches(run(c, [new], st)[0])), 1)
        # A lead run in flight: hold, and the run is recorded as seen.
        st = {"lead": {"seen": [], "dispatched_at": t(30)}}
        actions, md, st2 = run(c, [new], st, [flight("lead item", tick.ARCH_WF)])
        self.assertEqual(lead_dispatches(actions), [])
        self.assertEqual(st2["lead"]["last_run_at"], tick.iso(NOW))
        # The next tick, run finished: lock released, but the item stays unseen, so it starts once the gap is over.
        actions, _, _ = run(c, [new], st2)
        self.assertEqual(len(lead_dispatches(actions)), 1)

    def test_failed_dispatch_counts_and_falls_back_to_architect(self):
        c = on_cfg()
        first = lead_item(minutes_ago=60)
        actions, _, st = run(c, [first])
        self.assertEqual(len(lead_dispatches(actions)), 1)
        st = fail(c, actions, st)
        self.assertEqual(st["lead"]["failed_launches"], 1)
        self.assertEqual(st["lead"]["seen"], [])
        self.assertNotIn("dispatched_at", st["lead"])
        # Still live after one failure: the Architect ignores the item; Tick tries again.
        actions, md, st = run(c, [first], st)
        self.assertEqual(arch_dispatches(actions), [])
        self.assertEqual(len(lead_dispatches(actions)), 1)
        self.assertIn("**Lead:** on (1 failed launches)", md)
        st = fail(c, actions, st)
        self.assertEqual(st["lead"]["failed_launches"], 2)
        # Two failures: fallback. No lead run; the Architect's L counts the item again (waited 60 > 45 min).
        actions, md, st3 = run(c, [first], st)
        self.assertEqual(lead_dispatches(actions), [])
        self.assertEqual([a["inputs"]["reason"] for a in arch_dispatches(actions)], ["lead"])
        self.assertIn("**Lead:** fallback (2 failed launches)", md)
        # A lead run in flight (started by hand) resets the count: the Lead is live again.
        actions, md, st4 = run(c, [first], st, [flight("lead item", tick.ARCH_WF)])
        self.assertEqual(st4["lead"]["failed_launches"], 0)
        self.assertEqual(arch_dispatches(actions), [])
        self.assertIn("**Lead:** on (0 failed launches)", md)

    def test_architect_ignores_lead_items_while_lead_live(self):
        items = [lead_item(minutes_ago=600)]
        off_actions, _, _ = run(pre_v3_cfg(), items)
        self.assertEqual([a["inputs"]["reason"] for a in arch_dispatches(off_actions)], ["lead"])
        actions, md, st = run(on_cfg(), items)
        self.assertEqual(arch_dispatches(actions), [])
        self.assertNotIn("lead-ready", [lb for a in ops(actions, "add_labels") if a["number"] == BOARD
                                        for lb in a["labels"]])
        # Its sighting history is not the Architect's while the Lead holds it.
        self.assertNotIn(tick.item_key(items[0]), st.get("architect_hist") or {})
        # needs/architect items still wake the Architect.
        both = items + [lead_item(60, labels=(NA,), minutes_ago=600)]
        actions, _, _ = run(on_cfg(), both)
        self.assertEqual(len(arch_dispatches(actions)), 1)

    def test_needs_architect_item_is_not_a_lead_item(self):
        c = on_cfg()
        item = lead_item(53, labels=(NL, NA))
        actions, _, st = run(c, [item])
        self.assertEqual(lead_dispatches(actions), [])
        self.assertEqual((st.get("lead") or {}).get("seen", []), [])
        # It stays the Architect's: counted in A (needs/architect).
        self.assertEqual(len(arch_dispatches(actions)), 1)

    def test_cooldown_or_budget_hold_waits(self):
        c = on_cfg()
        st = {"cooldown": {"since": t(10), "until": tick.iso(NOW).replace("15:00", "18:00")}}
        actions, _, st2 = run(c, [lead_item()], st)
        self.assertEqual(lead_dispatches(actions), [])
        self.assertEqual((st2.get("lead") or {}).get("seen", []), [])


if __name__ == "__main__":
    unittest.main()


class LeadLedgerFoldTest(unittest.TestCase):
    """W2h (P12/P13): a `role: lead` ledger line folds into `state["lead"]` only."""

    @staticmethod
    def line(cid, ago, role, **kw):
        return {"_comment_id": cid, "t": t(ago), "kind": "architect", "role": role, "cost_usd": 1.0, **kw}

    @staticmethod
    def fold(lines, state=None, c=None):
        return tick.decide(snapshot(state=state or {}, ledger=list(lines)), c or pre_v3_cfg(), NOW)[2]

    def test_lead_line_leaves_architect_state_alone(self):
        arch = {"last_run_at": t(300), "dispatched_at": t(2), "seen": ["1:x:"], "missed": True}
        lead = {"dispatched_at": t(10), "seen": ["2:y:"], "failed_launches": 2}
        new = self.fold([self.line(3, 5, "lead", seen=["9:z:"])], {"architect": dict(arch), "lead": lead})
        self.assertEqual(new["architect"], arch)
        self.assertEqual(new.get("architect_hist"), {})
        self.assertEqual(new["lead"], {"last_run_at": t(5), "dispatched_at": None, "seen": ["2:y:"],
                                       "failed_launches": 0})
        self.assertEqual(new["day"]["jobs"], 1)

    def test_order_independent_and_idempotent(self):
        a = self.line(3, 20, "architect", seen=["1:x:"])
        b = self.line(4, 5, "lead")
        start = {"architect": {"dispatched_at": t(40)}, "lead": {"dispatched_at": t(30)}}
        one = self.fold([a, b], json.loads(json.dumps(start)))
        two = self.fold([dict(b, _comment_id=3), dict(a, _comment_id=4)], json.loads(json.dumps(start)))
        for k in ("architect", "lead"):
            self.assertEqual(one[k], two[k])
        self.assertEqual(one["architect"]["last_run_at"], t(20))
        self.assertEqual(one["lead"]["last_run_at"], t(5))
        again = self.fold([b, b], {"lead": {"dispatched_at": t(30)}})
        once = self.fold([b], {"lead": {"dispatched_at": t(30)}})
        self.assertEqual(again["lead"], once["lead"])
        replay = self.fold([b], dict(once, ledger_cursor=0))
        self.assertEqual(replay["lead"], once["lead"])

    def test_later_lead_dispatch_keeps_its_lock(self):
        new = self.fold([self.line(3, 10, "lead")], {"lead": {"dispatched_at": t(2), "last_run_at": t(60)}})
        self.assertEqual(new["lead"]["dispatched_at"], t(2))

    def test_reviewer_and_review_folds_unchanged(self):
        for who in ("reviewer", "review"):
            new = self.fold([self.line(3, 5, who, seen=["1:x:"])], {who: {"dispatched_at": t(60)}})
            self.assertEqual(new[who], {"last_run_at": t(5), "seen": ["1:x:"], "dispatched_at": None})
            self.assertNotIn("lead", new)

    def test_no_lead_lines_no_lead_state(self):
        new = self.fold([self.line(3, 5, "architect", seen=[])])
        self.assertNotIn("lead", new)


class LeadEntryWakeTest(unittest.TestCase):
    """W2i (0034 §8.1 Stage 1a, P13/P16): a role:lead entry wakes the Lead while live, the Architect in fallback."""

    @staticmethod
    def surf_cfg(**over):
        from test_tick_surfaces import INBOX, WA
        c = on_cfg(**over)
        c["surfaces"] = {"enabled": True, "inbox_issue": INBOX, "assessment_issue": WA}
        return c

    @staticmethod
    def go(c, state=None, scan="ok", minutes_ago=50, text="New: handoff role:lead\nplease"):
        from test_tick_surfaces import raw, surf, with_surfaces
        state = dict(state or {})
        state.setdefault("architect", {"last_run_at": t(60)})
        snap = with_surfaces(snapshot(issues=filler(c), state=state), surf([raw(10, text, minutes_ago)], scan=scan))
        return tick.decide(snap, c, NOW)

    def test_live_entry_wakes_lead_once_not_architect(self):
        c = self.surf_cfg()
        actions, _, st = self.go(c)
        self.assertEqual(len(lead_dispatches(actions)), 1)
        self.assertEqual(arch_dispatches(actions), [])
        self.assertEqual([k.split(":")[0] for k in st["lead"]["seen"]], ["IB-10"])
        st["lead"]["dispatched_at"] = t(200)  # gap and lock long gone
        actions, _, st2 = self.go(c, st)
        self.assertEqual(lead_dispatches(actions) + arch_dispatches(actions), [])
        self.assertEqual(st2["lead"]["seen"], st["lead"]["seen"])

    def test_fallback_entry_reaches_architect(self):
        c = self.surf_cfg()
        actions, _, st = self.go(c, {"lead": {"failed_launches": 2}})
        self.assertEqual(lead_dispatches(actions), [])
        self.assertEqual([a["inputs"]["reason"] for a in arch_dispatches(actions)], ["lead"])

    def test_failed_dispatch_puts_key_back(self):
        c = self.surf_cfg()
        actions, _, st = self.go(c)
        st = fail(c, actions, st)
        self.assertEqual(st["lead"]["seen"], [])
        self.assertEqual(st["lead"]["failed_launches"], 1)

    def test_scan_failure_adds_and_drops_nothing(self):
        c = self.surf_cfg()
        actions, _, st = self.go(c, scan="failed: HTTP 502")
        self.assertEqual(lead_dispatches(actions) + arch_dispatches(actions), [])
        _, _, ok = self.go(c)
        key = ok["lead"]["seen"][0]
        actions, _, st = self.go(c, {"lead": {"seen": [key], "dispatched_at": t(200)}}, scan="failed: HTTP 502")
        self.assertEqual(st["lead"]["seen"], [key])
        # a changed entry text is a new key
        _, _, ch = self.go(c, text="New: handoff role:lead\nplease, with more")
        self.assertNotEqual(ch["lead"]["seen"], ok["lead"]["seen"])

    def test_flag_off_unchanged(self):
        from test_tick_surfaces import raw, surf, with_surfaces
        c = pre_v3_cfg()
        c["surfaces"] = {"enabled": True, "inbox_issue": 265, "assessment_issue": 1195}
        snap = with_surfaces(snapshot(state={"architect": {"last_run_at": t(60)}}),
                             surf([raw(10, "New: handoff role:lead\nplease", 50)]))
        actions, _, st = tick.decide(snap, c, NOW)
        self.assertEqual(lead_dispatches(actions), [])
        self.assertEqual([a["inputs"]["reason"] for a in arch_dispatches(actions)], ["lead"])
        self.assertNotIn("lead", st)
