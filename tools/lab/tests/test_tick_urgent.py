# SPDX-License-Identifier: GPL-3.0-only
"""WH3 (#1384, A243; 0037 §4, §6): the urgent Architect run and the scheduled full review.

`urgent-architect` on the health issue, added by a trusted login, starts the Architect in mode `urgent` on
Tick's next pass, past `architect_wake`, seen keys, the wake gap and the ordinary daily cap; its own cap is
`urgent.max_per_day`. The label stays until a run acknowledges it (`ack_urgent`); without one, Tick tries again
`urgent.retry_minutes` after the run, and after `urgent.max_attempts` it sets `health/critical` and `needs/owner`
and stops. The full review runs every `full_review.every_minutes` since the last one started, while development
is active, whatever the ordinary wake rules say; it waits for a running Architect, and the pause holds it."""
import unittest
from datetime import timedelta
from unittest import mock

from helpers import BOARD, NOW, OWNER, cfg, flight, issue, labels_added, ops, pr, run, snapshot, t
import tick

HI, URG, NA, NO = 1381, "urgent-architect", "needs/architect", "needs/owner"
TODAY = tick.et_date(NOW)


def health_issue(labels=(URG, "health/degraded")):
    return issue(HI, status=None, labels=list(labels), title="Workflow health", body="The central health issue.")


def day(**kw):
    return {"date": TODAY, "jobs": 0, "architect_runs": 0, "reviewer_runs": 0, **kw}


def snap(issues=(), prs=(), state=None, flight_=(), board_labels=(), label_at=10, actor=OWNER, health=True,
         main_date=None):
    st = dict(state or {})
    st.setdefault("architect", {"last_run_at": t(60)})  # no daily or queue wake
    s = snapshot(issues=([health_issue()] if health else []) + list(issues), prs=list(prs), state=st,
                 flight=list(flight_), board_labels=list(board_labels))
    if health and actor is not False:
        s["urgent_label"] = {"number": HI, "at": t(label_at), "actor": actor}
    # load_snapshot always reads for health (WH1); main's head commit is one of those reads
    s["health_reads"] = {"main": {"sha": "m" * 40, "date": main_date}} if main_date is not None else {}
    return s


def decide(s, c=None, now=NOW):
    return tick.decide(s, c or cfg(), now)


def arch(actions, reason=None):
    return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "architect"
            and (reason is None or a["inputs"].get("reason") == reason)]


def fail_dispatch(actions, st):
    """What write_board does when the dispatch call fails: undo its state and its labels."""
    results = [(a, "HTTP 500" if a["op"] == "dispatch" else None) for a in actions]

    class GH:
        def get(self, path, **kw):
            return []

        def post(self, path, body=None):
            return {}

        def delete(self, path):
            return None
    with mock.patch.object(tick.ledger, "append"):
        tick.reconcile_dispatches(GH(), cfg(), st, results)
    return st


def ended(st, minutes_ago, now=NOW):
    """architect_apply at the end of a run: last_run_at, dispatched_at cleared (the lock label goes too)."""
    st = dict(st)
    st["architect"] = {**st["architect"], "last_run_at": tick.iso(now - timedelta(minutes=minutes_ago)),
                       "dispatched_at": None}
    return st


def urgent_run(run_id, minutes_ago=3, now=NOW, status="in_progress"):
    """An urgent Architect run in flight, by Tick or by agent-health.yml (WH6): both are titled `architect urgent`."""
    return {"workflow": tick.ARCH_WF, "display_title": "architect urgent", "status": status,
            "created_at": tick.iso(now - timedelta(minutes=minutes_ago)), "id": run_id}


def urgent_line(run_id, ended_at, comment_id=1):
    """architect_apply's ledger line at the end of an urgent run."""
    return {"kind": "architect", "role": "architect", "reason": "urgent", "run": str(run_id), "outcome": "ok",
            "t": tick.iso(ended_at), "_comment_id": comment_id, "_created_at": tick.iso(ended_at), "seen": []}


def log(*minutes_ago):
    return [{"key": f"r{i}", "at": t(m)} for i, m in enumerate(minutes_ago)]


class UrgentTest(unittest.TestCase):
    def test_urgent_right_after_an_ordinary_run_with_no_needs_architect(self):
        # An ordinary run ended a minute ago, the ordinary daily cap is spent, and no item waits for the Architect.
        st = {"architect": {"last_run_at": t(1), "dispatched_at": None}, "day": day(architect_runs=24)}
        actions, _, _ = decide(snap(state=st) | {"urgent_label": None})
        self.assertEqual(arch(actions), [])  # who added the label is not known: the ordinary rules hold
        actions, md, after = decide(snap(state=st))
        self.assertEqual([a["inputs"] for a in arch(actions)], [{"role": "architect", "reason": "urgent"}])
        self.assertIn("architect-ready", labels_added(actions, BOARD))
        self.assertEqual(after["architect"]["mode"], "urgent")
        self.assertEqual(after["architect"]["dispatched_at"], tick.iso(NOW))
        self.assertEqual(after["urgent"], {"label_at": t(10), "runs": [], "last_at": tick.iso(NOW),
                                           "sent": tick.iso(NOW)})
        self.assertEqual(after["day"]["architect_runs"], 24)  # its own cap, not the ordinary one
        self.assertNotIn("urgent_runs", after["day"])
        self.assertNotIn({"op": "remove_label", "number": HI, "label": URG}, actions)  # dispatch does not consume it
        self.assertIn("Urgent Architect", md)

    def test_only_a_trusted_login_starts_it(self):
        for actor in ("stranger", None):
            actions, _, after = decide(snap(actor=actor))
            self.assertEqual(arch(actions), [], actor)
            self.assertNotIn("urgent", after)
        got = snap()
        got["urgent_label"] = {"number": HI, "error": "HTTP 502"}
        actions, _, _ = decide(got)
        self.assertEqual(arch(actions), [])

    def test_no_label_no_urgent_run_and_the_episode_is_forgotten(self):
        st = {"urgent": {"label_at": t(30), "runs": ["1"], "last_at": t(20)}}
        actions, _, after = decide(snap(state=st, health=False))
        self.assertEqual(arch(actions), [])
        self.assertNotIn("urgent", after)
        actions, _, after = decide(snapshot(issues=[health_issue(labels=("health/recovering",))],
                                            state={"architect": {"last_run_at": t(60)}, **st}))
        self.assertEqual(arch(actions), [])
        self.assertNotIn("urgent", after)

    def test_waits_while_an_architect_job_runs(self):
        actions, _, after = decide(snap(flight_=[flight("architect batch", tick.ARCH_WF)]))
        self.assertEqual(arch(actions), [])
        self.assertEqual(after["urgent"]["runs"], [])
        locked = {"architect": {"last_run_at": t(60), "dispatched_at": t(3)}}
        actions, _, _ = decide(snap(state=locked, board_labels=["architect-ready"]))
        self.assertEqual(arch(actions), [])
        actions, _, _ = decide(snap(state=after))  # the job ended: served now
        self.assertEqual(len(arch(actions, "urgent")), 1)

    def test_pause_budget_hold_and_the_shared_cap(self):
        actions, _, _ = decide(snap(board_labels=["agents/paused"]))
        self.assertEqual(arch(actions), [])
        c = cfg()
        c["weekly_token_cap"] = 10
        actions, _, _ = decide(snap(state={"week": {"start": tick.week_start(NOW), "tokens": 11}}), c)
        self.assertEqual(arch(actions), [])
        cap = cfg()["urgent"]["max_per_day"]
        # Six urgent runs started in the last 24 h, by either path (some before this label): the cap holds.
        actions, _, _ = decide(snap(state={"urgent_runs": log(*[60 * i + 30 for i in range(cap)])}))
        self.assertEqual(arch(actions), [])
        actions, _, after = decide(snap(state={"urgent_runs": log(*[60 * i + 30 for i in range(cap - 1)], 25 * 60)}))
        self.assertEqual(len(arch(actions, "urgent")), 1)
        self.assertEqual(len(after["urgent_runs"]), cap - 1)  # the one older than 24 h is dropped

    def test_a_run_started_by_agent_health_is_an_attempt_and_counts_against_the_cap(self):
        actions, _, st = decide(snap(flight_=[urgent_run(900, 3)]))
        self.assertEqual(arch(actions), [])  # an Architect runs: Tick waits
        self.assertEqual(st["urgent"]["runs"], ["900"])
        self.assertEqual(st["urgent_runs"], [{"key": "900", "at": t(3)}])
        later = NOW + timedelta(minutes=30)
        st = ended(st, 10, later)
        s = snap(state=st)
        s["ledger"] = [urgent_line(900, later - timedelta(minutes=10))]
        actions, _, st = decide(s, now=later)  # its ledger line is the same run
        self.assertEqual(st["urgent"]["runs"], ["900"])
        self.assertEqual(len(st["urgent_runs"]), 1)
        self.assertEqual(arch(actions), [])  # 10 min after it ended: not yet
        actions, _, st = decide(snap(state=st), now=later + timedelta(minutes=6))
        self.assertEqual(len(arch(actions, "urgent")), 1)
        # A run that ended before Tick saw it in flight still counts once, by its ledger line.
        s = snap(state=ended(st, 1, later + timedelta(minutes=40)))
        s["ledger"] = [urgent_line(901, later + timedelta(minutes=39), 2)]
        _, _, st = decide(s, now=later + timedelta(minutes=40))
        self.assertEqual(st["urgent"]["runs"], ["900", "901"])
        self.assertNotIn("sent", st["urgent"])  # Tick's own dispatch has started

    def test_label_kept_across_a_failed_dispatch_and_a_run_without_ack(self):
        actions, _, st = decide(snap())
        self.assertEqual(len(arch(actions, "urgent")), 1)
        st = fail_dispatch(actions, st)  # the dispatch call failed: nothing counted, nothing to wait for
        self.assertEqual(st["urgent"], {"label_at": t(10), "runs": []})
        self.assertNotIn("mode", st["architect"])
        actions, _, st = decide(snap(state=st))  # the next pass tries again; the label is still there
        self.assertEqual(len(arch(actions, "urgent")), 1)
        soon = NOW + timedelta(minutes=5)
        actions, _, st = decide(snap(state=st, flight_=[urgent_run(501, 4, soon)]), now=soon)
        self.assertEqual(arch(actions), [])
        self.assertEqual(st["urgent"]["runs"], ["501"])  # attempt 1
        # The run ended 25 minutes after its dispatch with no ack: the label stays, Tick waits out the retry time.
        later = NOW + timedelta(minutes=30)
        st = ended(st, 5, later)
        actions, _, st2 = decide(snap(state=st), now=later)
        self.assertEqual(arch(actions), [])
        self.assertNotIn("mode", st2["architect"])  # the run is over: its mode is cleared
        actions, _, st3 = decide(snap(state=st), now=later + timedelta(minutes=11))
        self.assertEqual(len(arch(actions, "urgent")), 1)
        self.assertNotIn({"op": "remove_label", "number": HI, "label": URG}, actions)

    def test_three_unacknowledged_attempts_end_in_critical_and_needs_owner(self):
        st = {"urgent": {"label_at": t(100), "runs": ["1", "2", "3"], "last_at": t(60)}}
        st = ended({"architect": {"last_run_at": t(60)}, **st}, 20)
        actions, md, after = decide(snap(state=st, label_at=100))
        self.assertEqual(arch(actions), [])
        self.assertIn({"op": "remove_label", "number": HI, "label": "health/degraded"}, actions)
        self.assertEqual(labels_added(actions, HI), ["health/critical", NO])
        notes = [a["body"] for a in ops(actions, "comment") if a["number"] == HI]
        self.assertTrue(notes and "3 attempts" in notes[0], notes)
        self.assertTrue(after["urgent"].get("stopped"))
        self.assertIn("stopped after 3 attempts", md)
        # Stopped: no more urgent runs while the label stays, and no second comment.
        s = snap(state=after, label_at=100)
        s["issues"][0]["labels"] = [URG, "health/critical", NO]
        actions, _, again = decide(s, now=NOW + timedelta(hours=1))
        self.assertEqual(arch(actions, "urgent"), [])
        self.assertEqual([a for a in ops(actions, "comment") if a["number"] == HI], [])
        # Removed and added again later: a new episode with its own attempts.
        actions, _, fresh = decide(snap(state=again, label_at=-50), now=NOW + timedelta(hours=1))
        self.assertEqual(len(arch(actions, "urgent")), 1)
        self.assertEqual(fresh["urgent"]["runs"], [])

    def test_third_attempt_still_waits_for_its_run_before_escalating(self):
        st = {"architect": {"last_run_at": t(60), "dispatched_at": t(2)},
              "urgent": {"label_at": t(100), "runs": ["1", "2", "3"], "last_at": t(2)}}
        actions, _, after = decide(snap(state=st, board_labels=["architect-ready"], label_at=100))
        self.assertEqual(labels_added(actions, HI), [])
        self.assertFalse(after["urgent"].get("stopped"))


class FullReviewTest(unittest.TestCase):
    def active(self):
        return [issue(20, "status/ready", paths="host/x/**")]

    def test_a284_no_full_review_when_nothing_changed_since_the_last(self):
        st = {"full_review": {"last_at": t(181), "sig": ["T20"]}}
        actions, _, after = decide(snap(issues=self.active(), state=st, health=False), cfg())
        self.assertEqual(arch(actions, "full-review"), [])
        self.assertEqual(after["full_review"]["last_at"], t(181))
        st = {"full_review": {"last_at": t(181), "sig": []}}  # task 20 is new since the last full review
        actions, _, after = decide(snap(issues=self.active(), state=st, health=False), cfg())
        self.assertEqual(len(arch(actions, "full-review")), 1)
        self.assertEqual(after["full_review"]["sig"], ["T20"])

    def test_due_right_after_an_ordinary_run_is_dispatched(self):
        st = {"architect": {"last_run_at": t(2), "dispatched_at": None}, "day": day(architect_runs=24),
              "full_review": {"last_at": t(181)}}
        c = cfg()
        actions, _, after = decide(snap(issues=self.active(), state=st, health=False), c)
        self.assertEqual([a["inputs"] for a in arch(actions)], [{"role": "architect", "reason": "full-review"}])
        self.assertIn("architect-ready", labels_added(actions, BOARD))
        self.assertEqual(after["architect"]["mode"], "full-review")
        self.assertEqual(after["full_review"]["last_at"], tick.iso(NOW))
        self.assertEqual(after["day"]["full_review_runs"], 1)
        self.assertEqual(after["day"]["architect_runs"], 24)
        st["full_review"] = {"last_at": t(170)}  # not yet 180 min since the last one started
        actions, _, _ = decide(snap(issues=self.active(), state=st, health=False), c)
        self.assertEqual(arch(actions), [])

    def test_due_while_an_architect_runs_is_served_when_it_ends(self):
        st = {"full_review": {"last_at": t(200)}}
        running = [flight("architect batch", tick.ARCH_WF)]
        actions, _, after = decide(snap(issues=self.active(), state=st, flight_=running, health=False))
        self.assertEqual(arch(actions), [])
        self.assertEqual(after["full_review"]["last_at"], t(200))  # kept, still due
        actions, _, after = decide(snap(issues=self.active(), state=after, health=False))
        self.assertEqual(len(arch(actions, "full-review")), 1)

    def test_owner_pause_suppresses_it(self):
        st = {"full_review": {"last_at": t(400)}}
        actions, _, after = decide(snap(issues=self.active(), state=st, health=False, board_labels=["agents/paused"]))
        self.assertEqual(arch(actions), [])
        self.assertEqual(after["full_review"]["last_at"], t(400))

    def test_cap_holds(self):
        c = cfg()
        cap = c["full_review"]["max_per_day"]
        st = {"full_review": {"last_at": t(400)}, "day": day(full_review_runs=cap)}
        actions, _, _ = decide(snap(issues=self.active(), state=st, health=False), c)
        self.assertEqual(arch(actions), [])
        st["day"] = day(full_review_runs=cap - 1)
        actions, _, _ = decide(snap(issues=self.active(), state=st, health=False), c)
        self.assertEqual(len(arch(actions, "full-review")), 1)

    def test_only_while_development_is_active(self):
        st = {"full_review": {"last_at": t(400)}}
        actions, _, _ = decide(snap(state=st, health=False))
        self.assertEqual(arch(actions), [])  # nothing open, no merge read
        actions, _, _ = decide(snap(state=st, health=False, main_date=t(60)))
        self.assertEqual(len(arch(actions, "full-review")), 1)  # a merge in the last 24 h
        actions, _, _ = decide(snap(state=st, health=False, main_date=t(25 * 60)))
        self.assertEqual(arch(actions), [])
        actions, _, _ = decide(snap(state=st, health=False, prs=[pr(40, 20, runs=[run(status="in_progress")])]))
        self.assertEqual(len(arch(actions, "full-review")), 1)  # an open task PR
        actions, _, _ = decide(snap(issues=[issue(21, "status/queued")], state=st, health=False))
        self.assertEqual(len(arch(actions, "full-review")), 1)

    def test_first_pass_starts_the_clock(self):
        actions, _, after = decide(snap(issues=self.active(), health=False))
        self.assertEqual(arch(actions), [])
        self.assertEqual(after["full_review"], {"since": tick.iso(NOW)})
        actions, _, _ = decide(snap(issues=self.active(), state=after, health=False), now=NOW + timedelta(minutes=181))
        self.assertEqual(len(arch(actions, "full-review")), 1)

    def test_a_snapshot_without_health_reads_starts_no_clock(self):
        s = snap(issues=self.active(), state={"full_review": {"last_at": t(400)}}, health=False)
        del s["health_reads"]  # hand-made (load_snapshot always has them): as health_pass, no full review
        actions, _, after = decide(s)
        self.assertEqual(arch(actions), [])
        self.assertEqual(after["full_review"], {"last_at": t(400)})
        s = snap(issues=self.active(), health=False)
        del s["health_reads"]
        self.assertNotIn("full_review", decide(s)[2])

    def test_urgent_goes_first(self):
        st = {"full_review": {"last_at": t(400)}}
        actions, _, after = decide(snap(issues=self.active(), state=st))
        self.assertEqual([a["inputs"]["reason"] for a in arch(actions)], ["urgent"])
        self.assertEqual(after["full_review"]["last_at"], t(400))  # still due: served after the urgent run

    def test_failed_dispatch_keeps_it_due(self):
        st = {"full_review": {"last_at": t(400)}}
        actions, _, after = decide(snap(issues=self.active(), state=st, health=False))
        after = fail_dispatch(actions, after)
        self.assertEqual(after["full_review"]["last_at"], t(400))
        self.assertNotIn("full_review_runs", after["day"])
        self.assertNotIn("mode", after["architect"])


class OrdinaryWakeUnchangedTest(unittest.TestCase):
    """With no urgency and no full review due, architect_wake decides exactly as without WH3."""

    CASES = {
        "batch": dict(issues=[issue(50, None, labels=[NA], body="a"), issue(51, None, labels=[NA], body="b")]),
        "waited": dict(issues=[issue(50, None, labels=[NA], label_since={NA: t(50)}, body="a")]),
        "gap held": dict(issues=[issue(50, None, labels=[NA], body="a"), issue(51, None, labels=[NA], body="b")],
                         state={"architect": {"last_run_at": t(5)}}),
        "cap": dict(issues=[issue(50, None, labels=[NA], body="a"), issue(51, None, labels=[NA], body="b")],
                    state={"day": day(architect_runs=24)}),
        "locked": dict(issues=[issue(50, None, labels=[NA], body="a"), issue(51, None, labels=[NA], body="b")],
                       state={"architect": {"last_run_at": t(60), "dispatched_at": t(10)}},
                       board_labels=["architect-ready"]),
        "stale lock": dict(issues=[issue(50, None, labels=[NA], body="a")],
                           state={"architect": {"last_run_at": t(600), "dispatched_at": t(500)}},
                           board_labels=["architect-ready"]),
        "daily": dict(issues=[issue(20, "status/ready", paths="host/x/**")],
                      state={"architect": {"last_run_at": t(25 * 60)}}),
        "running": dict(issues=[issue(50, None, labels=[NA], body="a"), issue(51, None, labels=[NA], body="b")],
                        flight_=[flight("architect batch", tick.ARCH_WF)]),
        "seen": dict(issues=[issue(50, None, labels=[NA], body="a")],
                     state={"architect_hist": {tick.item_key({"number": 50, "body": "a", "labels": [NA]}):
                                               {"first": t(30), "last": t(30)}}}),
        "quiet": dict(issues=[issue(20, "status/ready", paths="host/x/**")]),
        "no work": dict(),
    }

    def run_case(self, case, label=False, full_review=None, off=False):
        kw = dict(self.CASES[case])
        st = dict(kw.pop("state", {}))
        st.setdefault("architect", {"last_run_at": t(60)})
        if full_review is not None:
            st["full_review"] = full_review
        s = snap(state=st, health=label, **kw)
        if off:
            with mock.patch.object(tick._Decider, "architect_modes", lambda self, hold, cool: None):
                return decide(s)
        return decide(s)

    def test_decisions_match_with_neither_due(self):
        for case in self.CASES:
            for fr in (None, {"since": t(10)}, {"last_at": t(100)}):
                with self.subTest(case=case, full_review=fr):
                    base, _, before = self.run_case(case, full_review=fr, off=True)
                    got, _, after = self.run_case(case, full_review=fr)
                    def keep(acts):
                        return [a for a in acts if a["op"] in ("dispatch", "add_labels", "remove_label")]
                    self.assertEqual(keep(got), keep(base))
                    self.assertEqual(after.get("architect"), before.get("architect"))
                    self.assertEqual(after.get("day"), before.get("day"))
                    self.assertEqual(after.get("architect_hist"), before.get("architect_hist"))


class GraphQL:
    """A fake client for `_urgent_read`: `nodes` are the issue's label events, oldest first; it answers the query's
    `last: 100` as GitHub does, or with `answer` as given. It has no REST reads: a read of every event would fail."""
    repo = "o/r"

    def __init__(self, nodes=(), answer=None, error=None):
        self.nodes, self.answer, self.error, self.calls = list(nodes), answer, error, []

    def post(self, path, body=None):
        self.calls.append((path, body))
        if self.error:
            raise self.error
        if self.answer is not None:
            return self.answer
        assert path == "/graphql" and "last: 100" in body["query"] and body["variables"] == {
            "owner": "o", "name": "r", "number": HI}
        return {"data": {"repository": {"issue": {"timelineItems": {"nodes": self.nodes[-100:]}}}}}

    def get_all(self, path, **kw):
        raise AssertionError("no full read of the events: " + path)

    get = get_all


def labeled(name, minutes_ago, login=OWNER, kind="User"):
    return {"createdAt": t(minutes_ago), "label": {"name": name}, "actor": {"__typename": kind, "login": login}}


class UrgentReadTest(unittest.TestCase):
    """Review Low 1 on #1399: read only the newest label events of #1381, and never raise into Tick."""

    def read(self, gh, labels=(URG,)):
        return tick._urgent_read(gh, cfg(), [{"number": HI, "labels": list(labels)}, {"number": 5, "labels": []}])

    def test_the_newest_label_event_in_one_request(self):
        gh = GraphQL([labeled(URG, 300, "x"), labeled("health/degraded", 200), labeled(URG, 50),
                      labeled("health/critical", 40, "lab-app", "Bot")])
        self.assertEqual(self.read(gh), {"number": HI, "at": t(50), "actor": OWNER})
        self.assertEqual(len(gh.calls), 1)
        gh = GraphQL([labeled(URG, 50, "lab-app", "Bot")])
        self.assertEqual(self.read(gh)["actor"], "lab-app[bot]")  # GraphQL names an App without `[bot]`

    def test_no_label_no_read(self):
        gh = GraphQL()
        self.assertIsNone(self.read(gh, labels=("health/stable",)))
        self.assertEqual(gh.calls, [])

    def test_more_than_a_thousand_events(self):
        old = [labeled("health/degraded" if k % 2 else "health/stable", 2000 - k) for k in range(1500)]
        gh = GraphQL(old[:1450] + [labeled(URG, 550.5)] + old[1450:])  # among the newest 100 of 1501
        self.assertEqual(self.read(gh), {"number": HI, "at": t(550.5), "actor": OWNER})
        self.assertEqual(len(gh.calls), 1)
        gh = GraphQL([labeled(URG, 3000)] + old)  # the label's event is older than the newest 100
        got = self.read(gh)
        self.assertEqual(set(got), {"number", "error"})
        self.assertIn("newest 100", got["error"])

    def test_malformed_answers_and_failures_are_unknown(self):
        good = labeled(URG, 50)
        answers = [None, [], "x", {"data": None, "errors": [{"type": "FORBIDDEN"}]}, {"data": {"repository": None}},
                   {"data": {"repository": {"issue": {"timelineItems": {"nodes": "x"}}}}}]
        cases = [GraphQL(answer=a) for a in answers]
        cases += [GraphQL([good, "not an event"]), GraphQL([good, None]), GraphQL([{**good, "label": "x"}]),
                  GraphQL([{**good, "actor": ["x"]}]), GraphQL([{**good, "createdAt": 5}]),
                  GraphQL(error=tick.ghmod.GitHubError(502, "x")), GraphQL(error=ValueError("bad json")),
                  GraphQL(error=KeyError("x"))]
        for gh in cases:
            got = self.read(gh)
            self.assertEqual(set(got), {"number", "error"}, gh.answer)
            self.assertEqual(got["number"], HI)

    def test_an_unknown_read_starts_nothing_and_says_so_on_the_board(self):
        s = snap()
        s["urgent_label"] = {"number": HI, "error": "malformed answer"}
        actions, body, after = decide(s)
        self.assertEqual(arch(actions), [])
        self.assertTrue(any(a["op"] == "note" and "unknown" in a["text"] for a in actions))
        self.assertIn("**Urgent Architect:** unknown", body)
        self.assertNotIn("urgent", after)


if __name__ == "__main__":
    unittest.main()
