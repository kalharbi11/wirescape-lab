# SPDX-License-Identifier: GPL-3.0-only
"""W2c (0034 §6.3, §3.1, P14): with the Lead live, a green `merge: architect` PR goes to the Lead; the
design record and PRs with unknown changed paths go to the Architect. Off, Tick is unchanged."""
import json
import unittest

from helpers import NOW, cfg, flight, issue, labels_added, ops, pr, pre_v3_cfg, snapshot, t
import tick

NA, NL = "needs/architect", "needs/lead"
HEAD2 = "b" * 40


def on_cfg(**over) -> dict:
    c = cfg()
    c["lead"] = dict(c["lead"], enabled=True, **over)
    return c


def green_pr(n=10, task=1, changed=("docs/notes/x.md",), head=None, labels=()):
    p = pr(n, task, labels=list(labels), **({"head": head} if head else {}))
    if changed is not None:
        p["changed_paths"] = list(changed)
    return p


def run(c, prs, state=None, flight_=()):
    state = dict(state or {})
    state.setdefault("architect", {"last_run_at": t(60)})
    snap = snapshot(issues=[issue(1, "status/review", merge="architect", paths="tools/lab/**")],
                    prs=list(prs), state=state, flight=list(flight_))
    return tick.decide(snap, c, NOW)


def lead_dispatches(actions):
    return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "lead"]


def arch_dispatches(actions):
    return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "architect"]


def lead_keys(c, prs, state=None):
    d = tick._Decider(snapshot(issues=[issue(1, "status/review", merge="architect", paths="tools/lab/**")],
                               prs=list(prs), state=state or {}), c, NOW)
    d.verdicts()
    d.prs_rule(True)
    return sorted(tick.item_key(i) for i in d.lead_items()), d


class RoutingTest(unittest.TestCase):
    def test_lead_off_adds_needs_architect_as_today(self):
        cases = [[green_pr()], [green_pr(changed=None)], [green_pr(changed=("proposals/0034-x.md",))],
                 [green_pr(labels=(NA,))], [green_pr(labels=(NL,))]]
        for prs in cases:
            off = pre_v3_cfg()
            self.assertIs(off["lead"]["enabled"], False)
            without = pre_v3_cfg()
            without.pop("lead")
            a = run(off, json.loads(json.dumps(prs)))
            b = run(without, json.loads(json.dumps(prs)))
            # actions, board text and board state byte-identical with the flag off or absent
            self.assertEqual(json.dumps(a, sort_keys=True), json.dumps(b, sort_keys=True))
            self.assertEqual(lead_dispatches(a[0]), [])
            if NA not in prs[0]["labels"]:
                self.assertIn(NA, labels_added(a[0], 10))
            self.assertIn("Architect approval", a[1])
            self.assertNotIn("Lead approval", a[1])
        # a live-looking lead state changes nothing while the flag is off
        st = {"lead": {"failed_launches": 0, "seen": []}}
        off = pre_v3_cfg()
        a = run(off, [green_pr()], st)
        self.assertIn(NA, labels_added(a[0], 10))
        self.assertEqual(a[2]["lead"], st["lead"])

    def test_lead_live_green_pr_goes_to_lead(self):
        c = on_cfg()
        actions, md, st = run(c, [green_pr()])
        self.assertNotIn(NA, labels_added(actions, 10))
        self.assertEqual(labels_added(actions, 10), [])
        self.assertIn("Lead approval", md)
        keys, _ = lead_keys(c, [green_pr()])
        self.assertEqual(keys, [f"10:{'a' * 40}:"])
        got = lead_dispatches(actions)
        self.assertEqual(len(got), 1)
        self.assertEqual(got[0]["inputs"], {"role": "lead", "reason": "item", "model": "sonnet"})
        self.assertEqual(st["lead"]["seen"], keys)
        self.assertEqual(arch_dispatches(actions), [])
        # merge still waits for the approval
        self.assertEqual(ops(actions, "merge"), [])

    def test_lead_in_fallback_routes_as_today(self):
        c = on_cfg()
        st = {"lead": {"failed_launches": c["lead"]["max_failed_launches"]}}
        actions, md, _ = run(c, [green_pr()], st)
        self.assertIn(NA, labels_added(actions, 10))
        self.assertEqual(lead_dispatches(actions), [])

    def test_design_record_pr_goes_to_architect(self):
        c = on_cfg()
        for path in ("proposals/0034-workflow-v3.md", "docs/workflow/STANDING.md"):
            prs = [green_pr(changed=("docs/notes/x.md", path))]
            actions, md, _ = run(c, prs)
            self.assertIn(NA, labels_added(actions, 10))
            self.assertIn("Architect approval", md)
            self.assertEqual(lead_dispatches(actions), [])
            self.assertEqual(lead_keys(c, prs)[0], [])
        # the configured list wins over snapshot's default
        c2 = on_cfg()
        c2["design_record_paths"] = ["docs/notes/**"]
        self.assertIn(NA, labels_added(run(c2, [green_pr()])[0], 10))

    def test_unknown_changed_paths_go_to_architect(self):
        c = on_cfg()
        prs = [green_pr(changed=None)]
        self.assertNotIn("changed_paths", prs[0])
        actions, md, _ = run(c, prs)
        self.assertIn(NA, labels_added(actions, 10))
        self.assertEqual(lead_dispatches(actions), [])
        self.assertEqual(lead_keys(c, prs)[0], [])

    def test_new_head_is_new_lead_item_state(self):
        c = on_cfg(min_gap_minutes=0)
        keys1, _ = lead_keys(c, [green_pr()])
        keys2, _ = lead_keys(c, [green_pr(head=HEAD2)])
        self.assertNotEqual(keys1, keys2)
        self.assertEqual(keys2, [f"10:{HEAD2}:"])
        # the old head already seen, the lead run done: the same head wakes nothing, a new one wakes the Lead
        st = {"lead": {"seen": keys1, "dispatched_at": t(120), "last_run_at": t(100)}}
        self.assertEqual(lead_dispatches(run(c, [green_pr()], st)[0]), [])
        actions, _, st2 = run(c, [green_pr(head=HEAD2)], st)
        self.assertEqual(len(lead_dispatches(actions)), 1)
        self.assertIn(keys2[0], st2["lead"]["seen"])

    def test_existing_needs_architect_kept(self):
        c = on_cfg()
        actions, md, _ = run(c, [green_pr(labels=(NA,))])
        self.assertEqual([a for a in ops(actions, "remove_label") if a["number"] == 10], [])
        self.assertEqual(labels_added(actions, 10), [])
        self.assertIn("Architect approval", md)
        self.assertEqual(lead_dispatches(actions), [])
        # with a lead run in flight as well
        actions, _, _ = run(c, [green_pr(labels=(NA,))], flight_=[flight("lead item", tick.ARCH_WF)])
        self.assertEqual([a for a in ops(actions, "remove_label") if a["number"] == 10], [])


if __name__ == "__main__":
    unittest.main()
