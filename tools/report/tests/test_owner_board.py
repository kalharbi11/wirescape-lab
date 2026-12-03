# SPDX-License-Identifier: GPL-3.0-only
"""RB-5a: owner_board.py on one recorded bundle (offline)."""
import contextlib
import io
import json
import os
import sys
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, ROOT)
from tools.report import model, owner_board  # noqa: E402

FIXTURE = os.path.join(HERE, "fixtures", "live_d1.json")
D1 = ("owner_actions", "development", "merges", "workflow", "usage", "resources")


def run(*args):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = owner_board.main(["--fixture", FIXTURE, *args])
    return code, out.getvalue(), err.getvalue()


def doc():
    code, out, _ = run("--json")
    assert code == 0
    return json.loads(out)


class OwnerBoardTest(unittest.TestCase):
    def test_json_validates(self):
        model.validate(doc())

    def test_d1_sections_present_rest_not_implemented(self):
        secs = doc()["sections"]
        self.assertEqual(set(secs), set(model.SECTION_NAMES))
        for n, s in secs.items():
            if n in D1:
                self.assertEqual(s["status"], "ok", n)
            else:
                self.assertEqual(s["status"], "not_implemented", n)
        self.assertEqual(doc()["repo_sha"], "8e730ca")
        self.assertEqual(doc()["last_tick"], "2026-12-03T09:50:00Z")

    def test_markdown_headings_and_no_not_implemented(self):
        _, md, _ = run("--markdown")
        for h in ("Owner actions", "Development", "Merges", "Workflow", "Usage", "Resources"):
            self.assertIn("\n## %s\n" % h, md)
        self.assertEqual(md.count("\n## "), 6)
        for h in ("Milestones", "Builds", "Modules", "Decisions", "not_implemented"):
            self.assertNotIn(h, md)
        self.assertIn("(https://github.com/kalharbi11/wirescape-lab/issues/1241)", md)

    def test_null_renders_unknown_not_zero(self):
        d = doc()
        week = d["sections"]["usage"]["items"][0]
        self.assertIsNone(week["cost_usd"])
        _, md, _ = run("--markdown")
        self.assertIn("cost_usd unknown", md)
        self.assertIn("review unknown", md)
        self.assertNotIn("cost_usd 0", md)

    def test_collector_failure_is_isolated(self):
        with mock.patch.object(owner_board.owner, "build_owner_actions", side_effect=RuntimeError("boom")):
            d = doc()
            _, md, _ = run("--markdown")
        src = {s["id"]: s for s in d["sources"]}
        self.assertFalse(src["owner_actions"]["ok"])
        self.assertIn("boom", src["owner_actions"]["error"])
        self.assertEqual(d["sections"]["owner_actions"]["status"], "stale")
        for n in D1[1:]:
            self.assertEqual(d["sections"][n]["status"], "ok", n)
        self.assertTrue(all(src[i]["ok"] for i in src if i != "owner_actions"))
        self.assertIn("Source `owner_actions` failed: RuntimeError: boom", md)

    def test_invalid_document_exits_nonzero_with_empty_stdout(self):
        with mock.patch.object(owner_board.model, "validate", side_effect=model.ValidationError("bad")):
            code, out, err = run("--json", "--markdown")
        self.assertNotEqual(code, 0)
        self.assertEqual(out, "")
        self.assertIn("bad", err)

    def test_deterministic(self):
        self.assertEqual(run("--json", "--markdown"), run("--json", "--markdown"))


if __name__ == "__main__":
    unittest.main()
