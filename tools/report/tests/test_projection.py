# SPDX-License-Identifier: GPL-3.0-only
"""RB-4a: development and workflow sections on a recorded board body (offline)."""
import os
import sys
import unittest
from datetime import datetime, timezone

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, ROOT)
from tools.report import model, projection  # noqa: E402

with open(os.path.join(HERE, "fixtures", "board_855.md"), encoding="utf-8") as f:
    BODY = f.read()

NOW = datetime(2026, 12, 3, 10, 0, tzinfo=timezone.utc)  # 10 min after the fixture's last_tick
SNAP = {
    "counts": {"status/queued": 1, "status/ready": 2, "status/in-progress": 3, "status/review": 0, "status/blocked": 1},
    "prs": [{"number": 1300, "title": "A PR", "head_sha": "abc1234", "verdict": "pass", "review": "approved", "draft": False}],
    "needs": [{"number": 1270, "title": "Old", "label": "needs/owner", "age_min": 3000.0},
              {"number": 1271, "title": "New", "label": "needs/owner", "age_min": 10.0},
              {"number": 1272, "title": "Lead", "label": "needs/lead", "age_min": 5.0}],
}


class ProjectionTest(unittest.TestCase):
    def test_counts_and_active_prs(self):
        r = projection.project(BODY, SNAP, NOW)
        self.assertTrue(r["ok"])
        dev = r["sections"]["development"]
        self.assertEqual(dev["status"], "ok")
        self.assertEqual(dev["items"][0]["by_status"]["status/in-progress"], 3)
        prs = [i for i in dev["items"] if i["kind"] == "pr"]
        self.assertEqual([(p["id"], p["head"], p["verdict"]) for p in prs], [("lab#1300", "abc1234", "pass")])
        self.assertEqual([i["id"] for i in dev["items"] if i["kind"] == "stalled"], ["lab#1270"])
        wf = r["sections"]["workflow"]["items"][0]
        self.assertEqual(wf["waiting_by_label"], {"needs/owner": 2, "needs/lead": 1})
        self.assertEqual(wf["age_min"], 10.0)
        self.assertEqual(wf["failed_dispatches"], 1)
        model.validate(model.document("2026-12-03T10:00:00Z", "8e730ca", r["last_tick"], r["sources"], r["sections"]))

    def test_missing_field_is_null_not_zero(self):
        body = BODY.replace('"failed_dispatches": 1,\n', "").replace('"main_ci_failures": 0\n', '"x": 1\n')
        wf = projection.project(body, SNAP, NOW)["sections"]["workflow"]["items"][0]
        self.assertIsNone(wf["failed_dispatches"])
        self.assertIsNone(wf["main_ci_failures"])
        snap = {"prs": [], "needs": []}  # no counts key
        r = projection.project(body, snap, NOW)
        self.assertTrue(all(v is None for v in r["sections"]["development"]["items"][0]["by_status"].values()))

    def test_stale_last_tick(self):
        late = datetime(2026, 12, 3, 11, 0, 1, tzinfo=timezone.utc)  # 70 min
        r = projection.project(BODY, SNAP, late)
        self.assertEqual(r["sections"]["development"]["status"], "stale")
        self.assertEqual(r["sections"]["workflow"]["status"], "stale")

    def test_missing_last_tick_is_stale(self):
        body = BODY.replace('"last_tick": "2026-12-03T09:50:00Z",\n', "")
        r = projection.project(body, SNAP, NOW)
        self.assertIsNone(r["last_tick"])
        self.assertEqual(r["sections"]["workflow"]["status"], "stale")

    def test_no_lab_state(self):
        r = projection.project("just a human body", SNAP, NOW)
        self.assertFalse(r["ok"])
        self.assertEqual(r["sections"]["development"]["status"], "stale")
        self.assertEqual(r["sections"]["development"]["items"], [])
        self.assertFalse(r["sources"][0]["ok"])

    def test_no_snapshot_is_partial(self):
        r = projection.project(BODY, None, NOW)
        self.assertEqual(r["sections"]["development"]["status"], "partial")
        self.assertIsNone(r["sections"]["workflow"]["items"][0]["waiting_by_label"])
        self.assertFalse(r["sources"][1]["ok"])


if __name__ == "__main__":
    unittest.main()
