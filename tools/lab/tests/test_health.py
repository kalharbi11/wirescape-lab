# SPDX-License-Identifier: GPL-3.0-only
"""WH1 (#1382, A243, proposals/0037 §2): the 0-token health observer Tick runs on every pass.

The replays feed a Tick snapshot fixture (fixtures/health/) to `tick.decide` pass after pass, apply Tick's own
actions between passes, and read the `health` record Tick keeps in lab-state and its one board line."""
import contextlib
import copy
import io
import json
import os
import re
import subprocess
import unittest
from datetime import timedelta
from typing import ClassVar
from unittest import mock

import health
import helpers as H
import tick

FIX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixtures", "health")
STALL_REDS = [1345, 1352, 1354, 1363, 1371]
TRUST_LINE = "must-pass: trust configuration missing (OWNER_LOGIN / APP_SLUG not set); nothing run"


def fixture(name: str) -> dict:
    with open(os.path.join(FIX, f"{name}.json"), encoding="utf-8") as f:
        return json.load(f)


def replay(snap: dict, passes, cfg=None):
    """Run Tick at each time, applying its actions in between. Returns [(time, health, board md)]."""
    snap, cfg, out = copy.deepcopy(snap), cfg or H.cfg(), []
    for at in passes:
        actions, md, new = tick.decide(copy.deepcopy(snap), cfg, tick.ts(at))
        out.append((at, new["health"], md))
        snap = H.apply_to_snapshot(snap, actions, new, md)
    return out


def every(start: str, minutes: int, count: int) -> list[str]:
    t0 = tick.ts(start)
    return [tick.iso(t0 + timedelta(minutes=minutes * k)) for k in range(count)]


def by_sign(h: dict, sign: str) -> list[dict]:
    return [i for i in h["incidents"] if i["sign"] == sign]


def health_lines(md: str) -> list[str]:
    return [ln for ln in md.splitlines() if ln.startswith("**Health:**")]


class StallReplayTest(unittest.TestCase):
    """2026-12-03 16:57 to 2026-12-04 00:00 ET: nobody saw one cause behind the five reds."""

    def setUp(self):
        self.fx = fixture("stall_2026-12-03")
        self.runs = replay(self.fx["snapshot"], self.fx["passes"])

    def test_stall_is_degraded_or_worse(self):
        _, h, md = self.runs[-1]
        self.assertIn(h["state"], ("degraded", "critical"))
        self.assertEqual(h["state"], "critical")
        self.assertEqual(len(health_lines(md)), 1)
        self.assertIn("critical", health_lines(md)[0])

    def test_five_must_pass_reds_are_one_incident(self):
        _, h, _ = self.runs[-1]
        reds = by_sign(h, "shared-red")
        self.assertEqual(len(reds), 1)
        self.assertEqual(reds[0]["items"], STALL_REDS)
        self.assertEqual(reds[0]["severity"], "critical")
        self.assertIn("Lab CI / must-pass", reds[0]["detail"])
        self.assertIn(TRUST_LINE, reds[0]["detail"])
        # the stuck list's items are the same PRs: folded into the incident, not five more
        self.assertEqual(by_sign(h, "stuck"), [])

    def test_lead_loop_idle_and_pending_verdict_are_seen(self):
        _, h, _ = self.runs[-1]
        loop = by_sign(h, "loop")
        self.assertEqual([(i["key"], i["severity"]) for i in loop], [("loop:lead", "moderate")])
        self.assertEqual(loop[0]["items"], [1345, 1352, 1354, 1359])
        self.assertEqual([i["severity"] for i in by_sign(h, "idle")], ["weak"])
        self.assertEqual(by_sign(h, "stale-verdict")[0]["items"], [1375])
        self.assertEqual(by_sign(h, "owner-wait")[0]["items"], [1352, 1371])
        self.assertEqual(by_sign(h, "no-merge")[0]["severity"], "weak")
        self.assertEqual(by_sign(h, "review-wait")[0]["items"], [1359])
        self.assertTrue(all(i["counted"] for i in h["incidents"]))
        self.assertEqual(by_sign(h, "unknown"), [])
        self.assertEqual(by_sign(h, "missed-dispatch"), [])

    def test_persistence_critical_at_once_others_after_twenty_minutes(self):
        (_, h1, _), (_, h2, _), (_, h3, _) = self.runs[:3]  # 21:20, 21:30, 21:40
        self.assertEqual(h1["state"], "critical")  # the five reds count at once
        self.assertTrue(by_sign(h1, "shared-red")[0]["counted"])
        self.assertFalse(by_sign(h1, "loop")[0]["counted"])
        self.assertFalse(by_sign(h2, "loop")[0]["counted"])
        self.assertTrue(by_sign(h3, "loop")[0]["counted"])
        self.assertEqual(by_sign(h3, "loop")[0]["first_seen"], "2026-12-03T21:20:00Z")
        # idle needs 60 min of idle builders before it is a sign at all
        self.assertEqual(by_sign(h1, "idle"), [])
        self.assertEqual(h1["watch"]["idle"], "2026-12-03T21:20:00Z")

    def test_without_the_shared_red_the_rest_is_still_degraded(self):
        snap = copy.deepcopy(self.fx["snapshot"])
        snap["health_reads"]["reds"] = {}
        _, h, _ = replay(snap, self.fx["passes"])[-1]
        self.assertEqual(by_sign(h, "shared-red"), [])
        self.assertIn(h["state"], ("degraded", "critical"))

    def test_stored_record_fits_the_board(self):
        _, h, md = self.runs[-1]
        self.assertLess(len(json.dumps(h)), 8000)
        self.assertLessEqual(len(health_lines(md)[0]), 400)
        self.assertNotIn("@", health_lines(md)[0])


class HealthyReplayTest(unittest.TestCase):
    def test_healthy_hour_is_stable(self):
        fx = fixture("healthy")
        runs = replay(fx["snapshot"], fx["passes"])
        for _, h, md in runs:
            self.assertEqual(h["state"], "stable")
            self.assertEqual(h["incidents"], [])
            self.assertEqual(health_lines(md), ["**Health:** stable (suggested)"])


class OwnerPauseTest(unittest.TestCase):
    """An owner pause suppresses `idle` and `no-merge`: nothing is expected to start or merge."""

    def quiet_snapshot(self, paused: bool) -> dict:
        snap = copy.deepcopy(fixture("healthy")["snapshot"])
        snap["runs_in_flight"] = []  # no builder runs, and nothing can start
        for i in snap["issues"]:
            if "status/in-progress" in i["labels"]:
                i["labels"] = ["status/blocked"]
        snap["health_reads"]["main"]["date"] = "2026-12-03T02:00:00Z"  # 13 h before the first pass
        snap["board"]["labels"] = ["agents/paused"] if paused else []
        return snap

    def test_without_pause_idle_and_no_merge_count(self):
        _, h, _ = replay(self.quiet_snapshot(False), every("2026-12-03T15:30:00Z", 10, 11))[-1]
        self.assertEqual([i["severity"] for i in by_sign(h, "no-merge")], ["moderate"])
        self.assertEqual([i["severity"] for i in by_sign(h, "idle")], ["weak"])
        self.assertEqual(h["state"], "degraded")

    def test_owner_pause_suppresses_idle_and_no_merge(self):
        runs = replay(self.quiet_snapshot(True), every("2026-12-03T15:30:00Z", 10, 11))
        for _, h, md in runs:
            self.assertEqual(by_sign(h, "idle"), [])
            self.assertEqual(by_sign(h, "no-merge"), [])
            self.assertNotIn("idle", h.get("watch", {}))
            self.assertEqual(h["state"], "stable")
            self.assertEqual(len(health_lines(md)), 1)


class FailedReadTest(unittest.TestCase):
    """A read that failed is `unknown`, never healthy."""

    def test_failed_main_read_is_unknown(self):
        snap = copy.deepcopy(fixture("healthy")["snapshot"])
        snap["health_reads"]["main"] = None
        snap["health_reads"]["failed"] = ["main: HTTP 502"]
        _, h, md = replay(snap, ["2026-12-03T15:30:00Z"])[-1]
        self.assertEqual(h["state"], "unknown")
        self.assertEqual([i["key"] for i in by_sign(h, "unknown")], ["unknown:main"])
        self.assertIn("unknown", health_lines(md)[0])

    def test_missing_stuck_list_is_unknown(self):
        snap = copy.deepcopy(fixture("healthy")["snapshot"])
        snap["board_comments"] = []
        _, h, _ = replay(snap, ["2026-12-03T15:30:00Z"])[-1]
        self.assertEqual(h["state"], "unknown")
        self.assertEqual([i["key"] for i in by_sign(h, "unknown")], ["unknown:stuck"])

    def test_snapshot_not_read_for_health_gets_no_record(self):
        # load_snapshot always reads for health (health.read never raises); a hand-made snapshot that was not
        # read for it gets no health record and no board line, rather than a guess.
        snap = copy.deepcopy(fixture("healthy")["snapshot"])
        del snap["health_reads"]
        _, md, new = tick.decide(snap, H.cfg(), tick.ts("2026-12-03T15:30:00Z"))
        self.assertNotIn("health", new)
        self.assertEqual(health_lines(md), [])
        # health.collect itself, given such a snapshot, reports unknown
        got = health.collect(snap, {}, {}, {}, H.cfg(), tick.ts("2026-12-03T15:30:00Z"))
        self.assertIn("unknown:reads", [x["key"] for x in got["signs"]])

    def test_unknown_does_not_hide_a_worse_state(self):
        snap = copy.deepcopy(fixture("stall_2026-12-03")["snapshot"])
        snap["health_reads"]["failed"] = ["reds: #1375 Lab CI: HTTP 500"]
        _, h, _ = replay(snap, ["2026-12-03T21:20:00Z"])[-1]
        self.assertEqual(h["state"], "critical")
        self.assertEqual([i["key"] for i in by_sign(h, "unknown")], ["unknown:reds"])

    def test_a_failing_sign_reader_is_unknown_and_the_rest_still_run(self):
        snap = fixture("stall_2026-12-03")["snapshot"]
        with mock.patch.object(health, "_loop", side_effect=RuntimeError("boom")):
            _, h, _ = replay(snap, ["2026-12-03T21:20:00Z"])[-1]
        self.assertEqual([i["key"] for i in by_sign(h, "unknown")], ["unknown:loop"])
        self.assertEqual(len(by_sign(h, "shared-red")), 1)

    def test_a_failing_reader_keeps_what_it_showed_before(self):
        fx = fixture("stall_2026-12-03")
        _, h, _ = replay(fx["snapshot"], fx["passes"][:3])[-1]  # 21:40: the Lead loop counts
        snap = copy.deepcopy(fx["snapshot"])
        st = tick.read_state(snap["board"]["body"])
        st["health"] = h
        snap["board"]["body"] = tick.render_body("## Agents board", st)
        with mock.patch.object(health, "_loop", side_effect=RuntimeError("boom")):
            _, h2, _ = replay(snap, ["2026-12-03T21:50:00Z"])[-1]
        self.assertEqual(by_sign(h2, "loop"), by_sign(h, "loop"))
        snap2 = copy.deepcopy(snap)
        snap2["health_reads"] = {"main": None, "reds": {}, "cache": {}, "failed": ["reads: HTTP 502"]}
        _, h3, _ = replay(snap2, ["2026-12-03T21:50:00Z"])[-1]
        self.assertEqual(by_sign(h3, "shared-red"), by_sign(h, "shared-red"))
        self.assertEqual([i["key"] for i in by_sign(h3, "unknown")], ["unknown:reads"])  # main: Tick's own read

    def test_health_never_raises_into_tick(self):
        snap = fixture("healthy")["snapshot"]
        prev = {"state": "degraded", "since": "2026-12-03T14:00:00Z", "incidents": [
            {"key": "idle", "sign": "idle", "severity": "weak", "items": [], "detail": "x",
             "first_seen": "2026-12-03T14:00:00Z", "last_seen": "2026-12-03T14:00:00Z", "counted": True}]}
        snap = copy.deepcopy(snap)
        st = tick.read_state(snap["board"]["body"])
        st["health"] = prev
        snap["board"]["body"] = tick.render_body("## Agents board", st)
        with mock.patch.object(health, "assess", side_effect=ValueError("bad")):
            _actions, md, new = tick.decide(snap, H.cfg(), tick.ts("2026-12-03T15:30:00Z"))
        self.assertEqual(new["health"]["state"], "unknown")
        self.assertIn("health: ValueError: bad", [i["detail"] for i in by_sign(new["health"], "unknown")])
        self.assertEqual(len(by_sign(new["health"], "idle")), 1)  # earlier incidents kept, not dropped
        self.assertEqual(len(health_lines(md)), 1)
        # and a broken stored record is read as nothing
        st["health"] = ["not", "a", "record"]
        snap["board"]["body"] = tick.render_body("## Agents board", st)
        self.assertIn(tick.decide(snap, H.cfg(), tick.ts("2026-12-03T15:30:00Z"))[2]["health"]["state"],
                      ("stable", "unknown"))


class AssessTest(unittest.TestCase):
    NOW = tick.ts("2026-12-03T12:00:00Z")

    def sign(self, key, severity="weak", items=(), sign=None):
        return {"key": key, "sign": sign or key.split(":")[0], "severity": severity, "items": list(items),
                "detail": key, "source": None}

    def test_weak_counts_on_a_second_pass_twenty_minutes_later(self):
        cfg = H.cfg()
        h1 = health.assess([self.sign("review-wait")], {}, cfg, self.NOW)
        self.assertEqual((h1["state"], h1["incidents"][0]["counted"]), ("stable", False))
        h2 = health.assess([self.sign("review-wait")], h1, cfg, self.NOW + timedelta(minutes=19))
        self.assertFalse(h2["incidents"][0]["counted"])
        h3 = health.assess([self.sign("review-wait")], h2, cfg, self.NOW + timedelta(minutes=20))
        self.assertTrue(h3["incidents"][0]["counted"])
        self.assertEqual(h3["incidents"][0]["first_seen"], tick.iso(self.NOW))
        # gone on the next pass: dropped, and seen again later it starts over
        h4 = health.assess([], h3, cfg, self.NOW + timedelta(minutes=30))
        self.assertEqual(h4["incidents"], [])
        h5 = health.assess([self.sign("review-wait")], h4, cfg, self.NOW + timedelta(minutes=40))
        self.assertFalse(h5["incidents"][0]["counted"])

    def test_state_rules(self):
        cfg, later = H.cfg(), self.NOW + timedelta(minutes=25)

        def state(signs):
            return health.assess(signs, health.assess(signs, {}, cfg, self.NOW), cfg, later)["state"]
        self.assertEqual(state([]), "stable")
        self.assertEqual(state([self.sign("a"), self.sign("b")]), "stable")
        self.assertEqual(state([self.sign("a"), self.sign("b"), self.sign("c")]), "degraded")
        self.assertEqual(state([self.sign("a", "moderate")]), "degraded")
        self.assertEqual(state([self.sign(k, "moderate") for k in "abc"]), "critical")
        self.assertEqual(state([self.sign("a", "critical")]), "critical")
        self.assertEqual(state([self.sign("unknown:main", "unknown")]), "unknown")
        self.assertEqual(state([self.sign("unknown:main", "unknown"), self.sign("a", "moderate")]), "degraded")
        # a critical sign counts at once
        self.assertEqual(health.assess([self.sign("a", "critical")], {}, cfg, self.NOW)["state"], "critical")

    def test_a_failed_pass_keeps_a_worse_known_state(self):
        prev = health.assess([self.sign("shared-red:x", "critical", [1, 2, 3], "shared-red")], {}, H.cfg(), self.NOW)
        h = health.failed_health(prev, "health: KeyError: 'x'", self.NOW + timedelta(minutes=10), H.cfg())
        self.assertEqual(h["state"], "critical")
        self.assertEqual([i["key"] for i in h["incidents"]], ["unknown:health", "shared-red:x"])
        self.assertEqual(health.failed_health(None, "health: x", self.NOW)["state"], "unknown")

    def test_stuck_item_inside_another_incident_is_folded(self):
        h = health.assess([self.sign("shared-red:x", "moderate", [5, 6], "shared-red"),
                           self.sign("stuck:#5", items=[5], sign="stuck"),
                           self.sign("stuck:#7", items=[7], sign="stuck")], {}, H.cfg(), self.NOW)
        self.assertEqual([i["key"] for i in h["incidents"]], ["shared-red:x", "stuck:#7"])

    def test_last_seen_moves_at_most_every_ten_minutes(self):
        cfg = H.cfg()
        h1 = health.assess([self.sign("a")], {}, cfg, self.NOW)
        h2 = health.assess([self.sign("a")], h1, cfg, self.NOW + timedelta(minutes=5))
        self.assertEqual(h2, h1)  # nothing to write to the board
        h3 = health.assess([self.sign("a")], h2, cfg, self.NOW + timedelta(minutes=10))
        self.assertEqual(h3["incidents"][0]["last_seen"], tick.iso(self.NOW + timedelta(minutes=10)))

    def test_failed_source_keeps_its_earlier_incidents(self):
        cfg = H.cfg()
        red = dict(self.sign("shared-red:x", "moderate", [5, 6], "shared-red"), source="reds")
        h1 = health.assess([red], {}, cfg, self.NOW)
        h2 = health.assess([self.sign("unknown:reds", "unknown")], h1, cfg, self.NOW + timedelta(minutes=30),
                           failed_sources={"reds"})
        self.assertEqual(sorted(i["key"] for i in h2["incidents"]), ["shared-red:x", "unknown:reds"])
        self.assertEqual(by_sign(h2, "shared-red")[0]["first_seen"], tick.iso(self.NOW))


class SignTest(unittest.TestCase):
    """Signs read from a snapshot and Tick's decisions, without Tick."""
    NOW = tick.ts("2026-12-03T22:00:00Z")

    def signs(self, snap, decided=None, state=None, prev=None):
        out = health.collect(snap, decided or {}, state or {}, prev or {}, H.cfg(), self.NOW)
        return out["signs"], out

    def test_missed_dispatch(self):
        snap = H.snapshot()
        snap["board_comments"] = fixture("healthy")["snapshot"]["board_comments"]
        snap["health_reads"] = {"main": {"sha": "m", "date": tick.iso(self.NOW)}, "reds": {}, "cache": {}, "failed": []}
        prev = {"dispatches": [{"key": "build:12", "at": tick.iso(self.NOW - timedelta(minutes=25))},
                               {"key": "lead:item", "at": tick.iso(self.NOW - timedelta(minutes=25))},
                               {"key": "fix:13:40", "at": tick.iso(self.NOW - timedelta(minutes=5))}]}
        snap["runs_in_flight"] = [H.flight("lead item", tick.ARCH_WF)]
        signs, out = self.signs(snap, prev=prev)
        missed = [s for s in signs if s["sign"] == "missed-dispatch"]
        self.assertEqual([(s["severity"], s["items"]) for s in missed], [("moderate", [12])])
        self.assertIn("build #12 (25 min)", missed[0]["detail"])
        self.assertEqual([d["key"] for d in out["dispatches"]], ["build:12", "fix:13:40"])
        # a run title with more after it still matches; `build #123` is not `build #12`
        snap["runs_in_flight"] += [H.flight("build #123 (standard, attempt 1)"),
                                   H.flight("fix #13 pr 40 (light, attempt 1)")]
        _, out = self.signs(snap, prev=prev)
        self.assertEqual([d["key"] for d in out["dispatches"]], ["build:12"])
        # a ledger line for the task after the dispatch: the job started and finished between passes
        snap["ledger"] = [{"_comment_id": 1, "t": tick.iso(self.NOW - timedelta(minutes=10)), "kind": "job",
                           "role": "builder", "issue": 12}]
        signs, out = self.signs(snap, prev=prev)
        self.assertEqual([s for s in signs if s["sign"] == "missed-dispatch"], [])
        # this pass's own dispatch is recorded, never missed yet; probes are not tracked
        signs, out = self.signs(snap, decided={"dispatches": [
            {"workflow": tick.BUILD_WF, "mode": "build", "issue": "14", "pr": ""},
            {"workflow": tick.BUILD_WF, "mode": "probe"}]})
        self.assertEqual([d["key"] for d in out["dispatches"]], ["build:14"])

    def test_review_wait_and_owner_wait_moderate_after_twelve_hours(self):
        green = H.pr(10, 1, verdict={"state": "success", "since": tick.iso(self.NOW - timedelta(hours=5))})
        held = H.issue(20, status=None, labels=("needs/owner",),
                       label_since={"needs/owner": tick.iso(self.NOW - timedelta(hours=13))})
        snap = H.snapshot(issues=[held], prs=[green])
        signs, _ = self.signs(snap, decided={"verdict": {"10": "success"}, "review": {"10": "no review yet"}})
        got = {s["sign"]: (s["severity"], s["items"]) for s in signs}
        self.assertEqual(got["review-wait"], ("weak", [10]))
        self.assertEqual(got["owner-wait"], ("moderate", [20]))

    def test_loop_needs_the_same_key_three_times(self):
        key = "50:" + "a" * 40 + ":needs/lead"
        lines = [{"_comment_id": k, "t": tick.iso(self.NOW - timedelta(minutes=30 * k)), "kind": "architect",
                  "role": "lead", "run": str(k), "seen": [key]} for k in (1, 2, 3)]
        snap = H.snapshot(ledger=lines)
        signs, _ = self.signs(snap, decided={"keys": {"50": key}})
        self.assertEqual([(s["key"], s["items"]) for s in signs if s["sign"] == "loop"], [("loop:lead", [50])])
        # the item changed since (a new head): no loop
        signs, _ = self.signs(snap, decided={"keys": {"50": "50:" + "b" * 40 + ":needs/lead"}})
        self.assertEqual([s for s in signs if s["sign"] == "loop"], [])
        # two runs only, or runs older than three hours: no loop
        signs, _ = self.signs(H.snapshot(ledger=lines[:2]), decided={"keys": {"50": key}})
        self.assertEqual([s for s in signs if s["sign"] == "loop"], [])

    def test_shared_red_needs_two_prs_with_the_same_job_and_line(self):
        reds = {"10": [{"workflow": "Lab CI", "run": "1:1", "job": "must-pass", "line": "FAIL: test_a"}],
                "11": [{"workflow": "Lab CI", "run": "2:1", "job": "must-pass", "line": "FAIL: test_b"}],
                "12": [{"workflow": "Lab CI", "run": "3:1", "job": "must-pass", "line": "FAIL: test_a"}],
                "13": [{"workflow": "Lab CI", "run": "4:1", "job": "must-pass", "line": None}]}
        snap = H.snapshot()
        snap["health_reads"] = {"main": None, "reds": reds, "cache": {}, "failed": []}
        verdicts = {"10": "failure", "11": "failure", "12": "failure", "13": "failure"}
        signs, _ = self.signs(snap, decided={"verdict": verdicts})
        shared = [s for s in signs if s["sign"] == "shared-red"]
        self.assertEqual([(s["severity"], s["items"]) for s in shared], [("moderate", [10, 12])])
        # a PR that is no longer red does not count
        signs, _ = self.signs(snap, decided={"verdict": dict(verdicts, **{"12": "pending"})})
        self.assertEqual([s for s in signs if s["sign"] == "shared-red"], [])


LOG_TRUST = """2026-12-03T18:25:01.0000000Z ##[group]Run python "$RUNNER_TEMP/trusted/tools/lab/mustpass.py"
2026-12-03T18:25:01.0000000Z env:
2026-12-03T18:25:01.0000000Z   PR: 1354
2026-12-03T18:25:01.0000000Z ##[endgroup]
2026-12-03T18:25:02.0000000Z must-pass: trust configuration missing (OWNER_LOGIN / APP_SLUG not set); nothing run
2026-12-03T18:25:02.0000000Z
2026-12-03T18:25:02.0000000Z ##[error]Process completed with exit code 2.
2026-12-03T18:25:03.0000000Z Post job cleanup.
"""
LOG_FAIL = """2026-12-03T19:45:00.0000000Z Initialized empty Git repository in /home/runner/work/x/.git/
2026-12-03T19:45:08.0000000Z ##[endgroup]
2026-12-03T19:45:08.0000000Z ### must-pass
2026-12-03T19:45:08.0000000Z | `python -m unittest discover -s tools/lab/tests -b` | fail | 3.4 |
2026-12-03T19:45:08.0000000Z ```
2026-12-03T19:45:08.0000000Z FAIL: test_reviewed_pr_left_out_and_issue_kept (test_review_marker.PackTest.test_x)
2026-12-03T19:45:08.0000000Z AssertionError: Lists differ: [10, 5] != [5]
2026-12-03T19:45:08.0000000Z ##[error]Process completed with exit code 1.
"""


class ReadTest(unittest.TestCase):
    def test_first_error_line(self):
        self.assertEqual(health.first_error_line(LOG_TRUST), TRUST_LINE)
        self.assertEqual(health.first_error_line(LOG_FAIL),
                         "FAIL: test_reviewed_pr_left_out_and_issue_kept (test_review_marker.PackTest.test_x)")
        own = "x ##[endgroup]\nz ##[error]tests/a.py:3: refused to run against " + "f" * 40 + "\n"
        self.assertEqual(health.first_error_line(own.replace("x ", "").replace("z ", "")),
                         "tests/a.py:3: refused to run against <sha>")
        self.assertIsNone(health.first_error_line("all good\n"))
        self.assertIsNone(health.first_error_line(""))

    def fake(self, fail=()):
        calls = []

        class GH:
            repo = "o/r"

            def get(self, path, **kw):
                calls.append(path)
                if path in fail:
                    raise tick.ghmod.GitHubError(502, "bad", "GET", path)
                if path.endswith("/commits/main"):
                    return {"sha": "m" * 40, "commit": {"committer": {"date": "2026-12-03T15:40:00Z"}}}
                if path.endswith("/jobs"):
                    return {"jobs": [{"id": 9, "name": "foundation", "conclusion": "success"},
                                     {"id": 8, "name": "must-pass", "conclusion": "failure"}]}
                raise AssertionError(path)

            def get_text(self, path, cap):
                calls.append(path)
                if path in fail:
                    raise tick.ghmod.GitHubError(502, "bad", "GET", path)
                return LOG_TRUST
        return GH(), calls

    def test_read_main_and_red_details_once(self):
        gh, calls = self.fake()
        red = H.pr(10, 1, runs=[H.run(conclusion="failure", run_id=77)])
        green = H.pr(11, 2)
        got = health.read(gh, H.cfg(), [red, green], None, {}, H.NOW)
        self.assertEqual(got["main"], {"sha": "m" * 40, "date": "2026-12-03T15:40:00Z"})
        self.assertEqual(got["reds"], {"10": [{"workflow": "Lab CI", "run": "77:1", "job": "must-pass",
                                               "line": TRUST_LINE}]})
        self.assertEqual(got["failed"], [])
        self.assertEqual(calls, ["/repos/{repo}/commits/main", "/repos/{repo}/actions/runs/77/jobs",
                                 "/repos/{repo}/actions/jobs/8/logs"])
        # next pass: main given by Tick's own facts, the red run cached: nothing read
        calls.clear()
        again = health.read(gh, H.cfg(), [red, green], got["main"], got["cache"], H.NOW)
        self.assertEqual((calls, again["reds"]), ([], got["reds"]))
        self.assertEqual(again["cache"], {"77:1": {"job": "must-pass", "line": TRUST_LINE}})

    def test_failed_reads_are_listed_never_raised(self):
        gh, _ = self.fake(fail=("/repos/{repo}/commits/main", "/repos/{repo}/actions/jobs/8/logs"))
        red = H.pr(10, 1, runs=[H.run(conclusion="failure", run_id=77)])
        got = health.read(gh, H.cfg(), [red], None, {}, H.NOW)
        self.assertIsNone(got["main"])
        self.assertEqual([f.split(":")[0] for f in got["failed"]], ["main", "reds"])
        self.assertEqual((got["reds"], got["cache"]), ({}, {}))  # not cached: read again next pass
        # anything else going wrong is a failed read too
        self.assertEqual(health.read(None, H.cfg(), [red], None, {}, H.NOW)["failed"][0].split(":")[0], "main")

    def test_load_snapshot_carries_the_reads(self):
        st = {"health": {"state": "stable", "red_cache": {"77:1": {"job": "must-pass", "line": "FAIL: x"}}}}
        seen = {}

        class GH:
            repo = "o/r"

            def get(self, path, **kw):
                if path.endswith("/commits/main"):
                    return {"sha": "m" * 40, "commit": {"committer": {"date": "2026-11-25T14:00:00Z"}}}
                return {"body": tick.render_body("## Agents board", st), "labels": [], "workflow_runs": []}

            def get_all(self, path, **kw):
                return []

        real = health.read

        def spy(gh, cfg, prs, main, cache, now):
            seen["cache"] = cache
            return real(gh, cfg, prs, main, cache, now)
        with mock.patch.object(tick.ledger, "read", return_value=[]), mock.patch.object(health, "read", spy):
            snap = tick.load_snapshot(GH(), H.cfg(), H.NOW)
        self.assertEqual(snap["health_reads"]["main"], {"sha": "m" * 40, "date": "2026-11-25T14:00:00Z"})
        self.assertEqual(seen["cache"], st["health"]["red_cache"])
        self.assertEqual(snap["health_reads"]["failed"], [])

    def test_read_budget_per_pass(self):
        gh, _calls = self.fake()
        cfg = H.cfg()
        cfg["health"] = dict(cfg["health"], red_reads_per_pass=1)
        prs = [H.pr(10 + k, k, runs=[H.run(conclusion="failure", run_id=70 + k)]) for k in range(3)]
        got = health.read(gh, cfg, prs, {"sha": "m", "date": "x"}, {}, H.NOW)
        self.assertEqual(list(got["reds"]), ["10"])
        self.assertEqual(got["failed"], [])

    def test_job_log_token_goes_to_the_api_only(self):
        """Review of #1394, Low 6 (SR4): the signed redirect URL is fetched with no Authorization header."""
        import io
        import urllib.error
        sent = []

        class Opener:
            def open(self, req, timeout=None):
                sent.append(req)
                raise urllib.error.HTTPError(req.full_url, 302, "Found",
                                             {"Location": "https://logs.example.net/job/8?sig=x"}, None)

        def urlopen(req, timeout=None):
            sent.append(req)
            return io.BytesIO(LOG_TRUST.encode())

        class GH:
            repo, _token = "o/r", "secret-token"
        with mock.patch.object(health.urllib.request, "build_opener", return_value=Opener()), \
                mock.patch.object(health.urllib.request, "urlopen", urlopen):
            got = health._fetch_log(GH(), 8, 10_000)
        self.assertEqual(got, LOG_TRUST)
        self.assertEqual([r.full_url for r in sent], ["https://api.github.com/repos/o/r/actions/jobs/8/logs",
                                                      "https://logs.example.net/job/8?sig=x"])
        self.assertEqual(sent[0].get_header("Authorization"), "Bearer secret-token")
        self.assertFalse(sent[1].has_header("Authorization"))
        self.assertNotIn("secret-token", repr(sent[1].header_items()))

    def test_bad_health_config_is_a_failed_read_never_a_raise(self):
        """Review of #1394, Low 7: `read` never raises, even on a malformed `health` config value."""
        gh, _ = self.fake()
        red = H.pr(10, 1, runs=[H.run(conclusion="failure", run_id=77)])
        for bad in ("on", ["x"], 5):
            cfg = H.cfg()
            cfg["health"] = bad
            got = health.read(gh, cfg, [red], None, {}, H.NOW)
            self.assertEqual(got["main"], {"sha": "m" * 40, "date": "2026-12-03T15:40:00Z"})
            self.assertEqual(got["reds"], {})
            self.assertEqual([f.split(":")[0] for f in got["failed"]], ["reads"], bad)


class OutputTest(unittest.TestCase):
    H: ClassVar[dict] = {"state": "critical", "since": "2026-12-03T21:20:00Z", "incidents": [
        {"key": "shared-red:ab", "sign": "shared-red", "severity": "critical", "items": [1, 2, 3],
         "detail": "Lab CI / must-pass: @someone <b>x</b>", "first_seen": "2026-12-03T21:20:00Z",
         "last_seen": "2026-12-03T21:40:00Z", "counted": True},
        {"key": "idle", "sign": "idle", "severity": "weak", "items": [], "detail": "no build or fix job for 70 min",
         "first_seen": "2026-12-03T21:40:00Z", "last_seen": "2026-12-03T21:40:00Z", "counted": False}]}

    def test_board_line_is_one_safe_line(self):
        line = health.board_line(self.H)
        self.assertEqual(line.count("\n"), 0)
        self.assertTrue(line.startswith("**Health:** critical (suggested): critical shared-red #1 #2 #3"))
        self.assertNotIn("@", line)
        self.assertNotIn("<b>", line)
        self.assertIn("1 new, not counted yet", line)
        self.assertEqual(health.board_line(None), "**Health:** not assessed yet")

    def test_pack_lines(self):
        lines = health.pack_lines(self.H)
        self.assertEqual(lines[0], "Suggested state: critical (since 2026-12-03T21:20:00Z)")
        self.assertTrue(lines[1].startswith("- critical shared-red #1 #2 #3: Lab CI / must-pass:"))
        self.assertIn("first seen 2026-12-03T21:20:00Z", lines[1])
        self.assertTrue(lines[2].startswith("- weak idle (not counted yet): no build or fix job for 70 min"))
        self.assertEqual([i["key"] for i in health.incidents(self.H, counted_only=True)], ["shared-red:ab"])


# ---------- WH6 (#1387, 0037 §4): agent-health.yml's urgent check, a path that does not depend on Tick ----------

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
WORKFLOWS = os.path.join(ROOT, ".github", "workflows")
ISSUE_PATH = "/repos/{repo}/issues/1381"
RUNS_PATH = "/repos/{repo}/actions/workflows/agent-architect.yml/runs"
DISPATCH = ("/repos/{repo}/actions/workflows/agent-architect.yml/dispatches",
            {"ref": "main", "inputs": {"role": "architect", "reason": "urgent"}})


def arch_run(title: str, status: str = "completed", minutes_ago: float = 90, run_id: int = 1) -> dict:
    return {"id": run_id, "display_title": title, "status": status, "created_at": H.t(minutes_ago),
            "conclusion": "success" if status == "completed" else None}


class UrgentGH:
    """A fake gh: the health issue's labels and agent-architect.yml's runs. It records every call."""
    repo = "o/r"

    def __init__(self, labels=("health/critical", "urgent-architect"), runs=(), fail=None, issue=1381):
        self.labels, self.runs, self.fail, self.issue = list(labels), list(runs), fail, issue
        self.calls, self.posts, self.kw = [], [], {}

    def get(self, path, **kw):
        self.calls.append(path)
        self.kw[path] = kw
        if self.fail and self.fail == path:
            raise health.ghmod.GitHubError(502, "bad gateway", "GET", path)
        if path == f"/repos/{{repo}}/issues/{self.issue}":
            return {"number": self.issue, "labels": [{"name": n} for n in self.labels]}
        if path == RUNS_PATH:
            return {"total_count": len(self.runs), "workflow_runs": self.runs[:100]}
        raise AssertionError(path)

    def get_all(self, path, max_items=1000, **kw):
        self.calls.append(path)
        self.kw["get_all " + path] = {"max_items": max_items, **kw}
        if path == RUNS_PATH and kw.get("page") == 2:
            return list(self.runs[100:])
        raise AssertionError(path)

    def post(self, path, body=None):
        self.calls.append(path)
        if self.fail and self.fail == path:
            raise health.ghmod.GitHubError(422, "no", "POST", path)
        self.posts.append((path, body))


class PagedGH(health.ghmod.GitHub):
    """The real gh.GitHub (its get_all and its paging), served fake pages of 100 runs linked with rel="next"."""

    def __init__(self, runs, labels=("health/critical", "urgent-architect"), first_page=None):
        super().__init__(token="", repo="o/r")
        self.runs, self.labels, self.pages, self.posts = list(runs), list(labels), [], []
        self.first_page = first_page

    def _request(self, method, url, body=None):
        path = url.split("?")[0].removeprefix(health.ghmod.API)
        if method == "POST":
            self.posts.append((path, body))
            return None, {}
        if path == "/repos/o/r/issues/1381":
            return {"number": 1381, "labels": [{"name": n} for n in self.labels]}, {}
        if path != "/repos/o/r/actions/workflows/agent-architect.yml/runs":
            raise AssertionError(url)
        page = int((re.search(r"[?&]page=(\d+)", url) or [None, "1"])[1])
        self.pages.append(page)
        if page == 1 and self.first_page is not None:
            return self.first_page, {}
        chunk = self.runs[(page - 1) * 100: page * 100]
        more = page * 100 < len(self.runs)
        link = {"Link": f'<{health.ghmod.API}{path}?per_page=100&page={page + 1}>; rel="next"'} if more else {}
        return {"total_count": len(self.runs), "workflow_runs": chunk}, link


class CheckUrgentTest(unittest.TestCase):
    """`health.py --check-urgent` dispatches the Architect (role architect, reason urgent) only when all three hold:
    `urgent-architect` is on #1381; no Architect run is queued or in progress; none was created in 15 min.
    It also stops once Tick's urgent attempts ran out (`needs/owner` on #1381)."""

    def check(self, gh, cfg=None):
        return health.check_urgent(gh, cfg or H.cfg(), H.NOW)

    def test_label_absent_dispatches_nothing(self):
        gh = UrgentGH(labels=("health/degraded",))
        fired, why = self.check(gh)
        self.assertFalse(fired)
        self.assertIn("no urgent-architect on #1381", why)
        self.assertEqual((gh.calls, gh.posts), ([ISSUE_PATH], []))  # the runs are not even read

    def test_architect_queued_or_running_dispatches_nothing(self):
        for status in ("queued", "in_progress", "waiting", "pending", "requested"):
            with self.subTest(status=status):
                gh = UrgentGH(runs=[arch_run("architect wake", status, minutes_ago=50, run_id=7)])
                fired, why = self.check(gh)
                self.assertFalse(fired)
                self.assertIn(f"an Architect run is {status} (run 7)", why)
                self.assertEqual(gh.posts, [])

    def test_other_roles_in_flight_do_not_count(self):
        runs = [arch_run(f"{role} dispatch", "in_progress", minutes_ago=3, run_id=k)
                for k, role in enumerate(("lead", "review", "reviewer", "workflow"))]
        gh = UrgentGH(runs=runs)
        fired, _ = self.check(gh)
        self.assertTrue(fired)
        self.assertEqual(gh.posts, [DISPATCH])

    def test_architect_created_in_the_last_fifteen_minutes_dispatches_nothing(self):
        for ago, want in ((1, False), (14, False), (15.5, True), (40, True)):
            with self.subTest(minutes_ago=ago):
                gh = UrgentGH(runs=[arch_run("architect urgent", "completed", minutes_ago=ago, run_id=9)])
                fired, why = self.check(gh)
                self.assertEqual(fired, want, why)
                self.assertEqual(gh.posts, [DISPATCH] if want else [])
                if not want:
                    self.assertIn("an Architect run was created", why)

    def test_dispatch_call(self):
        gh = UrgentGH(runs=[arch_run("architect wake", minutes_ago=120)])
        fired, why = self.check(gh)
        self.assertTrue(fired)
        self.assertEqual(gh.calls, [ISSUE_PATH, RUNS_PATH, DISPATCH[0]])
        self.assertEqual(gh.posts, [DISPATCH])
        self.assertIn("urgent-architect on #1381", why)

    def test_reason_passes_the_architect_workflows_input_check(self):
        with open(os.path.join(WORKFLOWS, "agent-architect.yml"), encoding="utf-8") as f:
            wf = f.read()
        line = next(ln.strip() for ln in wf.splitlines() if "REASON" in ln and "=~" in ln)
        reason = DISPATCH[1]["inputs"]["reason"]
        for value, ok in ((reason, True), ("Urgent now", False)):
            r = subprocess.run(["bash", "-c", line + "; echo pass"], capture_output=True, text=True, check=False,
                               env={"REASON": value, "PATH": os.environ.get("PATH", "/usr/bin:/bin")})
            self.assertEqual("pass" in r.stdout, ok, value)
        self.assertIn("options: [architect,", wf)  # the role it dispatches is a choice of the workflow

    def test_owner_stop_dispatches_nothing(self):
        """After Tick's third unacknowledged attempt, needs/owner on #1381 stops this path too (0037 §4)."""
        gh = UrgentGH(labels=("health/critical", "urgent-architect", "needs/owner"))
        fired, why = self.check(gh)
        self.assertFalse(fired)
        self.assertIn("needs/owner", why)
        self.assertEqual(gh.posts, [])

    def test_config_names_the_health_issue(self):
        cfg = H.cfg()
        cfg["health"] = dict(cfg["health"], issue=77)
        gh = UrgentGH(issue=77)
        fired, _ = self.check(gh, cfg)
        self.assertTrue(fired)
        self.assertEqual(gh.calls[0], "/repos/{repo}/issues/77")

    def run_main(self, gh):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = health.main(["--check-urgent"], gh=gh, now=H.NOW)
        return rc, out.getvalue()

    def test_main_prints_why_and_exits_zero(self):
        running = [arch_run("architect wake", "in_progress")]
        for gh, want in ((UrgentGH(labels=()), "no urgent-architect on #1381"),
                         (UrgentGH(runs=running), "an Architect run is in_progress"),
                         (UrgentGH(), "dispatched agent-architect.yml")):
            rc, out = self.run_main(gh)
            self.assertEqual(rc, 0)
            self.assertIn(want, out)

    def test_failed_read_fails_closed_without_retry(self):
        for fail in (ISSUE_PATH, RUNS_PATH, DISPATCH[0]):
            with self.subTest(fail=fail):
                gh = UrgentGH(fail=fail)
                rc, out = self.run_main(gh)
                self.assertNotEqual(rc, 0)
                self.assertIn("HTTP", out)
                self.assertEqual(gh.posts, [])
                self.assertEqual(gh.calls.count(fail), 1)  # the script itself never retries

    def test_malformed_answers_fail_closed(self):
        class Odd(UrgentGH):
            def __init__(self, what):
                super().__init__()
                self.what = what

            def get(self, path, **kw):
                got = super().get(path, **kw)
                return {} if path == self.what else got

        for what in (ISSUE_PATH, RUNS_PATH):
            with self.subTest(what=what):
                gh = Odd(what)
                rc, _ = self.run_main(gh)
                self.assertNotEqual(rc, 0)
                self.assertEqual(gh.posts, [])
        gh = UrgentGH(runs=[{"id": 1}])  # a run with no status and no title
        rc, _ = self.run_main(gh)
        self.assertNotEqual(rc, 0)
        self.assertEqual(gh.posts, [])

    def test_first_page_without_a_run_list_fails_closed(self):
        """gh.get_all reads a 200 page with no list as []; the first page's shape is checked, so no dispatch."""
        gh = PagedGH([], first_page={"total_count": 0})
        rc, out = self.run_main(gh)
        self.assertNotEqual(rc, 0)
        self.assertIn("no run list", out)
        self.assertEqual(gh.posts, [])

    def test_urgent_daily_cap(self):
        """At `urgent.max_per_day` (default 6) `architect urgent` runs created in 24 h, nothing is dispatched."""
        def urgent(k, hours_ago):
            return arch_run("architect urgent", minutes_ago=hours_ago * 60, run_id=100 + k)
        six = [urgent(k, 1 + 3 * k) for k in range(6)]  # 1 h to 16 h ago
        for runs, want in ((six, False), (six[:5], True),
                           (six[:5] + [urgent(9, 25)], True),  # older than 24 h: not counted
                           (six[:5] + [arch_run("architect wake", minutes_ago=60)], True)):  # not an urgent run
            with self.subTest(runs=[(r["display_title"], r["created_at"]) for r in runs]):
                gh = UrgentGH(runs=runs)
                fired, why = self.check(gh)
                self.assertEqual(fired, want, why)
                self.assertEqual(gh.posts, [DISPATCH] if want else [])
                if not want:
                    self.assertIn("6 urgent Architect runs in 24 h (cap 6)", why)
        cfg = H.cfg()
        cfg["urgent"] = dict(cfg.get("urgent") or {}, max_per_day=2)
        gh = UrgentGH(runs=six[:2])
        fired, why = self.check(gh, cfg)
        self.assertFalse(fired)
        self.assertIn("(cap 2)", why)

    def test_runs_read_covers_twenty_four_hours_in_pages(self):
        gh = UrgentGH()
        self.check(gh)
        self.assertEqual(gh.kw, {ISSUE_PATH: {}, RUNS_PATH: {"per_page": 100, "created": ">=2026-11-24T15:00:00Z"}})
        # a full first page: the rest from page 2 on, within the bound of 1000 runs in all
        gh = UrgentGH(runs=[arch_run("lead wake", minutes_ago=200, run_id=k) for k in range(100)])
        self.check(gh)
        self.assertEqual(gh.kw["get_all " + RUNS_PATH],
                         {"max_items": 900, "page": 2, "created": ">=2026-11-24T15:00:00Z"})

    @staticmethod
    def busy_day(urgent_at=(), count=150):
        """`count` finished runs of the last 24 h, newest first, mostly Lead runs; `architect urgent` at the given
        positions (position 100 and later are on page 2)."""
        return [arch_run("architect urgent" if k in urgent_at else "lead wake", minutes_ago=20 + k * 1430 / count,
                         run_id=1000 + k) for k in range(count)]

    def test_more_than_one_page_of_runs(self):
        """The real gh.get_all pages through Link headers: the cap counts runs on every page."""
        for urgent_at, want in ((range(100, 105), True), (range(100, 106), False), (range(97, 103), False)):
            with self.subTest(urgent_at=urgent_at):
                gh = PagedGH(self.busy_day(urgent_at))
                fired, why = self.check(gh)
                self.assertEqual(fired, want, why)
                self.assertEqual(len(gh.pages), 2)  # 150 runs: two pages of up to 100
                self.assertEqual(gh.posts, [("/repos/o/r/actions/workflows/agent-architect.yml/dispatches",
                                             DISPATCH[1])] if want else [])
                if not want:
                    self.assertIn("6 urgent Architect runs in 24 h (cap 6)", why)

    def test_over_a_thousand_runs_is_incomplete_and_fails_closed(self):
        gh = PagedGH(self.busy_day(count=1001))
        rc, out = self.run_main(gh)
        self.assertNotEqual(rc, 0)
        self.assertIn("truncated at 1000", out)
        self.assertEqual(gh.posts, [])
        self.assertEqual(len(gh.pages), 10)  # it stops at the bound and reads no further

    def test_run_without_a_creation_time_counts_as_recent(self):
        run = arch_run("architect wake")
        run["created_at"] = None
        gh = UrgentGH(runs=[run])
        fired, _ = self.check(gh)
        self.assertFalse(fired)
        self.assertEqual(gh.posts, [])


class AgentHealthWorkflowTest(unittest.TestCase):
    """agent-health.yml only calls the script (A239(5)), with GITHUB_TOKEN and no secret, every 30 minutes."""

    def setUp(self):
        with open(os.path.join(WORKFLOWS, "agent-health.yml"), encoding="utf-8") as f:
            self.text = f.read()

    def test_triggers_and_concurrency(self):
        crons = re.findall(r'- cron: "([^"]+)"', self.text)
        self.assertEqual(len(crons), 1)
        minute = crons[0].split()[0].split(",")
        self.assertEqual(len(minute), 2)  # twice an hour
        self.assertEqual(int(minute[1]) - int(minute[0]), 30)
        self.assertEqual(crons[0].split()[1:], ["*", "*", "*", "*"])
        self.assertIn("\n  workflow_dispatch:\n", self.text)
        self.assertIn("\nconcurrency:\n  group: agent-health\n  cancel-in-progress: false\n", self.text)

    def test_label_trigger_only_for_urgent_on_the_health_issue(self):
        """A247: adding `urgent-architect` to #1381 runs the check at once; any other label event skips the job."""
        self.assertIn("\n  issues:\n    types: [labeled]\n", self.text)
        cond = re.search(r"^    if: (.*)$", self.text, re.MULTILINE).group(1)
        self.assertEqual(cond, "github.event_name != 'issues' || (github.event.issue.number == 1381 && "
                               "github.event.label.name == 'urgent-architect')")

    def test_permissions_and_token(self):
        self.assertIn("\npermissions: {}\n", self.text)
        perms = re.findall(r"^      (\w[\w-]*): (read|write)\b", self.text, re.MULTILINE)
        self.assertEqual(sorted(perms), [("actions", "write"), ("contents", "read"), ("issues", "read")])
        self.assertNotIn("secrets.", self.text)
        self.assertNotIn("environment:", self.text)
        self.assertIn("GH_TOKEN: ${{ github.token }}", self.text)
        self.assertIn("persist-credentials: false", self.text)
        self.assertIn("ref: main", self.text)

    def test_it_only_runs_the_script(self):
        runs = re.findall(r"^\s+run: (.*)$", self.text, re.MULTILINE)
        self.assertEqual(runs, ["python tools/lab/health.py --check-urgent"])
        self.assertNotIn("claude", self.text.split("\non:", 1)[1].lower())  # no model call


if __name__ == "__main__":
    unittest.main()
