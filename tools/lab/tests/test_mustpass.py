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
        code, text = self.go(["ls /opt/inputs/x"])
        self.assertEqual(code, 0)
        self.assertIn("skipped: needs /opt/inputs/x", text)
        self.assertIn("nothing runnable", text)

    def test_missing_absolute_path_runs(self):
        new = os.path.join(self.tmp.name, "made", "new.txt")
        code, text = self.go([f"mkdir -p {os.path.dirname(new)} && echo x > {new} && exit 4"])
        self.assertEqual(code, 1)
        self.assertIn("| fail |", text)
        self.assertNotIn("skipped", text)
        self.assertTrue(os.path.exists(new))

    def main_run(self, env, user="owner"):
        marker = os.path.join(self.tmp.name, "ran")
        fake = FakeGH(user=user, lines=[f"touch {marker}"])
        summary = os.path.join(self.tmp.name, "summary.md")
        env = dict(env, GITHUB_STEP_SUMMARY=summary)
        with mock.patch.dict(os.environ, env), mock.patch.object(mustpass.gh, "GitHub", return_value=fake), \
                mock.patch("sys.stdout"):
            for k in ("OWNER_LOGIN", "APP_SLUG"):
                if k not in env:
                    os.environ.pop(k, None)
            code = mustpass.main(["--repo", "o/r", "--head-ref", "task/5-x", "--tree", self.tmp.name])
        with open(summary, encoding="utf-8") as f:
            return code, os.path.exists(marker), f.read()

    def test_main_trust_config_missing(self):
        code, ran, text = self.main_run({})
        self.assertEqual((code, ran), (2, False))
        self.assertIn(mustpass.NO_TRUST, text)

    def test_main_trust_config_present_runs(self):
        code, ran, _ = self.main_run({"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"})
        self.assertEqual((code, ran), (0, True))

    def test_main_untrusted_author_with_config(self):
        code, ran, text = self.main_run({"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"}, user="mallory")
        self.assertEqual((code, ran), (0, False))
        self.assertIn("not trusted", text)

    def test_non_task_branch(self):
        gh = FakeGH(lines=["false"])
        code, text = mustpass.execute(gh, "feature/x", self.tmp.name)
        self.assertEqual((code, gh.calls), (0, []))
        self.assertIn("not a task PR", text)

    def test_token_hidden(self):
        with mock.patch.dict(os.environ, {"GH_TOKEN": "sekrit"}):
            code, _ = self.go(['test -z "${GH_TOKEN+x}"'])
        self.assertEqual(code, 0)

    def test_trust_settings_hidden(self):
        code, _ = self.go(['test -z "${OWNER_LOGIN+x}" && test -z "${APP_SLUG+x}" && test -z "${AGENT_APP_SLUG+x}"'])
        self.assertEqual(code, 0)

    def test_timeout_is_failure(self):
        code, text = self.go(["sleep 30"], timeout=0.5)
        self.assertEqual(code, 1)
        self.assertIn("| timeout |", text)


    # --- #1435: app dependencies are installed before the lines that need them ---------------------
    def app_tree(self, *apps):
        for app in apps:
            os.makedirs(os.path.join(self.tmp.name, "apps", app), exist_ok=True)
            open(os.path.join(self.tmp.name, "apps", app, "package-lock.json"), "w").close()

    def fake_tools(self):
        """npm, npx and node stand-ins on PATH: they log each call (and whether GH_TOKEN leaked) to calls.log."""
        bindir = os.path.join(self.tmp.name, "fakebin")
        os.makedirs(bindir)
        log = os.path.join(self.tmp.name, "calls.log")
        for tool in ("npm", "npx", "node"):
            path = os.path.join(bindir, tool)
            with open(path, "w") as f:
                f.write("#!/bin/sh\n"
                        f'echo "$(basename "$PWD") {tool} $* token=${{GH_TOKEN-unset}}" >> {log}\n'
                        + ("echo WIRESCAPE_CHROMIUM=/fake/chrome\n" if tool == "node" else ""))
            os.chmod(path, 0o755)
        p = mock.patch.dict(os.environ, {"PATH": bindir + os.pathsep + os.environ["PATH"], "GH_TOKEN": "sekrit"})
        p.start()
        self.addCleanup(p.stop)
        return log

    def read(self, log):
        with open(log) as f:
            return f.read().splitlines()

    def test_setup_steps_pure(self):
        self.app_tree("studio", "desktop")
        t = self.tmp.name
        self.assertEqual(mustpass.setup_steps(["python tools/dev.py test"], t), [])
        self.assertEqual(mustpass.setup_steps(["cd apps/studio && npm run typecheck"], t),
                         ["cd apps/studio && npm ci --no-audit --no-fund"])
        steps = mustpass.setup_steps(["cd apps/studio && npx playwright test tests/a.spec.ts"], t)
        self.assertEqual(steps, ["cd apps/studio && npm ci --no-audit --no-fund", mustpass.STUDIO_BROWSER])
        self.assertEqual(mustpass.setup_steps(["npm test --prefix apps/studio"], t)[-1], mustpass.STUDIO_BROWSER)
        self.assertEqual(mustpass.setup_steps(["cd apps/desktop && xvfb-run -a npm test"], t),
                         ["cd apps/studio && npm ci --no-audit --no-fund",
                          "cd apps/desktop && npm ci --no-audit --no-fund", mustpass.STUDIO_BROWSER])
        # Named only as a file under another tree, or only in a skipped line: nothing installed.
        self.assertEqual(mustpass.setup_steps(["grep x docs/apps/studio.md", "ls /opt/inputs/apps/studio"], t), [])

    def test_setup_needs_lockfile(self):
        self.assertEqual(mustpass.setup_steps(["cd apps/studio && npm run typecheck"], self.tmp.name), [])

    def test_setup_runs_first_without_token_and_hands_chromium(self):
        self.app_tree("studio")
        log = self.fake_tools()
        code, text = self.go(["cd apps/studio && npm run typecheck",
                              'cd apps/studio && npx playwright test x && test "$WIRESCAPE_CHROMIUM" = /fake/chrome'])
        self.assertEqual(code, 0, text)
        calls = self.read(log)
        self.assertEqual(calls[0], "studio npm ci --no-audit --no-fund token=unset")
        self.assertEqual(calls[1], "studio npx playwright install --with-deps chromium token=unset")
        self.assertIn("studio npm run typecheck token=unset", calls)
        self.assertIn("| `setup: cd apps/studio && npm ci --no-audit --no-fund` | pass |", text)
        self.assertNotIn("nothing runnable", text)

    def test_setup_failure_is_red_and_lines_still_report(self):
        self.app_tree("studio")
        self.fake_tools()
        bindir = os.path.join(self.tmp.name, "fakebin")
        with open(os.path.join(bindir, "npm"), "w") as f:
            f.write('#!/bin/sh\n[ "$1" = ci ] && { echo "npm ERR! lock out of date"; exit 1; }\nexit 0\n')
        code, text = self.go(["cd apps/studio && npm run typecheck"])
        self.assertEqual(code, 1)
        self.assertIn("| `setup: cd apps/studio && npm ci --no-audit --no-fund` | fail |", text)
        self.assertIn("lock out of date", text)
        self.assertIn("| `cd apps/studio && npm run typecheck` | pass |", text)

    def test_setup_only_is_not_runnable(self):
        self.app_tree("studio")
        self.fake_tools()
        code, text = self.go(["ls /opt/inputs/x", "true"])
        self.assertNotIn("setup:", text)
        self.assertEqual(code, 0)


if __name__ == "__main__":
    unittest.main()
