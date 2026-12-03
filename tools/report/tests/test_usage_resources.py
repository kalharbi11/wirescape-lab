# SPDX-License-Identifier: GPL-3.0-only
"""RB-4b: usage and resources sections on a recorded board body (offline)."""
import copy
import json
import os
import re
import shutil
import sys
import tempfile
import unittest
from datetime import datetime, timedelta, timezone

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, ROOT)
from tools.report import model, usage_resources  # noqa: E402
import state as labstate  # noqa: E402  (tools/lab, read-only, same path the module uses)

with open(os.path.join(HERE, "fixtures", "board_usage.md"), encoding="utf-8") as f:
    BODY = f.read()
STATE = labstate.read_state(BODY)

NOW = datetime(2026, 12, 3, 10, 0, tzinfo=timezone.utc)  # 10 min after the fixture's last_tick


def with_state(mutate):
    """The fixture body with its lab-state altered by `mutate(state_dict)`."""
    st = copy.deepcopy(STATE)
    mutate(st)
    return labstate.render_body(labstate.human_part(BODY), st)


def figures(item):
    return {k: v for k, v in item.items() if k not in ("kind", "name")}


class UsageTest(unittest.TestCase):
    def test_figures_match_the_recorded_meters(self):
        r = usage_resources.project(BODY, NOW, ROOT)
        self.assertTrue(r["ok"])
        sec = r["sections"]["usage"]
        self.assertEqual(sec["status"], "ok")
        self.assertEqual(sec["fresh_at"], "2026-12-03T09:50:00Z")
        week, day, cp = sec["items"]
        self.assertEqual(week["kind"], "week")
        self.assertEqual(week, {"kind": "week", "jobs": 7, "tokens": 90000, "cache_read": 15000,
                                "output": 2400, "cost_usd": 3.25, "start": "2026-11-30T00:00:00Z"})
        self.assertEqual(day, {"kind": "day", "architect_runs": 1, "review_runs": 2, "reviewer_runs": 1,
                               "jobs": 3, "date": "2026-12-03"})
        self.assertEqual(cp["name"], "v2")
        self.assertEqual(cp["meter"], 0.4)
        self.assertEqual((cp["jobs"], cp["tokens"], cp["cache_read"], cp["output"]), (4, 48000, 9000, 1200))
        self.assertEqual(sec["sources"], ["lab-state"])
        model.validate(model.document("2026-12-03T10:00:00Z", "8e730ca", r["last_tick"], r["sources"],
                                      r["sections"]))

    def test_missing_figure_is_null_never_zero(self):
        def drop(st):
            del st["week"]["cost_usd"]
            del st["day"]["reviewer_runs"]
            del st["checkpoints"]["v2"]["meter"]
        sec = usage_resources.project(with_state(drop), NOW, ROOT)["sections"]["usage"]
        week, day, cp = sec["items"]
        self.assertIsNone(week["cost_usd"])
        self.assertIsNone(day["reviewer_runs"])
        self.assertIsNone(cp["meter"])
        self.assertEqual(sec["status"], "ok")

    def test_a_recorded_zero_stays_zero(self):
        def zero(st):
            st["day"]["review_runs"] = 0
        sec = usage_resources.project(with_state(zero), NOW, ROOT)["sections"]["usage"]
        self.assertEqual(sec["items"][1]["review_runs"], 0)

    def test_stale_last_tick_gives_stale_with_null_figures(self):
        late = NOW + timedelta(minutes=51)  # last_tick is 61 minutes old
        r = usage_resources.project(BODY, late, ROOT)
        sec = r["sections"]["usage"]
        self.assertEqual(sec["status"], "stale")
        self.assertTrue(r["ok"])
        for item in sec["items"]:
            self.assertTrue(all(v is None for k, v in item.items() if k not in ("kind", "name")), item)
        model.validate(model.document("2026-12-03T11:01:00Z", "8e730ca", r["last_tick"], r["sources"],
                                      r["sections"]))

    def test_last_tick_exactly_60_minutes_old_is_not_stale(self):
        sec = usage_resources.project(BODY, NOW + timedelta(minutes=50), ROOT)["sections"]["usage"]
        self.assertEqual(sec["status"], "ok")

    def test_no_lab_state_gives_ok_false(self):
        r = usage_resources.project("just a human body with no state", NOW, ROOT)
        self.assertFalse(r["ok"])
        self.assertIsNotNone(r["error"])
        src = r["sources"][0]
        self.assertEqual((src["id"], src["ok"]), ("lab-state", False))
        self.assertTrue(src["error"])
        sec = r["sections"]["usage"]
        self.assertEqual((sec["status"], sec["items"]), ("stale", []))
        model.validate(model.document("2026-12-03T10:00:00Z", "8e730ca", None, r["sources"], r["sections"]))

    def test_added_v3_checkpoint_appears(self):
        def add_v3(st):
            st["checkpoints"]["v3"] = {"cache_read": 1, "jobs": 2, "meter": None, "output": 3,
                                       "start": "2026-12-03T00:00:00Z", "tokens": 4}
        items = usage_resources.project(with_state(add_v3), NOW, ROOT)["sections"]["usage"]["items"]
        names = [i["name"] for i in items if i["kind"] == "checkpoint"]
        self.assertEqual(names, ["v2", "v3"])
        v3 = items[-1]
        self.assertEqual((v3["jobs"], v3["tokens"], v3["output"]), (2, 4, 3))
        self.assertIsNone(v3["meter"])


class ResourcesTest(unittest.TestCase):
    def test_four_links_on_a_full_checkout(self):
        sec = usage_resources.resources(ROOT)
        self.assertEqual(sec["status"], "ok")
        urls = [i["url"] for i in sec["items"]]
        self.assertEqual(len(urls), 4)
        self.assertIn("https://github.com/kalharbi11/wirescape-lab/blob/main/docs/workflow/OWNER_TEST_PLAN.md", urls)
        self.assertIn("https://github.com/kalharbi11/wirescape-lab/blob/main/docs/INSTALL.md", urls)
        self.assertIn("https://github.com/kalharbi11/wirescape-lab/blob/main/docs/workflow/OWNER_BOARD.md"
                      "#5-build-preparation-owner-q10-for-a-cli-agent-eg-haiku", urls)
        self.assertIn("https://github.com/kalharbi11/wirescape-lab/actions/workflows/ci.yml?query=branch%3Amain",
                      urls)

    def test_build_preparation_anchor_is_the_heading_slug(self):
        with open(os.path.join(ROOT, "docs", "workflow", "OWNER_BOARD.md"), encoding="utf-8") as f:
            heading = next(line for line in f if line.startswith("## 5. Build preparation"))
        # GitHub slug: lower-case, drop punctuation other than hyphens and spaces, spaces to hyphens.
        slug = re.sub(r"[^\w\- ]", "", heading[3:].strip().lower()).replace(" ", "-")
        anchor = next(link[2] for link in usage_resources.FILE_LINKS if link[0] == "Build preparation")
        self.assertEqual(anchor, slug)

    def test_missing_file_is_dropped_and_section_partial(self):
        tmp = tempfile.mkdtemp()
        try:
            os.makedirs(os.path.join(tmp, "docs", "workflow"))
            shutil.copy(os.path.join(ROOT, "docs", "INSTALL.md"), os.path.join(tmp, "docs", "INSTALL.md"))
            shutil.copy(os.path.join(ROOT, "docs", "workflow", "OWNER_BOARD.md"),
                        os.path.join(tmp, "docs", "workflow", "OWNER_BOARD.md"))
            sec = usage_resources.resources(tmp)
        finally:
            shutil.rmtree(tmp)
        self.assertEqual(sec["status"], "partial")
        titles = [i["title"] for i in sec["items"]]
        self.assertNotIn("Owner test plan", titles)
        self.assertEqual(titles, ["Install guide", "Build preparation", "Lab CI runs on main"])


if __name__ == "__main__":
    unittest.main()
