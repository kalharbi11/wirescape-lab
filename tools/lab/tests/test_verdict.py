# SPDX-License-Identifier: GPL-3.0-only
import unittest

from helpers import NOW, cfg, run, t
import verdict


class VerdictTest(unittest.TestCase):
    def compute(self, runs, pushed=60):
        return verdict.compute(runs, t(pushed), NOW, cfg())

    def test_pending_without_required_run(self):
        self.assertEqual(self.compute([])[0], "pending")
        self.assertEqual(self.compute([run(status="in_progress")])[0], "pending")

    def test_green(self):
        state, desc = self.compute([run()])
        self.assertEqual(state, "success")
        self.assertIn("Lab CI", desc)
        self.assertLessEqual(len(desc), 120)

    def test_red(self):
        for conclusion in ("failure", "timed_out", "cancelled", "startup_failure", "action_required"):
            state, desc = self.compute([run(conclusion=conclusion)])
            self.assertEqual(state, "failure", conclusion)
            self.assertIn("Lab CI", desc)

    def test_optional_workflow(self):
        golden = cfg()["verdict_optional_workflows"][0]
        self.assertEqual(self.compute([run()])[0], "success")  # absent optional: not applicable
        self.assertEqual(self.compute([run(), run(golden, status="in_progress", run_id=2)])[0], "pending")
        state, desc = self.compute([run(), run(golden, conclusion="failure", run_id=2)])
        self.assertEqual(state, "failure")
        self.assertIn(golden[:20], desc)
        self.assertEqual(self.compute([run(), run(golden, run_id=2)])[0], "success")

    def test_unlisted_workflow_ignored(self):
        self.assertEqual(self.compute([run(), run("Other", conclusion="failure", run_id=3)])[0], "success")

    def test_settle_window(self):
        self.assertEqual(self.compute([run(minutes_ago=2)], pushed=60)[0], "pending")
        self.assertEqual(self.compute([run(minutes_ago=4)], pushed=1)[0], "success")

    def test_latest_run_wins(self):
        old_red = run(conclusion="failure", minutes_ago=50, run_id=1)
        self.assertEqual(self.compute([old_red, run(minutes_ago=20, run_id=2)])[0], "success")
        self.assertEqual(self.compute([run(minutes_ago=50, run_id=1), run(conclusion="failure", minutes_ago=20,
                                                                        run_id=2)])[0], "failure")
        self.assertEqual(self.compute([run(minutes_ago=50), run(status="queued", minutes_ago=5, run_id=2)])[0],
                         "pending")

    def test_neutral_conclusion_is_pending(self):
        self.assertEqual(self.compute([run(conclusion="skipped")])[0], "pending")

    # --- WR-7a: applicable optional workflows by changed paths ---
    def paths(self, runs, changed, pushed=600, opt=None):
        return verdict.compute(runs, t(pushed), NOW, cfg(), changed, OPT if opt is None else opt)

    def test_missing_matching_workflow_stays_pending(self):
        state, desc = self.paths([run(minutes_ago=500)], ["engine/a.cpp"])
        self.assertEqual(state, "pending")
        self.assertIn("waiting for", desc)

    def test_matching_workflow_states(self):
        base = run(minutes_ago=500)
        self.assertEqual(self.paths([base, run(GOLDEN, status="queued", run_id=2)], ["engine/a"])[0], "pending")
        self.assertEqual(self.paths([base, run(GOLDEN, conclusion="failure", run_id=2)], ["engine/a"])[0], "failure")
        self.assertEqual(self.paths([base, run(GOLDEN, run_id=2), run(M1, run_id=3)], ["engine/a"])[0], "success")
        self.assertEqual(self.paths([base, run(GOLDEN, run_id=2)], ["engine/a"])[0], "pending")

    def test_non_matching_workflow_ignored(self):
        base = run(minutes_ago=500)
        self.assertEqual(self.paths([base, run(GOLDEN, run_id=3), run(M1, conclusion="failure", run_id=2)],
                                    ["facts/dsp/x"])[0], "success")
        self.assertEqual(self.paths([base], ["bench/m1/x"])[0], "pending")

    def test_docs_only_green_immediately(self):
        self.assertEqual(self.paths([run(minutes_ago=0)], ["docs/a.md"], pushed=0)[0], "success")
        self.assertEqual(self.paths([run(minutes_ago=0)], [], pushed=0)[0], "success")

    def test_unknown_paths_settle_from_lab_ci_time(self):
        old_commit = 600
        self.assertEqual(self.paths([run(minutes_ago=1)], None, pushed=old_commit)[0], "pending")
        self.assertEqual(self.paths([run(minutes_ago=5)], None, pushed=0)[0], "success")
        self.assertEqual(self.paths([run(minutes_ago=5)], ["engine/a"], opt={})[0], "success")

    def test_missing_timestamp_cannot_settle(self):
        for bad in (None, "", "garbage"):
            r = run(minutes_ago=500)
            r["created_at"] = bad
            self.assertEqual(self.compute([r], pushed=600)[0], "pending", bad)

    def test_naive_timestamp_is_pending_not_error(self):
        r = run(minutes_ago=500)
        r["created_at"] = "2026-12-01T12:00:00"
        state, desc = self.compute([r], pushed=600)
        self.assertEqual(state, "pending")
        self.assertIn("no run timestamp", desc)

    def test_partial_or_empty_map_falls_back_to_unknown_rule(self):
        fresh = [run(minutes_ago=0)]
        for opt in ({GOLDEN: ["docs/**"]}, {}, {GOLDEN: ["docs/**"], M1: "bad"}):
            state, desc = self.paths(fresh, ["docs/a.md"], pushed=0, opt=opt)
            self.assertEqual(state, "pending", opt)
            self.assertIn("settling", desc)
        old = [run(minutes_ago=500)]
        self.assertEqual(self.paths(old, ["docs/a.md"], opt={GOLDEN: ["docs/**"]})[0], "success")

    def test_unknown_paths_keep_existing_run_selection(self):
        base = run(minutes_ago=500)
        self.assertEqual(self.paths([base], None)[0], "success")
        self.assertEqual(self.paths([base, run(GOLDEN, status="queued", run_id=2)], None)[0], "pending")


GOLDEN = cfg()["verdict_optional_workflows"][0]
M1 = cfg()["verdict_optional_workflows"][1]
OPT = {GOLDEN: ["engine/**", "host/**", "facts/dsp/**"], M1: ["engine/**", "bench/m1/**"]}


if __name__ == "__main__":
    unittest.main()
