# SPDX-License-Identifier: GPL-3.0-only
"""W3a (#1334): push_head's branch check is the real one; lead/run-* pushes are allowed, nothing else new.

No mock of push_head or of its validation: accepted names really push to a local bare remote.
"""
import os
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import safeio  # noqa: E402


def sh(cwd, *args):
    env = {**os.environ, "GIT_CONFIG_NOSYSTEM": "1", "GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@e",
           "GIT_COMMITTER_NAME": "t", "GIT_COMMITTER_EMAIL": "t@e"}
    return subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True, text=True, env=env).stdout


class BranchCheckTest(unittest.TestCase):
    def test_branch_re_accepts_only_task_architect_and_lead_prefixes(self):
        for ok in ("lead/run-123", "architect/run-1", "task/5-x"):
            self.assertIsNotNone(safeio.BRANCH_RE.match(ok), ok)
        for bad in ("cloud/x", "main", "lead/../x", "lead/", "leads/run-1", "lead/run-1/x"):
            self.assertIsNone(safeio.BRANCH_RE.match(bad), bad)

    def test_push_head_accepts_and_refuses_the_real_branch_check(self):
        with tempfile.TemporaryDirectory() as d:
            remote = os.path.join(d, "o", "r.git")
            os.makedirs(remote)
            sh(remote, "init", "-q", "--bare")
            work = os.path.join(d, "w")
            sh(d, "clone", "-q", remote, work)
            sh(work, "commit", "-q", "--allow-empty", "-m", "one")
            server = "file://" + d
            for branch in ("lead/run-123", "architect/run-1", "task/5-x"):
                self.assertEqual(safeio.push_head(work, branch, "SECRET", "o/r", server), "ok", branch)
                self.assertEqual(sh(remote, "rev-parse", branch), sh(work, "rev-parse", "HEAD"), branch)
            for branch in ("cloud/x", "main", "lead/../x"):
                with self.assertRaises(safeio.GitError, msg=branch) as ctx:
                    safeio.push_head(work, branch, "SECRET", "o/r", server)
                self.assertIn("refusing to push", str(ctx.exception))
                self.assertEqual(subprocess.run(["git", "-C", remote, "rev-parse", "--verify", "-q", branch],
                                                capture_output=True).returncode, 1, branch)


if __name__ == "__main__":
    unittest.main()
