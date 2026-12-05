# SPDX-License-Identifier: GPL-3.0-only
"""W1 QFILL (0039 §3.2): a low queue wakes the Lead once per refill window; the pack says why."""
import unittest
from datetime import timedelta

from helpers import BOARD, NOW, issue, snapshot, t
import tick
import architect_pack
from test_tick_lead_wake import arch_dispatches, lead_dispatches, on_cfg, run  # noqa: F401


def queued(n):
    return [issue(100 + i, status="status/queued") for i in range(n)]


class QueueWakeTest(unittest.TestCase):
    def wake(self, c=None, issues=(), state=None, labels=()):
        c = c or on_cfg()
        state = dict(state or {})
        state.setdefault("architect", {"last_run_at": t(60)})
        return tick.decide(snapshot(issues=list(issues), state=state, board_labels=list(labels)), c, NOW)

    def test_fires_below_queue_low(self):
        c = on_cfg()
        actions, _, st = self.wake(c, queued(c["queue_low"] - 1))
        got = lead_dispatches(actions)
        self.assertEqual(len(got), 1)
        self.assertEqual(got[0]["inputs"]["reason"], "queue")
        self.assertTrue(any(k.startswith("queue:") for k in st["lead"]["seen"]))

    def test_once_per_window(self):
        c = on_cfg()
        _, _, st = self.wake(c)
        st["lead"]["dispatched_at"] = t(60)  # past the gap; same bucket
        st["lead"]["last_run_at"] = t(55)
        again = tick.decide(snapshot(state=st), c, NOW + timedelta(minutes=1))[0]
        self.assertEqual(lead_dispatches(again), [])

    def test_next_window_fires_again(self):
        c = on_cfg(queue_refill_minutes=30)
        _, _, st = self.wake(c)
        st["lead"]["dispatched_at"] = t(60)
        st["lead"]["last_run_at"] = t(55)
        later = tick.decide(snapshot(state=st), c, NOW + timedelta(minutes=31))[0]
        self.assertEqual(len(lead_dispatches(later)), 1)

    def test_not_when_exhausted(self):
        self.assertEqual(lead_dispatches(self.wake(state={"flags": {"queue_exhausted": True}})[0]), [])

    def test_not_when_paused(self):
        self.assertEqual(lead_dispatches(self.wake(labels=["agents/paused"])[0]), [])

    def test_not_in_cooldown(self):
        st = {"cooldown": {"since": t(10), "until": tick.iso(NOW).replace("15:00", "18:00")}}
        self.assertEqual(lead_dispatches(self.wake(state=st)[0]), [])

    def test_not_when_lead_disabled(self):
        c = on_cfg()
        c["lead"]["enabled"] = False
        self.assertEqual(lead_dispatches(self.wake(c)[0]), [])

    def test_not_at_queue_low(self):
        c = on_cfg()
        self.assertEqual(lead_dispatches(self.wake(c, queued(c["queue_low"]))[0]), [])


class QueuePackLineTest(unittest.TestCase):
    LINE = "Queue low: 3 of 18 open. File from TASKS 'Not filed yet' and proposals/0039 §4 (SR27), two tasks ahead per lane."

    def test_line_only_with_queue_line(self):
        self.assertIn(self.LINE, architect_pack.render_readme("lead", [], set(), "queue", queue_line=self.LINE))
        self.assertNotIn("Queue low", architect_pack.render_readme("lead", [], set(), "item"))


if __name__ == "__main__":
    unittest.main()
