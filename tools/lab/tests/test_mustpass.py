# SPDX-License-Identifier: GPL-3.0-only
import os
import tempfile
import unittest
from unittest import mock

from helpers import OWNER  # noqa: F401  (sets sys.path)
import mustpass


class FakeGH:
    def __init__(self, user="owner", labels=("status/review",), lines=()):
        body = "## Task block\n\n```\npaths: a.py\neffort: standard\nmerge: architect\n" + \
            "".join(f"must_pass: {x}\n" for x in lines) + "```\n"
        self.issue = {"user": {"login": user}, "labels": [{"name": x} for x in labels], "body": body}
        self.calls = []

    def get(self, path, **params):
        self.calls.append(path)
        return self.issue


class MustPassTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        p = mock.patch.dict(os.environ, {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"})
        p.start()
        self.addCleanup(p.stop)

    def go(self, lines, ref="task/5-x", timeout=30, **kw):
        return mustpass.execute(FakeGH(lines=lines, **kw), ref, self.tmp.name, timeout)

    def test_pass_and_fail(self):
        code, text = self.go(["echo hi", "echo boom; exit 3"])
        self.assertEqual(code, 1)
        self.assertIn("| pass |", text)
        self.assertIn("| fail |", text)
        self.assertIn("boom", text)
        self.assertEqual(self.go(["true"])[0], 0)

    def test_untrusted_author(self):
        code, text = self.go([f"touch {self.tmp.name}/ran"], user="mallory")
        self.assertEqual(code, 0)
        self.assertFalse(os.path.exists(os.path.join(self.tmp.name, "ran")))
        self.assertIn("not trusted", text)

    def test_no_status_label(self):
        code, text = self.go(["touch ran"], labels=("bug",))
        self.assertEqual(code, 0)
        self.assertFalse(os.path.exists(os.path.join(self.tmp.name, "ran")))
        self.assertIn("status/*", text)

    def test_inputs_skipped(self):
        code, text = self.go(["ls /opt/inputs/x", "cat /nonexistent/zzz"])
        self.assertEqual(code, 0)
        self.assertIn("skipped: needs /opt/inputs/x", text)
        self.assertIn("skipped: needs /nonexistent/zzz", text)
        self.assertIn("nothing runnable", text)

    def test_non_task_branch(self):
        gh = FakeGH(lines=["false"])
        code, text = mustpass.execute(gh, "feature/x", self.tmp.name)
        self.assertEqual((code, gh.calls), (0, []))
        self.assertIn("not a task PR", text)

    def test_token_hidden(self):
        with mock.patch.dict(os.environ, {"GH_TOKEN": "sekrit"}):
            code, _ = self.go(['test -z "${GH_TOKEN+x}"'])
        self.assertEqual(code, 0)

    def test_timeout_is_failure(self):
        code, text = self.go(["sleep 30"], timeout=0.5)
        self.assertEqual(code, 1)
        self.assertIn("| timeout |", text)


if __name__ == "__main__":
    unittest.main()
