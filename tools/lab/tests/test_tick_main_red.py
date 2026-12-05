# SPDX-License-Identifier: GPL-3.0-only
"""TICK-EV (A254 follow-up): red-run checks count only runs the head's own code produced."""
import unittest

from helpers import HEAD, NOW, cfg, comment, issue, ops, pr, run, snapshot, t
import tick

FOREIGN = {**run(name="Cloud wake", conclusion="startup_failure", run_id=99), "event": "pull_request_target"}


class OwnRunsTest(unittest.TestCase):
    def test_red_on_main_ignores_foreign_run(self):
        p = pr(10, 1, runs=[run(conclusion="failure", run_id=77), FOREIGN])
        t_ = tick._Decider.__new__(tick._Decider)
        t_.snap = {"main_runs": {"Lab CI": {"id": 900, "conclusion": "failure"}}}
        out = t_.red_on_main(p)
        self.assertEqual([n for n, _ in out], ["Lab CI"])

    def test_foreign_run_alone_makes_no_pr_red(self):
        class GH:
            def get(self, *a, **k):
                raise AssertionError("main must not be read")
        p = pr(10, 1, runs=[run(), FOREIGN])
        self.assertEqual(tick._main_facts(GH(), [p]), {})

    def test_infra_rerun_never_targets_foreign_run(self):
        st = {"fix_dispatched": {"10": HEAD}, "fix_dispatched_at": {"10": t(30)}}
        snap = snapshot(issues=[issue(1, "status/review", effort="light")],
                        prs=[pr(10, 1, labels=["fix-round/1"], comments=[comment("INFRA: runner lost", 5)],
                                runs=[run(conclusion="failure", run_id=77), FOREIGN])], state=st, flight=[])
        actions, _, _ = tick.decide(snap, cfg(), NOW)
        self.assertEqual(ops(actions, "rerun_failed"), [{"op": "rerun_failed", "run_id": 77}])


if __name__ == "__main__":
    unittest.main()
