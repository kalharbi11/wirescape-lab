# SPDX-License-Identifier: GPL-3.0-only
"""PR-A (A227): the shipped config turns the v3 flags on; snapshot_shadow stays off."""
import unittest

from helpers import cfg, pre_v3_cfg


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


if __name__ == "__main__":
    unittest.main()
