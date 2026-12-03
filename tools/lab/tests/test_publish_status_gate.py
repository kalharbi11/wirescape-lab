# SPDX-License-Identifier: GPL-3.0-only
"""W2p (a): a PR whose handoff Status is not `done` is held with needs/lead and one comment."""
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(__file__))
import publish  # noqa: E402
from test_publish import BUILD, FIX, FakeGitHub  # noqa: E402

USAGE = publish.sanitise_usage({"model": "haiku", "num_turns": 4, "tokens": {"input": 1}, "cost_usd": 0.1})

# The Status line of #1268, which merged with a red must_pass and no approval.
STATUS_1268 = ("**Status:** partial. The probe fix is done, but `must_pass` is still red because of one test that "
               "was already failing at `main` and needs a file outside my paths (`facts/`")
HANDOFF_1268 = STATUS_1268 + "`).\n**Done:** the probe fix\n**Tests:** must_pass red\n**Not verified:** none\n**Next:** none\n"

NEWEST_20 = {
    1277: "done", 1275: "done", 1269: "done", 1267: "done", 1268: STATUS_1268[len("**Status:** "):],
    1265: "done", 1264: "done", 1261: "done", 1254: "done", 1257: "done", 1252: "done", 1247: "done",
    1248: "done", 1241: "done", 1237: "done (committed locally on the task branch; not pushed and no PR opened)",
    1229: "done", 1227: "done", 1225: "done", 1222: "done", 1219: "done",
}


def run(task, handoff):
    outcome = "pr_opened" if task["mode"] == "build" else "fix_pushed"
    gh = FakeGitHub({"/repos/{repo}/pulls": []})
    with mock.patch.object(publish, "push_head", return_value="ok"):
        publish.execute(gh, task, USAGE, {"outcome": outcome, "push": True, "bad_files": []}, handoff, "/w", "T",
                        "b" * 40)
    pr = 41 if task["mode"] == "build" else 40
    held = {"labels": ["needs/lead"]} in [b for _, p, b in gh.calls if p == f"/repos/{{repo}}/issues/{pr}/labels"]
    held_comments = [b["body"] for _, p, b in gh.calls
                     if p == f"/repos/{{repo}}/issues/{pr}/comments" and b["body"].startswith("Held for the lead")]
    return held, held_comments


class StatusGateTest(unittest.TestCase):
    def test_modes(self):
        for task in (BUILD, FIX):
            for handoff, word in (("**Status:** partial\n**Done:** x", "partial"),
                                  ("**Status:** blocked\n**Done:** x", "blocked"),
                                  ("**Status:** Partial.\n", "partial"),
                                  ("**Done:** x\n", None), ("", None)):
                with self.subTest(mode=task["mode"], word=word, handoff=handoff):
                    held, comments = run(task, handoff)
                    self.assertTrue(held)
                    self.assertEqual(len(comments), 1)
                    self.assertIn(f"`{word}`" if word else "no Status field", comments[0])

    def test_done_changes_nothing(self):
        for task in (BUILD, FIX):
            for handoff in ("**Status:** done\n**Done:** x", "**Status:** Done.", "**Status:** done (local only)"):
                with self.subTest(mode=task["mode"], handoff=handoff):
                    self.assertEqual(run(task, handoff), (False, []))

    def test_1268_handoff_is_held(self):
        for task in (BUILD, FIX):
            held, comments = run(task, HANDOFF_1268)
            self.assertTrue(held)
            self.assertIn("`partial`", comments[0])

    def test_replay_of_the_20_newest_merged_prs(self):
        held = [n for n, status in NEWEST_20.items() if run(BUILD, f"**Status:** {status}")[0]]
        self.assertEqual(held, [1268])


if __name__ == "__main__":
    unittest.main()
