# SPDX-License-Identifier: GPL-3.0-only
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import model_select as ms  # noqa: E402


def _c(login, when, body):
    return {"user": {"login": login}, "created_at": when, "body": body}


class LeadModel(unittest.TestCase):
    def test_default_is_sonnet_with_no_reason(self):
        self.assertEqual(ms.lead_model(attempts=1, fix_rounds=0, effort="standard", escalate=False,
                                       item_class=None, cfg={}), ("sonnet", None))

    def test_each_trigger_picks_opus_with_its_reason(self):
        base = dict(attempts=0, fix_rounds=0, effort="standard", escalate=False, item_class=None, cfg={})
        for over, reason in ((dict(effort="heavy"), "heavy"), (dict(escalate=True), "escalate")):
            with self.subTest(reason=reason):
                self.assertEqual(ms.lead_model(**{**base, **over}), ("opus", reason))

    def test_retired_triggers_stay_on_the_base_model(self):
        """0040 §3 step 3 (A275): attempts, fix rounds, stale and failed no longer pick Opus."""
        base = dict(attempts=0, fix_rounds=0, effort="standard", escalate=False, item_class=None, cfg={})
        for over in (dict(attempts=5), dict(fix_rounds=5), dict(item_class="stale"), dict(item_class="failed")):
            with self.subTest(over=over):
                self.assertEqual(ms.lead_model(**{**base, **over}), ("sonnet", None))

    def test_reason_order_when_several_hold(self):
        kw = dict(attempts=3, fix_rounds=3, effort="heavy", escalate=True, item_class="stale", cfg={})
        self.assertEqual(ms.lead_model(**kw)[1], "heavy")
        kw["effort"] = "standard"
        self.assertEqual(ms.lead_model(**kw)[1], "escalate")
        kw["escalate"] = False
        self.assertEqual(ms.lead_model(**kw), ("sonnet", None))

    def test_config_overrides_models(self):
        cfg = {"lead": {"model": "haiku", "escalation_model": "fable"}}
        kw = dict(fix_rounds=0, escalate=False, item_class=None, cfg=cfg)
        self.assertEqual(ms.lead_model(attempts=9, effort=None, **kw), ("haiku", None))
        self.assertEqual(ms.lead_model(attempts=0, effort="heavy", **kw), ("fable", "heavy"))

    def test_bad_inputs_do_not_raise(self):
        self.assertEqual(ms.lead_model(attempts=None, fix_rounds=-5, effort=None, escalate=None,
                                       item_class=None, cfg=None), ("sonnet", None))
        self.assertEqual(ms.lead_model(attempts=True, fix_rounds=True, effort=3, escalate="yes",
                                       item_class=7, cfg={"lead": "x"}), ("sonnet", None))
        self.assertEqual(ms.lead_model(attempts="9", fix_rounds=1.5, effort=[], escalate=0,
                                       item_class={}, cfg={"lead": {"opus_after": True, "model": 5}}),
                         ("sonnet", None))
        self.assertFalse(ms.escalation_requested(None, None, None))
        self.assertFalse(ms.escalation_requested([None, 3, {"user": None, "body": 1}], 5, 7))

    def test_escalation_comment_newer_and_trusted_only(self):
        trusted = lambda login: login == "owner"  # noqa: E731
        since = "2026-12-01T10:00:00Z"
        new = "2026-12-01T11:00:00Z"
        old = "2026-12-01T09:00:00Z"
        self.assertTrue(ms.escalation_requested([_c("owner", new, "notes\nEscalate: Opus\n")], since, trusted))
        self.assertFalse(ms.escalation_requested([_c("owner", old, "escalate: opus")], since, trusted))
        self.assertFalse(ms.escalation_requested([_c("rando", new, "escalate: opus")], since, trusted))
        self.assertFalse(ms.escalation_requested([_c("owner", new, "please escalate: opus now")], since, trusted))
        self.assertTrue(ms.escalation_requested([_c("Owner", new, "escalate: opus")], since, ["owner"]))
        self.assertTrue(ms.escalation_requested([_c("owner", old, "escalate: opus")], None, trusted))


if __name__ == "__main__":
    unittest.main()
