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
        # 60 s since 2026-12-01 (A178): long enough for a path-filtered optional workflow to appear.
        self.assertEqual(cfg()["verdict_settle_seconds"], 60)
        self.assertEqual(self.compute([run(minutes_ago=0.25)], pushed=0.5)[0], "pending")
        self.assertEqual(self.compute([run(minutes_ago=1)], pushed=2)[0], "success")

    def test_latest_run_wins(self):
        old_red = run(conclusion="failure", minutes_ago=50, run_id=1)
        self.assertEqual(self.compute([old_red, run(minutes_ago=20, run_id=2)])[0], "success")
        self.assertEqual(self.compute([run(minutes_ago=50, run_id=1), run(conclusion="failure", minutes_ago=20,
                                                                        run_id=2)])[0], "failure")
        self.assertEqual(self.compute([run(minutes_ago=50), run(status="queued", minutes_ago=5, run_id=2)])[0],
                         "pending")

    def test_neutral_conclusion_is_pending(self):
        self.assertEqual(self.compute([run(conclusion="skipped")])[0], "pending")


if __name__ == "__main__":
    unittest.main()
