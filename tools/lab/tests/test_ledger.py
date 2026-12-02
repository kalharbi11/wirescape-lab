# SPDX-License-Identifier: GPL-3.0-only
import json
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import ledger  # noqa: E402


class Posted:
    def __init__(self):
        self.bodies = []

    def post(self, path, body=None):
        self.bodies.append(body["body"])


def appended(line, flag, env=None):
    gh = Posted()
    cfg = {"ledger_v3_fields": True} if flag else {}
    with mock.patch.dict(os.environ, env or {}, clear=True), mock.patch.object(ledger, "_issue", return_value=1), \
            mock.patch.object(ledger.block, "load_config", return_value=cfg):
        ledger.append(gh, line)
    return gh.bodies[0]


def parsed(body):
    return json.loads(body.split("\n")[1])


BASE = {"kind": "job", "role": "builder", "engine": "claude", "run": "5", "t": "2026-12-02T10:00:00Z"}


class LedgerV3Test(unittest.TestCase):
    def test_append_unchanged_without_flag(self):
        body = appended(BASE, False, {"GITHUB_ACTIONS": "true"})
        expect = json.dumps(ledger.to_v2(BASE), separators=(",", ":"), ensure_ascii=False)
        self.assertEqual(body, "```json\n" + expect + "\n```")
        for k in ("venue", "pool", "duration", "escalation"):
            self.assertNotIn(k, body)

    def test_append_adds_four_fields_with_flag(self):
        got = parsed(appended({**BASE, "duration": 12.5, "escalation": "opus"}, True, {"GITHUB_ACTIONS": "true"}))
        self.assertEqual((got["venue"], got["pool"], got["duration"], got["escalation"]), ("hosted", "claude", 12.5, "opus"))

    def test_unknown_values_are_null_not_zero(self):
        got = ledger.v3_fields({"kind": "x"}, {})
        self.assertEqual(got, {"venue": None, "pool": None, "duration": None, "escalation": None})
        self.assertIsNone(ledger.v3_fields({"duration_ms": None, "duration": True}, {})["duration"])

    def test_invalid_venue_or_pool_is_null(self):
        got = ledger.v3_fields({"venue": "moon", "pool": "gold", "engine": "other"}, {})
        self.assertIsNone(got["venue"])
        self.assertIsNone(got["pool"])
        self.assertEqual(ledger.v3_fields({"venue": "pi", "pool": "chatgpt-subscription"}, {})["venue"], "pi")
        self.assertEqual(ledger.v3_fields({"engine": "codex"}, {})["pool"], "codex")

    def test_duration_from_duration_ms(self):
        self.assertEqual(ledger.v3_fields({"duration_ms": 1500}, {})["duration"], 1.5)
        self.assertEqual(ledger.v3_fields({"duration_ms": 0}, {})["duration"], 0)
        self.assertEqual(ledger.v3_fields({"duration": 3, "duration_ms": 9000}, {})["duration"], 3)

    def test_hosted_from_github_actions_env(self):
        self.assertEqual(ledger.v3_fields({}, {"GITHUB_ACTIONS": "true"})["venue"], "hosted")
        self.assertIsNone(ledger.v3_fields({}, {"GITHUB_ACTIONS": "false"})["venue"])
        self.assertEqual(ledger.v3_fields({"venue": "pi"}, {"GITHUB_ACTIONS": "true"})["venue"], "pi")

    def test_run_start_and_period_of_boundary_run_counts_where_it_started(self):
        periods = [("a", "2026-12-01T00:00:00Z"), (None, "2026-12-02T10:00:00Z")]
        line = {"t": "2026-12-02T10:05:00Z", "duration": 600}
        self.assertEqual(ledger.run_start(line), "2026-12-02T09:55:00Z")
        self.assertEqual(ledger.period_of(line, periods), ("a", "2026-12-01T00:00:00Z"))
        self.assertEqual(ledger.period_of({"t": "2026-12-02T10:05:00Z"}, periods), (None, "2026-12-02T10:00:00Z"))
        self.assertEqual(ledger.run_start({"t": "2026-12-02T10:05:00Z", "duration_ms": 60000}), "2026-12-02T10:04:00Z")
        self.assertIsNone(ledger.period_of({"t": "2020-01-01T00:00:00Z"}, periods))

    def test_run_start_converts_offset_to_utc(self):
        line = {"t": "2026-12-02T04:00:00-05:00", "duration": 60}
        self.assertEqual(ledger.run_start(line), "2026-12-02T08:59:00Z")

    def test_fractional_start_at_checkpoint_boundary(self):
        periods = [("a", "2026-12-01T00:00:00Z"), ("b", "2026-12-02T10:00:00Z")]
        line = {"t": "2026-12-02T10:00:00.500Z", "duration": 1}
        self.assertEqual(ledger.run_start(line), "2026-12-02T09:59:59.5Z")
        self.assertEqual(ledger.period_of(line, periods), ("a", "2026-12-01T00:00:00Z"))
        line = {"t": "2026-12-02T10:00:01.5Z", "duration": 1}
        self.assertEqual(ledger.period_of(line, periods), ("b", "2026-12-02T10:00:00Z"))

    def test_archive_record_skips_checkpoints_not_before_boundary(self):
        periods = [("a", "2026-11-01T00:00:00Z"), ("new", "2026-12-01T00:00:00Z"), ("late", "2026-12-05T00:00:00Z")]
        rec = ledger.archive_record(periods, None, "2026-12-01T00:00:00Z")
        self.assertEqual(rec["checkpoints"], [
            {"name": "a", "start": "2026-11-01T00:00:00Z", "end": "2026-12-01T00:00:00Z", "totals": None}])

    def test_archive_record_start_end_totals(self):
        periods = [("a", "2026-11-01T00:00:00Z"), ("b", "2026-11-15T00:00:00Z")]
        rec = ledger.archive_record(periods, {"2026-11-01T00:00:00Z": {"tokens": 5}}, "2026-12-01T00:00:00Z")
        self.assertEqual(rec["checkpoints"], [
            {"name": "a", "start": "2026-11-01T00:00:00Z", "end": "2026-11-15T00:00:00Z", "totals": {"tokens": 5}},
            {"name": "b", "start": "2026-11-15T00:00:00Z", "end": "2026-12-01T00:00:00Z", "totals": None}])
        self.assertIsNone(ledger.archive_record(periods, None, "z")["checkpoints"][0]["totals"])


if __name__ == "__main__":
    unittest.main()
