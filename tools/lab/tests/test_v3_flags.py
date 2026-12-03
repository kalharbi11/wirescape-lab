# SPDX-License-Identifier: GPL-3.0-only
"""PR-A (A227): the shipped config turns the v3 flags on; snapshot_shadow stays off."""
import unittest

from helpers import NOW, cfg, pre_v3_cfg, snapshot
import tick
from test_v3_acceptance import v3_cfg


class ShippedV3Flags(unittest.TestCase):
    def test_shipped_v3_flags(self):
        c = cfg()
        self.assertIs(c["merge_check"]["enabled"], True)
        self.assertIs(c["approval_role_marker"], True)
        self.assertIs(c["reviewer_needs_lead"], True)
        self.assertEqual(c["merge_check"]["enabled"], c["approval_role_marker"])
        self.assertIs(c["snapshot_shadow"]["enabled"], False)
        # caps from activation (owner Q3, A227): Architect 24, review 20; ceilings, not targets
        self.assertEqual((c["architect_max_runs_per_day"], c["review_max_runs_per_day"]), (24, 20))
        for key in ("lead", "surfaces", "owner_answers"):
            self.assertIsInstance(c[key]["enabled"], bool, key)

    def test_pre_v3_cfg_is_an_all_off_copy(self):
        c = pre_v3_cfg()
        for key in ("surfaces", "lead", "owner_answers", "merge_check"):
            self.assertIs(c[key]["enabled"], False, key)
        self.assertIs(c["approval_role_marker"], False)
        self.assertIs(c["reviewer_needs_lead"], False)
        c["lead"]["enabled"] = "x"
        self.assertIsInstance(cfg()["lead"]["enabled"], bool)

    def test_shipped_config_equals_the_v3_fixture_and_runs_a_tick(self):
        """The acceptance suite's v3_cfg() is the shipped config, and Tick decides with it."""
        self.assertEqual(v3_cfg(), cfg())
        actions, body, state = tick.decide(snapshot(), cfg(), NOW)
        self.assertIsInstance(actions, list)
        self.assertIsInstance(state, dict)
        self.assertIn("**Lead:** on", body)
        self.assertNotIn("Merges paused", body)  # D6: the two flags agree


if __name__ == "__main__":
    unittest.main()
