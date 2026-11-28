# SPDX-License-Identifier: GPL-3.0-only
"""Offline self-tests. No engine, hardware, LAN, audio or external packages."""
import json
from pathlib import Path
import tempfile
import unittest

import soak


class SoakTests(unittest.TestCase):
    def test_profile_shapes(self):
        for profile in soak.PROFILES:
            graph = soak.patch(profile, 9000, 9001)
            self.assertEqual(graph["format"], "wirescape.native.patch")
            self.assertFalse(graph["modules"][0]["config"]["lan"])
            self.assertEqual(graph["modules"][1]["config"]["port"], 9001)
            rows = [row for module in graph["modules"] if 10 <= module["id"] < 18
                    for row in module["config"]["rows"]]
            self.assertEqual(len(rows), 64 if profile in soak.OSC_LOAD_PROFILES else 0)
            self.assertEqual(len({row["pattern"] for row in rows}), len(rows))
            if rows:
                self.assertEqual({row["kind"] for row in rows}, {"cv", "gate"})
            midi = [m for m in graph["modules"] if m["module"] == "midi.in"]
            converter = [m for m in graph["modules"] if m["module"] == "midi.to_cv"]
            self.assertEqual(len(midi), int(profile in soak.MIDI_PROFILES))
            self.assertEqual(len(converter), len(midi))
            if midi:
                self.assertEqual(midi[0]["config"]["endpoint"], "all_enabled")
                self.assertEqual(converter[0]["parameters"]["voice_count"], 4)
                self.assertIn({"kind": "event",
                               "from": {"module": 80, "port": "midi"},
                               "to": {"module": 81, "port": "midi"}}, graph["connections"])

    def test_midi_profile_uses_injected_flag_only(self):
        for profile in soak.PROFILES:
            args = soak.sidecar_args("engine", "settings.json", profile)
            self.assertEqual(args[:5], ["engine", "--null-audio", "--bench-summary",
                                        "--settings", "settings.json"])
            self.assertEqual("--scripted-midi" in args, profile in soak.MIDI_PROFILES)
            self.assertNotIn("--confirm-midi", args)
            self.assertNotIn("--confirm-lan", args)

    def test_midi_release_panic_and_missing_counter_coverage(self):
        data = {"received": 16, "dropped": 0, "ring_full": 0,
                "malformed": 0, "send_fail": 0, "release_panics": 0}
        status = {"midi": {"counters": data}}
        self.assertEqual(soak.midi_received(status), 16)
        first = soak.counters({"status": status})
        for name in soak.MIDI_STOP_FIELDS:
            increased = dict(first)
            increased["midi." + name] += 1
            with self.assertRaises(soak.Stop) as error:
                soak.check_counters(first, increased)
            self.assertEqual(error.exception.check, "counter_rise")
        for invalid in ({"midi": {}},
                        {"midi": {"counters": {**data, "received": True}}},
                        {"midi": {"counters": {k: v for k, v in data.items()
                                              if k != "release_panics"}}}):
            with self.assertRaises(soak.Stop) as error:
                soak.midi_received(invalid)
            self.assertEqual(error.exception.check, "midi_counters_unavailable")

    def test_osc_codec(self):
        for value in (0, .2, .5, 1):
            address, got = soak.decode(soak.encode("/io/seq", value))
            self.assertEqual(address, "/io/seq")
            self.assertAlmostEqual(got, value, places=6)

    def test_kill_drop_stuck_fault_injection(self):
        self.assertEqual(soak.self_test(), ["engine_exit", "missing_echo", "stuck_gate"])

    def test_successful_sequence_and_edges(self):
        watch = soak.Watch()
        _, value = watch.send_seq(1)
        watch.send_gate(1, True)
        watch.receive(1.003, "/io/echo", value)
        watch.receive(1.005, "/io/edge", 1)
        watch.send_gate(1.020, False)
        watch.receive(1.025, "/io/edge", 0)
        watch.check(1.040)
        self.assertAlmostEqual(watch.latencies_ms[0], 3)
        self.assertFalse(watch.expected_edges)
        self.assertFalse(watch.expected_seq)

    def test_counter_rise_reset(self):
        first = soak.counters({"status": {"osc": {
            "routes": [{"module": "1", "dropped": 0}],
            "out": [{"module": "2", "dropped": 0}]},
            "midi": {"ring_full": 0}}})
        for key in ("osc.routes.1.dropped", "osc.out.2.dropped", "midi.ring_full"):
            increased = dict(first)
            increased[key] = 1
            with self.assertRaises(soak.Stop) as caught:
                soak.check_counters(first, increased)
            self.assertEqual(caught.exception.check, "counter_rise")
        soak.check_counters(first, first)
        self.assertEqual(soak.counters({"status": {"midi": {"release_panic": 0}}}),
                         {"midi.release_panic": 0})

    def test_bench_fault(self):
        stats = soak.bench_line("notice\nbench blocks=12 p99=2.2 overruns=0 faults=0 overrun_render_count=0 overrun_wake_count=0\n")
        self.assertEqual(stats["p99"], 2.2)
        soak.check_bench(stats)
        stats["overruns"] = 1
        with self.assertRaises(soak.Stop) as caught:
            soak.check_bench(stats)
        self.assertEqual(caught.exception.check, "bench_fault")

    def test_tier_baseline_and_chain(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "report.json"
            path.write_text(json.dumps({
                "status": "passed", "tier": "L0", "source_sha": "abcde",
                "profile": "osc-gates", "edit_mode": "still", "p99_ms": 7.1}))
            self.assertEqual(soak.load_baseline(path, "abcde", "osc-gates", "still"), 7.1)
            soak.check_previous(path, "L1", "abcde", "osc-gates", "still")
            with self.assertRaises(soak.Stop):
                soak.check_previous(path, "L2", "abcde", "osc-gates", "still")
            with self.assertRaises(soak.Stop):
                soak.load_baseline(path, "different", "osc-gates", "still")

    def test_expected_failure_requires_measured_edit_failure(self):
        watch = soak.Watch()
        watch.send_seq(10.0)
        watch.begin_edit(1, 10.01)
        watch.end_edit(10.03)
        with self.assertRaises(soak.Stop) as caught:
            watch.check(10.26)
        failure = {"check": caught.exception.check, "detail": caught.exception.detail}
        observation = watch.attribute_fault(caught.exception, 10.26)
        self.assertIsNotNone(observation)
        self.assertEqual(observation["edit_id"], 1)
        self.assertEqual(observation["pending_at_edit"]["sequences"], 1)
        self.assertEqual(soak.classify("config-edits", False, failure, observation)[0], "xfail")
        self.assertEqual(soak.classify("config-edits", False, failure)[0], "failed")
        self.assertEqual(soak.classify("config-edits", False, None)[0], "xpass")
        self.assertEqual(soak.classify("config-edits", True, None)[0], "passed")
        self.assertEqual(soak.classify("still", False, failure, observation)[0], "failed")

    def test_later_unrelated_sequence_fault_after_prior_edit_is_failure(self):
        watch = soak.Watch()
        _, value = watch.send_seq(10.0)
        watch.begin_edit(1, 10.01)
        watch.end_edit(10.03)
        watch.receive(10.04, "/io/echo", value)  # pre-edit in-flight seq resolved
        watch.send_seq(10.05)                     # new, unrelated sequence
        with self.assertRaises(soak.Stop) as caught:
            watch.check(10.31)
        self.assertEqual(caught.exception.check, "missing_echo")
        self.assertIsNone(watch.attribute_fault(caught.exception, 10.31))
        failure = {"check": caught.exception.check, "detail": caught.exception.detail}
        self.assertEqual(soak.classify("config-edits", False, failure)[0], "failed")

    def test_old_edit_does_not_excuse_late_fault(self):
        watch = soak.Watch()
        watch.send_seq(10)
        watch.begin_edit(1, 10.01)
        watch.end_edit(10.03)
        with self.assertRaises(soak.Stop) as caught:
            watch.check(11)
        self.assertIsNone(watch.attribute_fault(caught.exception, 11))
        failure = {"check": caught.exception.check, "detail": caught.exception.detail}
        self.assertEqual(soak.classify("config-edits", False, failure)[0], "failed")

    def test_unrelated_gate_edge_after_prior_edit_remains_failure(self):
        watch = soak.Watch()
        watch.send_seq(10)
        watch.begin_edit(1, 10.01)
        watch.end_edit(10.03)
        watch.send_gate(10.04, True)  # rising edge is *not* part of edit snapshot
        with self.assertRaises(soak.Stop) as caught:
            watch.check(10.10)
        self.assertEqual(caught.exception.check, "missing_gate_edge")
        self.assertIsNone(watch.attribute_fault(caught.exception, 10.10))

    def test_qualifying_gate_stuck_across_edit(self):
        watch = soak.Watch()
        watch.send_gate(10.0, True)
        watch.receive(10.003, "/io/edge", 1.0)
        watch.begin_edit(1, 10.01)
        watch.end_edit(10.03)
        watch.send_gate(10.04, False)
        with self.assertRaises(soak.Stop) as caught:
            watch.check(10.10)
        self.assertEqual(caught.exception.check, "stuck_gate")
        observation = watch.attribute_fault(caught.exception, 10.10)
        self.assertIsNotNone(observation)
        failure = {"check": caught.exception.check, "detail": caught.exception.detail}
        self.assertEqual(soak.classify("config-edits", False, failure, observation)[0], "xfail")

    def test_xfail_bad_shutdown_bench_remains_failure_and_retains_a2(self):
        observation = {"edit_id": 1, "fault": {"check": "missing_echo",
                                              "detail": "inflight seq 2"}}
        result = {"status": "xfail", "first_failure": {"check": "A2_expected_failure"},
                  "a2_observation": observation, "bench": None}
        bad = "bench blocks=100 overruns=1 faults=0 overrun_render_count=0 overrun_wake_count=0"
        soak.apply_shutdown_checks(result, 0, bad)
        self.assertEqual(result["status"], "failed")
        self.assertEqual(result["first_failure"]["check"], "bench_fault")
        self.assertEqual(result["a2_observation"], observation)
        self.assertEqual(result["bench"]["overruns"], 1)

    def test_xfail_missing_bench_and_exit_also_fail(self):
        for code, stderr, expected in [
            (0, "bench blocks=100 overruns=0 faults=0", "bench_missing"),
            (0, "invalid log with no bench line", "bench_missing"),
            (137, "bench blocks=10 overruns=0 faults=0 "
             "overrun_render_count=0 overrun_wake_count=0", "engine_exit"),
        ]:
            result = {"status": "xfail", "first_failure": {"check": "A2_expected_failure"},
                      "a2_observation": {"edit_id": 1}, "bench": None}
            soak.apply_shutdown_checks(result, code, stderr)
            self.assertEqual(result["status"], "failed")
            self.assertEqual(result["first_failure"]["check"], expected)
            self.assertEqual(result["a2_observation"], {"edit_id": 1})

    def test_missing_engine_writes_both_reports(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            result = soak.run_tier(path / "missing-engine", "osc-gates", "still", "L0",
                                   path, 9000, 9001, None, None, False)
            self.assertEqual(result["status"], "blocked")
            target = path / "osc-gates" / "still" / "L0"
            self.assertTrue((target / "report.json").is_file())
            self.assertTrue((target / "report.md").is_file())
            self.assertEqual(json.loads((target / "report.json").read_text())["first_failure"]["check"],
                             "engine_missing")

    def test_osc_drop_attribution_columns_and_timing(self):
        routes = lambda d, b, e: {"osc": {"routes": [
            {"module": 14, "port": 9000, "dropped": d, "budget_dropped": b, "enqueue_dropped": e},
            {"module": 1, "port": 9000, "dropped": 0}]}}
        edits = [{"serial": 1, "started_at": 30.0, "completed_at": 30.2}]
        samples = [(10.0, routes(0, 0, 0)), (29.9, routes(0, 0, 0)),
                   (30.1, routes(3, 1, 1)),    # inside edit 1: +3 (1 budget, 1 enqueue, 1 unattributed)
                   (31.0, routes(3, 1, 1)),
                   (45.0, routes(4, 2, 1))]    # +1 budget, 14.8 s after edit 1 ended
        report = soak.osc_drop_attribution(samples, edits)
        row = report["routes"]["14"]
        self.assertEqual((row["dropped"], row["budget_dropped"], row["enqueue_dropped"],
                          row["unattributed"]), (4, 2, 1, 1))
        self.assertEqual(report["routes"]["1"]["dropped"], 0)
        first, second = report["events"]
        self.assertEqual((first["route"], first["delta"], first["window"], first["edit"]),
                         ("14", 3, "inside", 1))
        self.assertEqual(second["window"], "after")
        self.assertAlmostEqual(second["offset_ms"], 14800, places=0)
        self.assertEqual(second["budget_delta"], 1)

    def test_osc_drop_attribution_without_split_is_unobserved(self):
        status = {"osc": {"routes": [{"module": 5, "dropped": 2}]}}
        report = soak.osc_drop_attribution([(1.0, status)], [])
        row = report["routes"]["5"]
        self.assertIsNone(row["budget_dropped"])
        self.assertIsNone(row["unattributed"])
        self.assertEqual(row["dropped"], 2)

    def test_attribution_does_not_change_stop_counters(self):
        status = {"osc": {"routes": [{"module": 5, "dropped": 2, "budget_dropped": 2}]}}
        self.assertEqual(soak.counters({"status": status}), {"osc.routes.5.dropped": 2})

    def test_apply_reply_parsing(self):
        ok = {"ok": True, "result": {"path": "live", "replaced": [17, 10, 10],
                                     "unapplied": [{"moduleId": 3, "paramId": "x"}]}}
        rec = soak.apply_edit_record(2, ok)
        self.assertEqual((rec["edit"], rec["path"], rec["replaced"]), (2, "live", [10, 17]))
        self.assertEqual(rec["unapplied"], 1)
        self.assertTrue(rec["observed"])
        for bad in ({"ok": True}, {"ok": True, "result": {"path": "live"}},
                    {"ok": True, "result": {"path": "live", "replaced": ["a"]}}):
            rec = soak.apply_edit_record(1, bad)
            self.assertFalse(rec["observed"])
            self.assertIsNone(rec["replaced"])
        badpath = soak.apply_edit_record(1, {"ok": True, "result": {"path": 5, "replaced": []}})
        self.assertFalse(badpath["observed"])
        self.assertIsNone(badpath["path"])
        empty = soak.apply_edit_record(1, {"ok": True, "result": {"path": "restart", "replaced": []}})
        self.assertEqual((empty["path"], empty["replaced"]), ("restart", []))

    def test_edit_columns_replaced_vs_kept(self):
        attribution = {"routes": {}, "events": [
            {"route": "10", "at_s": 30.1, "delta": 2, "budget_delta": 0, "enqueue_delta": 2,
             "window": "after", "edit": 1, "offset_ms": 101.9},
            {"route": "11", "at_s": 30.1, "delta": 3, "budget_delta": 1, "enqueue_delta": 2,
             "window": "inside", "edit": 1, "offset_ms": 0.0},
            {"route": "12", "at_s": 61.0, "delta": 1, "budget_delta": 1, "enqueue_delta": 0,
             "window": "inside", "edit": 2, "offset_ms": 0.0}]}
        edits = [{"edit": 1, "path": "live", "replaced": [10, 99], "observed": True, "unapplied": 0},
                 {"edit": 2, "path": "restart", "replaced": None, "observed": False, "unapplied": None}]
        rows = soak.edit_replaced_vs_kept(attribution, edits)
        first, second = rows
        self.assertEqual((first["edit"], first["path"], first["replaced"]), (1, "live", [10, 99]))
        self.assertEqual(first["routes"]["10"], {"dropped": 2, "budget": 0, "enqueue": 2,
                                                 "replaced": True})
        self.assertEqual(first["routes"]["11"], {"dropped": 3, "budget": 1, "enqueue": 2,
                                                 "replaced": False})
        self.assertEqual(first["dropped_on_kept"], 3)
        self.assertEqual(first["dropped_on_replaced"], 2)
        self.assertIsNone(second["replaced"])
        self.assertIsNone(second["routes"]["12"]["replaced"])
        self.assertIsNone(second["dropped_on_kept"])

    def test_apply_mode_is_a_distinct_edit_mode(self):
        self.assertTrue(soak.is_edit_mode("config-edits"))
        self.assertTrue(soak.is_edit_mode("config-edits-apply"))
        self.assertFalse(soak.is_edit_mode("still"))
        self.assertEqual(soak.edit_command("config-edits"), "loadGraph")
        self.assertEqual(soak.edit_command("config-edits-apply"), "applyGraph")
        # classification treats both edit modes alike
        self.assertEqual(soak.classify("config-edits-apply", False, None)[0], "xpass")

    def test_summary_line_carries_edit_facts_and_route_drops(self):
        result = {"edit_replaced_vs_kept": [{"edit": 1, "path": "live", "replaced": [10],
                                             "routes": {}, "dropped_on_kept": 0,
                                             "dropped_on_replaced": 0, "unapplied": 0}],
                  "osc_drop_attribution": {"routes": {"10": {"dropped": 2, "budget_dropped": 0,
                                                             "enqueue_dropped": 2, "unattributed": 0}},
                                           "events": []},
                  "messages_sent_by_route": {"10": 5}}
        line = soak.summary_line(result)
        self.assertTrue(line.startswith("SUMMARY "))
        doc = json.loads(line[len("SUMMARY "):])
        self.assertEqual(doc["edits"][0]["replaced"], [10])
        self.assertEqual(doc["routes"]["10"]["enqueue_dropped"], 2)
        self.assertEqual(doc["sent"], {"10": 5})
        self.assertNotIn("\n", line)

    def test_post_edit_observation_window(self):
        edits = [{"serial": 1, "started_at": 30.0, "completed_at": 30.2},
                 {"serial": 2, "started_at": 60.0, "completed_at": 60.25}]
        samples = [(29.0, {}), (30.1, {}), (60.5, {})]
        self.assertAlmostEqual(soak.post_edit_observed_ms(samples, edits), 250.0, places=3)
        self.assertAlmostEqual(soak.post_edit_observed_ms(samples, edits[:1]), 30300.0, places=3)
        self.assertIsNone(soak.post_edit_observed_ms(samples, []))
        self.assertIsNone(soak.post_edit_observed_ms([], edits))
        self.assertIsNone(soak.post_edit_observed_ms([(10.0, {})], edits))
        line = soak.summary_line({"post_edit_observed_ms": 250.0, "elapsed_s": 30.4,
                                  "first_failure": {"check": "unexpected_gate_edge", "detail": "0"}})
        doc = json.loads(line[len("SUMMARY "):])
        self.assertEqual((doc["post_edit_observed_ms"], doc["first_failure"]["check"]),
                         (250.0, "unexpected_gate_edge"))


if __name__ == "__main__":
    unittest.main()
