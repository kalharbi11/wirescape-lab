# SPDX-License-Identifier: GPL-3.0-only
import json
import os
import sys
import tempfile
import unittest
from unittest import mock
from datetime import datetime, timezone

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import usage  # noqa: E402

NOW = datetime(2026, 11, 28, 18, 0, tzinfo=timezone.utc)  # Sat 13:00 ET


def assistant(text=None, tools=(), usage_=None, parent=None):
    content = [{"type": "text", "text": text}] if text else []
    content += [{"type": "tool_use", "name": n, "input": i} for n, i in tools]
    return {"type": "assistant", "parent_tool_use_id": parent,
            "message": {"content": content, "usage": usage_ or {}}}


def result(text="done", **kw):
    ev = {"type": "result", "subtype": "success", "is_error": False, "num_turns": 3, "duration_ms": 1000,
          "duration_api_ms": 800, "total_cost_usd": 0.5, "result": text,
          "usage": {"input_tokens": 10, "output_tokens": 20, "cache_creation_input_tokens": 30,
                    "cache_read_input_tokens": 40}}
    ev.update(kw)
    return ev


class UsageTest(unittest.TestCase):
    def test_plain_run(self):
        events = [assistant("hi", [("Bash", {"command": "git status"}), ("Bash", {"command": "git log"}),
                                   ("Read", {}), ("Agent", {})],
                            {"input_tokens": 5, "cache_read_input_tokens": 100, "cache_creation_input_tokens": 7}),
                  assistant(None, [("Bash", {"command": "ls"})], {"input_tokens": 999999}, parent="toolu_1"),
                  result()]
        u, text = usage.summarise(events, {"model": "sonnet"}, NOW)
        self.assertEqual(text, "done")
        self.assertEqual(u["model"], "sonnet")
        self.assertEqual(u["tokens"], {"input": 10, "output": 20, "cache_write": 30, "cache_read": 40})
        self.assertEqual(u["peak_context"], 112)  # the subagent turn does not count
        self.assertEqual(u["tools"], {"Bash": 3, "Read": 1, "Agent": 1})
        self.assertEqual(u["bash_top"], ["git", "ls"])
        self.assertEqual(u["subagents"], 1)
        self.assertFalse(u["limit"]["hit"])
        self.assertFalse(u["result_missing"])

    def test_subagent_usage_only_in_model_usage(self):
        mu = {"claude-sonnet": {"inputTokens": 1, "outputTokens": 2, "cacheCreationInputTokens": 3,
                                "cacheReadInputTokens": 4, "costUSD": 0.1},
              "claude-opus": {"inputTokens": 10, "outputTokens": 20, "cacheCreationInputTokens": 30,
                              "cacheReadInputTokens": 40, "costUSD": 0.9}}
        u, _ = usage.summarise([result(modelUsage=mu)], {}, NOW)
        self.assertEqual(u["tokens"], {"input": 11, "output": 22, "cache_write": 33, "cache_read": 44})
        self.assertEqual(u["model"], "claude-opus")
        self.assertEqual(u["by_model"]["claude-sonnet"]["cost_usd"], 0.1)

    def test_limit_text_with_reset(self):
        ev = result("You've hit your session limit · resets 3:45pm", is_error=True)
        u, _ = usage.summarise([ev], {}, NOW)
        self.assertTrue(u["limit"]["hit"])
        self.assertEqual(u["limit"]["kind"], "session")
        self.assertEqual(u["limit"]["resets_at"], "2026-11-28T20:45:00Z")

    def test_limit_weekday_reset(self):
        ev = result("Claude usage limit reached for the week, resets Mon 12:00am", is_error=True)
        u, _ = usage.summarise([ev], {}, NOW)
        self.assertEqual(u["limit"]["kind"], "weekly")
        self.assertEqual(u["limit"]["resets_at"], "2026-11-30T05:00:00Z")

    def test_unparsable_reset_is_null(self):
        u, _ = usage.summarise([result("You've hit your limit, resets soon", is_error=True)], {}, NOW)
        self.assertTrue(u["limit"]["hit"])
        self.assertIsNone(u["limit"]["resets_at"])

    def test_long_successful_handoff_discussing_limits_is_not_a_limit(self):
        text = "Implemented usage limit detection.\n" + "x" * 400
        u, _ = usage.summarise([result(text)], {}, NOW)
        self.assertFalse(u["limit"]["hit"])

    def test_rejected_rate_limit_event(self):
        events = [{"type": "system", "subtype": "api_retry", "error": "rate_limit", "attempt": 1,
                   "retry_delay_ms": 500, "secret": "x"},
                  {"type": "rate_limit_event", "rate_limit_info": {"status": "rejected", "resetsAt": 1764360000,
                                                                   "rateLimitType": "seven_day"}}]
        u, _ = usage.summarise(events, {}, NOW)
        self.assertTrue(u["limit"]["hit"])
        self.assertEqual(u["limit"]["kind"], "weekly")
        self.assertEqual(u["limit"]["resets_at"], "2025-11-28T20:00:00Z")
        self.assertEqual(len(u["rate_limit_events"]), 2)
        self.assertNotIn("secret", u["rate_limit_events"][0])
        self.assertTrue(u["result_missing"])

    def test_cache_write_tier_counts_each_message_once(self):
        def msg(mid, five, hour, **kw):
            ev = assistant("x", usage_={"cache_creation": {"ephemeral_5m_input_tokens": five,
                                                           "ephemeral_1h_input_tokens": hour}}, **kw)
            ev["message"]["id"] = mid
            return ev
        # one message streamed as two events (same id), then a subagent message and a message without cache_creation
        events = [msg("m1", 10, 100), msg("m1", 10, 100), msg("m2", 1, 2, parent="toolu_1"),
                  assistant("y", usage_={"input_tokens": 3}), result()]
        u, _ = usage.summarise(events, {}, NOW)
        self.assertEqual(u["cache_write_tier"], {"5m": 11, "1h": 102})

    def test_cache_write_tier_null_without_cache_creation(self):
        u, _ = usage.summarise([assistant("x", usage_={"cache_creation_input_tokens": 7}), result()], {}, NOW)
        self.assertIsNone(u["cache_write_tier"])
        self.assertIsNone(usage.summarise([], {}, NOW)[0]["cache_write_tier"])

    def test_rate_limit_last_is_the_last_event(self):
        evs = [{"type": "rate_limit_event", "rate_limit_info": {"utilization": i}} for i in range(7)]
        evs.insert(3, {"type": "system", "subtype": "api_retry", "error": "rate_limit", "attempt": 1})
        u, _ = usage.summarise(evs + [result()], {}, NOW)
        self.assertEqual(len(u["rate_limit_events"]), 5)
        self.assertEqual(u["rate_limit_last"], {"type": "rate_limit_event", "rate_limit_info": {"utilization": 6}})
        self.assertIsNone(usage.summarise([result()], {}, NOW)[0]["rate_limit_last"])

    def test_missing_result(self):
        u, text = usage.summarise([assistant("working")], {"model": "haiku"}, NOW)
        self.assertTrue(u["result_missing"])
        self.assertTrue(u["is_error"])
        self.assertEqual(text, "")
        self.assertEqual(u["tokens"]["input"], 0)

    def test_cut_handoff(self):
        self.assertEqual(usage.cut_handoff("a\nb"), "a\nb")
        cut = usage.cut_handoff("\n".join(str(i) for i in range(100)))
        self.assertIn("[... cut", cut)
        self.assertLessEqual(len(usage.cut_handoff("y" * 9000)), usage.HANDOFF_CHARS)

    def test_main_ignores_bad_lines(self):
        with tempfile.TemporaryDirectory() as d:
            stream = os.path.join(d, "s.jsonl")
            with open(stream, "w") as f:
                f.write("not json\n" + json.dumps(result("hand off")) + "\n")
            old = os.environ.pop("GITHUB_STEP_SUMMARY", None)
            try:
                with open(os.devnull, "w") as null:
                    sys.stdout, saved = null, sys.stdout
                    try:
                        self.assertEqual(usage.main(["--stream", stream, "--out", d]), 0)
                    finally:
                        sys.stdout = saved
            finally:
                if old is not None:
                    os.environ["GITHUB_STEP_SUMMARY"] = old
            with open(os.path.join(d, "handoff.md")) as f:
                self.assertEqual(f.read(), "hand off")
            with open(os.path.join(d, "usage.json")) as f:
                self.assertEqual(json.load(f)["num_turns"], 3)


    def test_forged_stream_prints_one_line_and_does_not_crash(self):
        forged = {"type": "result", "result": "x", "num_turns": "3\n::error::forged", "total_cost_usd": "lots",
                  "modelUsage": {"m\n::add-mask::x": {"costUSD": "1"}}}
        with tempfile.TemporaryDirectory() as d:
            stream = os.path.join(d, "s.jsonl")
            with open(stream, "w") as f:
                f.write(json.dumps(forged) + "\n")
            summ = os.path.join(d, "summary.md")
            out = os.path.join(d, "stdout.txt")
            with mock.patch.dict(os.environ, {"GITHUB_STEP_SUMMARY": summ}), open(out, "w") as handle:
                sys.stdout, saved = handle, sys.stdout
                try:
                    self.assertEqual(usage.main(["--stream", stream, "--out", d]), 0)
                finally:
                    sys.stdout = saved
            for path in (out, summ):
                with open(path) as f:
                    self.assertEqual(len(f.read().splitlines()), 1)

if __name__ == "__main__":
    unittest.main()
