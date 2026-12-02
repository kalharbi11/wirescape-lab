# SPDX-License-Identifier: GPL-3.0-only
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import collect  # noqa: E402
import ledger  # noqa: E402
import publish  # noqa: E402

TASK = {"mode": "build", "issue": 12, "pr": None, "tier": "light", "model": "haiku", "attempt": 1, "reason": "build"}
USAGE = publish.sanitise_usage({"limit": {"hit": False}})


class Posted:
    def __init__(self):
        self.bodies = []

    def post(self, path, body=None):
        self.bodies.append(body["body"])


class DispatchedByTest(unittest.TestCase):
    def appended(self, env, line=None):
        gh = Posted()
        with mock.patch.dict(os.environ, env, clear=True), mock.patch.object(ledger, "_issue", return_value=856):
            ledger.append(gh, line or {"kind": "tick"})
        return gh.bodies[0]

    def test_workflow_dispatch_by_a_person(self):
        body = self.appended({"GITHUB_EVENT_NAME": "workflow_dispatch", "GITHUB_ACTOR": "alice"})
        self.assertIn('"dispatched_by":"workflow_dispatch:alice"', body)

    def test_schedule(self):
        self.assertIn('"dispatched_by":"schedule"', self.appended({"GITHUB_EVENT_NAME": "schedule", "GITHUB_ACTOR": "bot"}))

    def test_other_event_is_tick_and_unset_is_omitted(self):
        self.assertIn('"dispatched_by":"tick"', self.appended({"GITHUB_EVENT_NAME": "workflow_run"}))
        self.assertNotIn("dispatched_by", self.appended({}))

    def test_explicit_value_kept(self):
        body = self.appended({"GITHUB_EVENT_NAME": "schedule"}, {"kind": "manual", "dispatched_by": "codex"})
        self.assertIn('"dispatched_by":"codex"', body)
        self.assertNotIn("schedule", body)

    def test_publish_line_gets_it_via_append(self):
        line = publish.ledger_line(TASK, USAGE, "pr_opened", 5, "h")
        body = self.appended({"GITHUB_EVENT_NAME": "workflow_dispatch", "GITHUB_ACTOR": "tick-app"}, line)
        self.assertIn('"dispatched_by":"workflow_dispatch:tick-app"', body)

    def test_codex_flush_marks_codex(self):
        import codex_worker
        gh, st = Posted(), {"ledger_queue": [{"kind": "manual"}]}
        with mock.patch.dict(os.environ, {"GITHUB_EVENT_NAME": "schedule"}, clear=True), \
                mock.patch.object(ledger, "_issue", return_value=856):
            codex_worker.Worker._flush_ledger(object(), gh, st)
        self.assertIn('"dispatched_by":"codex"', gh.bodies[0])


class EventIdentityTest(unittest.TestCase):
    """WR-9: every appended line is v2 with a stable event_id; a resend reproduces it."""

    def line(self, env, payload):
        import json
        body = self.appended(env, payload)
        return json.loads(body.split("\n")[1])

    appended = DispatchedByTest.appended
    ENV = {"GITHUB_RUN_ID": "500"}

    def test_task_shapes(self):
        with mock.patch.dict(os.environ, self.ENV, clear=True):
            build = publish.ledger_line(TASK, USAGE, "pr_opened", 5, "h")
            fix = publish.ledger_line({**TASK, "mode": "fix", "attempt": 2}, USAGE, "fix_pushed", 5, "h")
            probe = publish.ledger_line({**TASK, "mode": "probe", "tier": "probe", "model": None}, USAGE, "ok", None, None)
        got = [self.line({}, p) for p in (build, fix, probe)]
        self.assertEqual([g["event_id"] for g in got], ["500:1", "500:2", "500:probe"])
        self.assertTrue(all(g["v"] == 2 for g in got))

    def test_architect_reviewer_and_tick_shapes(self):
        arch = {"kind": "architect", "role": "architect", "run": "600", "tokens": None}
        rev = {**arch, "role": "reviewer", "run": "601"}
        tickl = {"kind": "tick", "run": "602", "ops": []}
        self.assertEqual([self.line({}, p)["event_id"] for p in (arch, rev, tickl)],
                         ["600:architect", "601:reviewer", "602:tick"])

    def test_resend_is_stable_and_distinct_jobs_differ(self):
        a = {"kind": "job", "role": "builder", "attempt": 1, "run": "7", "tokens": {"input": 5}}
        b = {**a, "run": "8"}
        self.assertEqual(self.line({}, a)["event_id"], self.line({"GITHUB_EVENT_NAME": "schedule"}, a)["event_id"])
        self.assertNotEqual(self.line({}, a)["event_id"], self.line({}, b)["event_id"])

    def test_missing_usage_stays_null(self):
        got = self.line({}, {"kind": "manual", "role": "builder", "run": "loc-1", "tokens": None})
        self.assertIsNone(got["tokens"])
        self.assertEqual(self.line({}, {"kind": "job", "run": "1", "tokens": {"input": 0, "output": None}})["tokens"],
                         {"input": 0, "output": None})

    def test_codex_finish_carries_the_saved_run_id(self):
        import codex_worker
        from datetime import datetime, timezone
        now = datetime(2026, 12, 1, 15, 0, tzinfo=timezone.utc)
        cfg = {"model": "m", "limit_regex": "NEVERMATCH", "limit_tail_lines": 5, "default_cooldown_hours": 5}
        run = {"id": "loc-9", "kind": "build", "issue": 4, "output": "", "exit_code": 0,
               "started_at": "2026-12-01T14:00:00Z"}
        act = codex_worker.finish_action(run, cfg, now)
        self.assertEqual(act["ledger"]["run"], "loc-9")
        lead = codex_worker.finish_action({**run, "kind": "lead"}, cfg, now)
        first = self.line({}, lead["ledger"])
        self.assertEqual(first["event_id"], "loc-9:lead")
        self.assertEqual(self.line({}, act["ledger"])["event_id"], "loc-9:builder")
        # a resend of the persisted record gives the same ID
        self.assertEqual(self.line({}, {"dispatched_by": "codex", **lead["ledger"]})["event_id"], "loc-9:lead")

    def test_older_queued_codex_record_without_run_id_uses_a_stable_fallback(self):
        import codex_worker
        old = {"t": "2026-11-30T10:00:00Z", "kind": "manual", "role": "builder", "engine": "codex", "issue": 4,
               "tokens": None, "outcome": "ended"}
        gh1, gh2 = Posted(), Posted()
        with mock.patch.dict(os.environ, {}, clear=True), mock.patch.object(ledger, "_issue", return_value=856):
            codex_worker.Worker._flush_ledger(object(), gh1, {"ledger_queue": [dict(old)]})
            codex_worker.Worker._flush_ledger(object(), gh2, {"ledger_queue": [dict(old)]})
            other = codex_worker.Worker._flush_ledger(object(), gh2, {"ledger_queue": [{**old, "issue": 5}]})
        import json
        ids = [json.loads(b.split("\n")[1])["event_id"] for b in gh1.bodies + gh2.bodies]
        self.assertEqual(ids[0], ids[1])
        self.assertTrue(ids[0].startswith("rec-"))
        self.assertNotEqual(ids[0], ids[2])


class NoCommitReasonTest(unittest.TestCase):
    def test_without_handoff(self):
        for note in ("", "  \n", None):
            line = publish.ledger_line(TASK, USAGE, "no_commit", None, "h", note)
            self.assertEqual(line["no_commit_reason"], "no_handoff")

    def test_with_handoff(self):
        note = "**Status:** partial\n**Done:** " + "x" * 300 + "\n**Tests:** none\n"
        line = publish.ledger_line(TASK, USAGE, "no_commit", None, "h", note)
        self.assertEqual(line["no_commit_reason"], "partial: " + "x" * 160)

    def test_multiline_done_and_missing_status(self):
        line = publish.ledger_line(TASK, USAGE, "no_commit", None, "h", "**Done:** a\nb\n**Next:** c")
        self.assertEqual(line["no_commit_reason"], "no_status: a b")

    def test_other_outcomes_have_no_reason(self):
        self.assertNotIn("no_commit_reason", publish.ledger_line(TASK, USAGE, "pr_opened", 5, "h", "x"))


class CollectOldLinesTest(unittest.TestCase):
    def test_old_lines_still_summarise(self):
        old = {"t": "2026-11-01T00:00:00Z", "kind": "job", "role": "builder", "issue": 1, "outcome": "pr_opened"}
        new = {**old, "dispatched_by": "schedule", "outcome": "no_commit", "no_commit_reason": "no_handoff"}
        md = collect.summarise([old, new, {**new, "dispatched_by": "schedule"}], {})
        self.assertIn("## Lines by dispatcher", md)
        self.assertIn("| (not recorded) | 1 |", md)
        self.assertIn("| schedule | 2 |", md)


if __name__ == "__main__":
    unittest.main()
