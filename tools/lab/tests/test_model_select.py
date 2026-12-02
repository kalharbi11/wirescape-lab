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
        for over, reason in ((dict(attempts=2), "attempts"), (dict(fix_rounds=2), "fix_rounds"),
                             (dict(effort="heavy"), "heavy"), (dict(escalate=True), "escalate"),
                             (dict(item_class="stale"), "stale"), (dict(item_class="failed"), "failed")):
            with self.subTest(reason=reason):
                self.assertEqual(ms.lead_model(**{**base, **over}), ("opus", reason))

    def test_reason_order_when_several_hold(self):
        kw = dict(attempts=3, fix_rounds=3, effort="heavy", escalate=True, item_class="stale", cfg={})
        self.assertEqual(ms.lead_model(**kw)[1], "attempts")
        kw["attempts"] = 0
        self.assertEqual(ms.lead_model(**kw)[1], "fix_rounds")
        kw["fix_rounds"] = 0
        self.assertEqual(ms.lead_model(**kw)[1], "heavy")
        kw["effort"] = "standard"
        self.assertEqual(ms.lead_model(**kw)[1], "escalate")
        kw["escalate"] = False
        self.assertEqual(ms.lead_model(**kw)[1], "stale")

    def test_config_overrides_models_and_threshold(self):
        cfg = {"lead": {"model": "haiku", "escalation_model": "fable", "opus_after": 3}}
        kw = dict(fix_rounds=0, effort=None, escalate=False, item_class=None, cfg=cfg)
        self.assertEqual(ms.lead_model(attempts=2, **kw), ("haiku", None))
        self.assertEqual(ms.lead_model(attempts=3, **kw), ("fable", "attempts"))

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
