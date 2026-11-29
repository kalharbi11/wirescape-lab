# SPDX-License-Identifier: GPL-3.0-only
import unittest

import helpers  # noqa: F401  (puts tools/lab on sys.path)
from state import human_part, read_state, render_body


class StateTest(unittest.TestCase):
    def test_round_trip(self):
        st = {"cooldown": {"until": None, "reason": "hit your limit --> x <!-- y"}, "seen": ["1:ab:needs/lead"],
              "week": {"cost_usd": 1.5, "jobs": 2}}
        body = render_body("## Board\nline", st)
        self.assertEqual(read_state(body), st)
        self.assertEqual(human_part(body), "## Board\nline")
        self.assertEqual(body.count("-->"), 1)

    def test_absent_or_invalid(self):
        self.assertEqual(read_state(""), {})
        self.assertEqual(read_state(None), {})
        self.assertEqual(read_state("x <!-- lab-state\n{not json\n-->"), {})
        self.assertEqual(read_state("x <!-- lab-state\n[1, 2]\n-->"), {})
        self.assertEqual(read_state("x <!-- lab-state\n{}"), {})

    def test_last_block_wins(self):
        body = "title <!-- lab-state {\"a\": 1} -->\n" + render_body("h", {"a": 2})
        self.assertEqual(read_state(body), {"a": 2})


if __name__ == "__main__":
    unittest.main()
