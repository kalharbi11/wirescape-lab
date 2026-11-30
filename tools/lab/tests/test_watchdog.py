# SPDX-License-Identifier: GPL-3.0-only
import unittest
from datetime import timedelta

import helpers
from helpers import NOW
from tick import iso
from watchdog import decide


def ago(minutes: float) -> str:
    return iso(NOW - timedelta(minutes=minutes))


class WatchdogTest(unittest.TestCase):
    def test_fresh_tick_is_left_alone(self):
        self.assertFalse(decide(NOW, ago(10), False, [])[0])
        self.assertFalse(decide(NOW, ago(30), False, [])[0])

    def test_stale_tick_with_no_recent_run_fires(self):
        runs = [{"status": "completed", "created_at": ago(95)}]
        self.assertTrue(decide(NOW, ago(31), False, runs)[0])
        self.assertTrue(decide(NOW, None, False, [])[0])

    def test_quiet_healthy_tick_is_not_started_twice(self):
        # Tick writes last_tick only on a change or every 30 min; a recent run means it is alive.
        runs = [{"status": "completed", "created_at": ago(8)}]
        self.assertFalse(decide(NOW, ago(38), False, runs)[0])

    def test_queued_or_running_tick_is_not_doubled(self):
        for status in ("queued", "in_progress", "waiting"):
            runs = [{"status": status, "created_at": ago(120)}]
            self.assertFalse(decide(NOW, ago(120), False, runs)[0], status)

    def test_paused_board_never_fires(self):
        self.assertFalse(decide(NOW, None, True, [])[0])


if __name__ == "__main__":
    unittest.main()
