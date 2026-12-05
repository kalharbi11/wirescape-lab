# SPDX-License-Identifier: GPL-3.0-only
import os
import shutil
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


class PrepareTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.studio = os.path.join(self.tmp.name, "apps", "studio")
        os.makedirs(self.studio)
        open(os.path.join(self.studio, "package-lock.json"), "w").close()
        p = mock.patch.dict(os.environ, {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"})
        p.start()
        self.addCleanup(p.stop)
        os.environ.pop("WIRESCAPE_CHROMIUM", None)  # a CI host may set it; each test sets it itself
        # Playwright's Chromium: a real executable file the fake lookup reports by default
        self.exe = os.path.join(self.tmp.name, "chromium")
        with open(self.exe, "w"):
            pass
        os.chmod(self.exe, 0o755)
        self.lookup = (True, self.exe + "\n")
        self.envs = []

    def go(self, lines, fail=None):
        calls = []
        self.envs = []

        def fake(cmd, cwd, timeout, env=None):
            calls.append((cmd, cwd))
            self.envs.append((cmd, env))
            if cmd.startswith("node -e"):
                return self.lookup
            return (False, "a\nbad\n") if cmd == fail else (True, "")

        with mock.patch.object(mustpass, "run_line", fake):
            code, text = mustpass.execute(FakeGH(lines=lines), "task/5-x", self.tmp.name, 30)
        return code, text, calls

    def env_of(self, line):
        return [env for cmd, env in self.envs if cmd == line]

    def test_npm_ci_once(self):
        code, _, calls = self.go(["cd apps/studio && npm run typecheck", "cd apps/studio && npm test"])
        self.assertEqual(code, 0)
        self.assertEqual([c for c, _ in calls].count("npm ci"), 1)
        self.assertEqual(calls[0], ("npm ci", self.studio))
        self.assertFalse(any("playwright install" in c for c, _ in calls))

    def test_skipped_when_node_modules(self):
        os.makedirs(os.path.join(self.studio, "node_modules"))
        _, _, calls = self.go(["cd apps/studio && npm test"])
        self.assertNotIn("npm ci", [c for c, _ in calls])

    def test_playwright_only_when_named(self):
        _, _, calls = self.go(["cd apps/studio && npx playwright test", "cd apps/studio && npm test"])
        cmds = [c for c, _ in calls]
        self.assertEqual(cmds.count("npx playwright install --with-deps chromium"), 1)
        self.assertLess(cmds.index("npm ci"), cmds.index("npx playwright install --with-deps chromium"))

    def test_prepare_failure(self):
        code, text, calls = self.go(["cd apps/studio && npm test"], fail="npm ci")
        self.assertEqual(code, 1)
        self.assertIn("`prepare: npm ci`", text)
        self.assertIn("bad", text)
        self.assertEqual([c for c, _ in calls], ["npm ci"])

    def test_browser_path_passed_to_playwright_dir_lines(self):
        lines = ["cd apps/studio && npx playwright test", "cd apps/studio && npm test"]
        code, _, calls = self.go(lines)
        self.assertEqual(code, 0)
        self.assertIn(("node -e \"console.log(require('playwright').chromium.executablePath())\"", self.studio),
                      calls)  # the lookup runs in the prepared directory, after the install
        for line in lines:
            self.assertEqual(self.env_of(line), [{"WIRESCAPE_CHROMIUM": self.exe}])

    def test_browser_path_not_given_to_other_lines(self):
        lines = ["cd apps/studio && npx playwright test", "cd apps/other && npm test", "npm test"]
        code, _, _ = self.go(lines)
        self.assertEqual(code, 0)
        self.assertEqual(self.env_of("cd apps/other && npm test"), [None])
        self.assertEqual(self.env_of("npm test"), [None])

    def test_preset_browser_path_kept(self):
        with mock.patch.dict(os.environ, {"WIRESCAPE_CHROMIUM": "/preset/chromium"}):
            code, _, _ = self.go(["cd apps/studio && npx playwright test"])
        self.assertEqual(code, 0)
        self.assertEqual(self.env_of("cd apps/studio && npx playwright test"), [None])  # inherited unchanged

    def test_browser_lookup_failure(self):
        self.lookup = (False, "Error: Cannot find module 'playwright'\n")
        lines = ["cd apps/studio && npx playwright test", "cd apps/studio && npm test"]
        code, text, calls = self.go(lines)
        self.assertEqual(code, 1)
        self.assertIn("`prepare: playwright executablePath`", text)
        self.assertIn("Cannot find module", text)
        self.assertEqual(text.count("| skipped: prepare failed |"), 2)
        self.assertEqual([c for c, _ in calls if not c.startswith("node -e")], ["npm ci", "npx playwright install --with-deps chromium"])
        self.assertEqual([c for c, _ in calls if c in lines], [])  # neither line runs

    def test_browser_path_not_an_executable_file(self):
        plain = os.path.join(self.tmp.name, "plain")
        with open(plain, "w"):
            pass
        os.chmod(plain, 0o644)
        for bad in (os.path.join(self.tmp.name, "missing"), plain):
            self.lookup = (True, bad + "\n")
            code, text, calls = self.go(["cd apps/studio && npx playwright test"])
            self.assertEqual(code, 1, bad)
            self.assertIn("`prepare: playwright executablePath`", text)
            self.assertIn("| skipped: prepare failed |", text)
            self.assertFalse(any(c == "cd apps/studio && npx playwright test" for c, _ in calls))

    def test_no_browser_lookup_without_playwright(self):
        _, _, calls = self.go(["cd apps/studio && npm test"])
        self.assertFalse(any(c.startswith("node -e") for c, _ in calls))

    def test_outside_tree_refused(self):
        _, _, calls = self.go(["cd /abs && npx playwright test", "cd ../x && npm test", "cd a/../.. && true"])
        self.assertEqual([c for c, _ in calls if c.startswith("npm ci") or "install" in c], [])

    def test_tree_root_accepted(self):
        open(os.path.join(self.tmp.name, "package-lock.json"), "w").close()
        code, _, calls = self.go(["cd . && npm test"])
        self.assertEqual(code, 0)
        self.assertEqual(calls[0], ("npm ci", self.tmp.name))
        self.assertIn(("cd . && npm test", self.tmp.name), calls)

    def test_directory_aliases_prepared_once(self):
        code, _, calls = self.go(["cd apps/studio && npm test", "cd ./apps/studio && npm run lint",
                                  "cd apps/studio/ && npm run typecheck"])
        self.assertEqual(code, 0)
        self.assertEqual([c for c, _ in calls].count("npm ci"), 1)

    def test_outside_lockfile_never_prepared(self):
        # a real directory outside the tree (a sibling of it), reached by a symlink inside the tree
        outside = self.tmp.name + "-outside"
        os.makedirs(outside)
        self.addCleanup(shutil.rmtree, outside, True)
        open(os.path.join(outside, "package-lock.json"), "w").close()
        os.symlink(outside, os.path.join(self.tmp.name, "link"))
        sibling = "../" + os.path.basename(outside)
        lines = [f"cd {sibling} && npm test", "cd link && npm test"]
        code, text, calls = self.go(lines)
        self.assertEqual([c for c, _ in calls if c == "npm ci"], [])
        self.assertEqual([c for c, _ in calls], lines)  # the lines themselves still run
        self.assertEqual(code, 0)

    def test_playwright_install_failure(self):
        code, text, calls = self.go(["cd apps/studio && npx playwright test", "cd apps/studio && npm test"],
                                    fail="npx playwright install --with-deps chromium")
        self.assertEqual(code, 1)
        self.assertIn("`prepare: npx playwright install --with-deps chromium`", text)
        self.assertEqual([c for c, _ in calls], ["npm ci", "npx playwright install --with-deps chromium"])
        self.assertEqual(text.count("| skipped: prepare failed |"), 2)

    def test_needs_path_line_not_prepared(self):
        code, text, calls = self.go(["cd apps/studio && npx playwright test /opt/inputs/x"])
        self.assertEqual(code, 0)
        self.assertEqual(calls, [])  # no npm ci, no playwright install, and the line is skipped
        self.assertIn("skipped: needs /opt/inputs/x", text)

    def test_prepare_failure_one_row_per_line(self):
        lines = ["cd apps/studio && npm test", "cd ./apps/studio && npm run lint",
                 "cd apps/studio/ && npm run typecheck", "cd apps/studio && npx playwright test"]
        code, text, calls = self.go(lines, fail="npm ci")
        self.assertEqual(code, 1)
        self.assertEqual([c for c, _ in calls], ["npm ci"])
        self.assertEqual(text.count("| skipped: prepare failed |"), len(lines))


if __name__ == "__main__":
    unittest.main()
