# SPDX-License-Identifier: GPL-3.0-only
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import block  # noqa: E402
import prepare  # noqa: E402

ENV = {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-agent", "GITHUB_REPOSITORY": "o/r"}
BODY = "Do the thing.\n\n## Task block\n```\npaths: engine/**\neffort: light\nmerge: lead\n" \
       "must pass: python -m unittest # all\ninputs: ledger\n```\n"


def issue(**kw):
    base = {"number": 12, "title": "Fix the Thing: now!", "state": "open", "body": BODY,
            "user": {"login": "owner"}, "labels": [{"name": "status/in-progress"}]}
    base.update(kw)
    return base


def c(body, login="lab-agent[bot]"):
    return {"body": body, "user": {"login": login}}


CLAIM = c("Claimed: builder/claude; 2026-11-28T10:00:00Z; expires 2026-11-28T12:00:00Z; "
          "branch: task/12-fix-the-thing-now; attempt: 2")


@mock.patch.dict(os.environ, ENV)
class PrepareTest(unittest.TestCase):
    cfg = block.load_config()

    def test_slug(self):
        self.assertEqual(prepare.slug("Fix the Thing: now!"), "fix-the-thing-now")
        self.assertEqual(prepare.slug("x" * 50), "x" * 40)
        self.assertEqual(prepare.slug("a" * 39 + " b"), "a" * 39)
        self.assertEqual(prepare.slug("!!!"), "task")

    def test_build_plan(self):
        task = prepare.plan(self.cfg, "build", issue(), [CLAIM])
        self.assertEqual(task["branch"], "task/12-fix-the-thing-now")
        self.assertEqual(task["attempt"], 2)
        self.assertEqual(task["tier"], "light")
        self.assertEqual(task["model"], self.cfg["tiers"]["light"]["model"])
        self.assertEqual(task["must_pass"], ["python -m unittest # all"])
        self.assertEqual(task["inputs"], ["ledger"])
        self.assertEqual(prepare.plan(self.cfg, "build", issue(), [CLAIM], tier="heavy")["model"],
                         self.cfg["tiers"]["heavy"]["model"])

    def test_build_refusals(self):
        cases = [(issue(user={"login": "stranger"}), [CLAIM], "author is not trusted"),
                 (issue(labels=[{"name": "status/ready"}]), [CLAIM], "not status/in-progress"),
                 (issue(), [CLAIM, c("Claimed: builder/claude; x", "stranger")], "not by a trusted author"),
                 (issue(), [], "missing"),
                 (issue(), [c("Claimed: builder/codex; x; branch: task/12-x")], "not builder/claude"),
                 (issue(), [c("Claimed: builder/claude; x; branch: ../evil")], "is not task/12-"),
                 (issue(body="no block"), [CLAIM], "task block"),
                 (issue(pull_request={}), [CLAIM], "pull request")]
        for iss, comments, text in cases:
            with self.subTest(text=text):
                with self.assertRaisesRegex(prepare.PrepareError, text):
                    prepare.plan(self.cfg, "build", iss, comments)

    def test_fix_plan(self):
        pr = {"number": 40, "state": "open", "user": {"login": "lab-agent[bot]"}, "body": "Closes #12\n\nnote",
              "head": {"ref": "task/12-fix-the-thing-now", "sha": "a" * 40, "repo": {"full_name": "o/r"}}}
        task = prepare.plan(self.cfg, "fix", issue(labels=[]), [], pr, "standard", 1, "red")
        self.assertEqual((task["branch"], task["pr"], task["tier"], task["reason"]),
                         ("task/12-fix-the-thing-now", 40, "standard", "red"))
        for change, text in [({"user": {"login": "x"}}, "not trusted"), ({"body": "Closes #13"}, "does not close"),
                             ({"head": {**pr["head"], "repo": {"full_name": "fork/r"}}}, "not in this repository"),
                             ({"head": {**pr["head"], "ref": "feature/x"}}, "is not task/12-")]:
            with self.subTest(text=text):
                with self.assertRaisesRegex(prepare.PrepareError, text):
                    prepare.plan(self.cfg, "fix", issue(), [], {**pr, **change}, "", 1, "red")

    def test_probe(self):
        task = prepare.plan(self.cfg, "probe", None, [])
        self.assertEqual(task["model"], self.cfg["probe"]["model"])
        self.assertEqual(prepare.build_prompt("probe", None, {}), "Reply with the single word ok.\n")

    def test_prompts(self):
        p = prepare.build_prompt("build", issue(), {"branch_exists": True, "handoff": "Handoff: half done"})
        self.assertTrue(p.startswith("You are a builder. Read docs/roles/BUILDER.md first"))
        self.assertIn("Do the thing.", p)
        self.assertIn("origin/main..HEAD", p)
        self.assertIn("Handoff: half done", p)
        p = prepare.build_prompt("fix", issue(), {"pr": 40, "reason": "red", "digest": "\n".join(["l"] * 100),
                                                  "failed_checks": [("Lab CI", "failure")]})
        self.assertTrue(p.startswith('You are a fixer. Read docs/roles/BUILDER.md ("Fixer" section) first.'))
        self.assertEqual(p.count("\nl"), 60)  # the digest is cut to 60 lines
        self.assertIn("- Lab CI: failure", p)
        self.assertIn("Merge origin/main", prepare.build_prompt("fix", issue(), {"reason": "conflict"}))
        self.assertIn("Changes requested: x", prepare.build_prompt("fix", issue(), {"reason": "review",
                                                                                  "review": "Changes requested: x"}))

    def test_latest_trusted_ignores_strangers(self):
        comments = [c("Handoff: mine"), c("Handoff: theirs", "stranger")]
        self.assertEqual(prepare.latest_trusted(comments, "Handoff:")["body"], "Handoff: mine")


if __name__ == "__main__":
    unittest.main()
