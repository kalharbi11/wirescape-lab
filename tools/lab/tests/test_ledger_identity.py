# SPDX-License-Identifier: GPL-3.0-only
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import ledger  # noqa: E402


class EventIdTest(unittest.TestCase):
    def test_build_and_fix_use_attempt(self):
        self.assertEqual(ledger.event_id({"run": "77", "role": "build", "attempt": 2}), "77:2")
        self.assertEqual(ledger.event_id({"run": "77", "role": "fix", "attempt": 1}), "77:1")

    def test_probe_architect_reviewer_tick_use_role(self):
        for role in ("probe", "architect", "reviewer", "tick"):
            self.assertEqual(ledger.event_id({"run": "9", "role": role, "attempt": 3}), f"9:{role}")

    def test_tick_default_role_when_missing(self):
        self.assertEqual(ledger.event_id({"run": "9"}), "9:tick")

    def test_codex_local_run(self):
        line = {"kind": "manual", "role": "lead", "tokens": None}
        self.assertEqual(ledger.event_id(line, run_id="loc-5"), "loc-5:lead")
        self.assertEqual(ledger.event_id({**line, "role": "builder"}, run_id="loc-5"), "loc-5:builder")
        self.assertEqual(ledger.event_id({"role": "builder", "attempt": 1}, run_id="loc-5"), "loc-5:1")

    def test_resend_is_stable_and_existing_id_kept(self):
        line = {"run": "5", "role": "build", "attempt": 1}
        v2 = ledger.to_v2(line)
        self.assertEqual(ledger.to_v2(v2), v2)
        self.assertEqual(ledger.event_id({"event_id": "x:y", "run": "1"}), "x:y")

    def test_older_record_fallback_is_stable_and_distinct(self):
        a = {"t": "2026-11-30T10:00:00Z", "kind": "manual", "role": "builder", "issue": 3, "tokens": 100}
        b = {**a, "t": "2026-11-30T11:00:00Z"}
        self.assertEqual(ledger.event_id(a), ledger.event_id(dict(reversed(list(a.items())))))
        self.assertEqual(ledger.event_id(a), ledger.event_id({**a, "dispatched_by": "codex", "_comment_id": 4}))
        self.assertNotEqual(ledger.event_id(a), ledger.event_id(b))

    def test_distinct_jobs_with_equal_usage_differ(self):
        u = {"role": "build", "attempt": 1, "tokens": 50}
        self.assertNotEqual(ledger.event_id({**u, "run": "1"}), ledger.event_id({**u, "run": "2"}))


class UsageTest(unittest.TestCase):
    def test_null_and_zero_preserved(self):
        v = ledger.to_v2({"run": "1", "role": "tick"})
        self.assertIn("tokens", v)
        self.assertIsNone(v["tokens"])
        self.assertEqual(ledger.to_v2({"run": "1", "tokens": 0})["tokens"], 0)
        self.assertIsNone(ledger.to_v2({"run": "1", "tokens": True})["tokens"])
        self.assertEqual(v["v"], 2)

    def test_sum_reported_only(self):
        self.assertIsNone(ledger.sum_reported([None, None, "x"]))
        self.assertIsNone(ledger.sum_reported([]))
        self.assertEqual(ledger.sum_reported([0, None]), 0)
        self.assertEqual(ledger.sum_reported([3, None, 4.5]), 7.5)

    def test_input_not_mutated(self):
        line = {"run": "1"}
        ledger.to_v2(line)
        self.assertEqual(line, {"run": "1"})


class UsageShapeTest(unittest.TestCase):
    def test_hosted_builder_scalar_tokens(self):
        line = {"run": "5", "role": "build", "attempt": 1, "tokens": 1234, "turns": 7}
        out = ledger.to_v2(line)
        self.assertEqual(out["tokens"], 1234)
        self.assertEqual(out["turns"], 7)
        self.assertEqual(ledger.to_v2({**line, "tokens": 0})["tokens"], 0)

    def test_manual_lead_line_with_tokens_object(self):
        line = {"t": "2026-12-01T10:00:00Z", "kind": "manual", "role": "lead", "engine": "codex",
                "issue": None, "pr": None, "minutes": 12,
                "tokens": {"input": 100, "output": 0, "cached": None},
                "limits": {"five_hour_left": "80%", "week_left": "91%"}, "outcome": "ok"}
        out = ledger.to_v2(line, run_id="loc-1")
        self.assertEqual(out["tokens"], {"input": 100, "output": 0, "cached": None})
        self.assertEqual(out["tokens"]["output"], 0)
        self.assertEqual(out["minutes"], 12)
        self.assertEqual(out["limits"], {"five_hour_left": "80%", "week_left": "91%"})
        self.assertEqual(out["event_id"], "loc-1:lead")

    def test_missing_key_and_invalid_values_become_null(self):
        out = ledger.to_v2({"run": "1", "tokens": {"input": 5, "output": "x", "cached": True}})
        self.assertEqual(out["tokens"], {"input": 5, "output": None, "cached": None})
        self.assertIsNone(ledger.to_v2({"run": "1", "tokens": "many"})["tokens"])
        self.assertIsNone(ledger.to_v2({"run": "1", "tokens": [1]})["tokens"])
        self.assertIsNone(ledger.to_v2({"run": "1"})["tokens"])

    def test_input_object_not_mutated(self):
        line = {"run": "1", "tokens": {"input": 1, "output": "x"}}
        ledger.to_v2(line)
        self.assertEqual(line["tokens"], {"input": 1, "output": "x"})


if __name__ == "__main__":
    unittest.main()
