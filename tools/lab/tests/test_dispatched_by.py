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
