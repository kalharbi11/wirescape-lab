# SPDX-License-Identifier: GPL-3.0-only
"""agent-build.yml guards that a builder job depends on (A162: #963 placeholders, #950 read-only inputs)."""
import os
import re
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
WORKFLOW = os.path.join(ROOT, ".github", "workflows", "agent-build.yml")


def steps():
    """The model job's steps as (name, text) pairs; plain text, so no YAML library is needed."""
    with open(WORKFLOW, encoding="utf-8") as f:
        text = f.read()
    model = text.split("\n  model:\n", 1)[1].split("\n  publish:\n", 1)[0]
    parts = re.split(r"\n      - (?=name:|uses:)", model)[1:]
    out = []
    for part in parts:
        m = re.match(r"name: (.*)", part)
        out.append((m.group(1).strip() if m else "", part))
    return out


def step(name_start):
    for i, (name, text) in enumerate(steps()):
        if name.startswith(name_start):
            if_line = re.search(r"^        if: (.*)$", text, re.M)
            return i, {"run": text, "if": if_line.group(1) if if_line else "", "text": text}
    raise AssertionError(f"no step starting {name_start!r}")


class PlaceholderTest(unittest.TestCase):
    def test_work_tree_gets_a_valid_untracked_root_package_json(self):
        _, s = step("Work tree")
        run = s["run"]
        self.assertIn('{"private": true}', run)
        self.assertIn("/package.json", run)
        self.assertIn(".git/info/exclude", run)
        self.assertIn("[ ! -e package.json ]", run)  # never overwrite a tracked one


class ReadOnlyInputsTest(unittest.TestCase):
    def test_inputs_are_fetched_before_the_egress_limit_and_the_model(self):
        i_inputs, s = step("Read-only inputs")
        i_egress, _ = step("Egress limit")
        i_model, _ = step("Model run")
        self.assertLess(i_inputs, i_egress)
        self.assertLess(i_egress, i_model)
        self.assertIn("wirescape-test", s["if"])
        self.assertIn("wirescape-headless", s["if"])
        self.assertIn("probe", s["if"])

    def test_inputs_step_is_read_only_public_and_records_the_sha(self):
        _, s = step("Read-only inputs")
        run = s["run"]
        self.assertIn("https://github.com/kalharbi11/$name.git", run)
        self.assertNotIn("TOKEN", run)  # public repos only; no credential reaches the clone
        self.assertIn("go-w", run)
        self.assertIn("^[0-9a-f]{40}$", run)
        self.assertIn('>> "$LAB/prompt.md"', run)
        self.assertIn('/opt/inputs/$name.sha', run)

    def test_inputs_step_runs_from_a_directory_the_agent_user_can_read(self):
        # #1009: `sudo -u agent git config` failed with "failed to stat <work dir>: Permission denied".
        _, s = step("Read-only inputs")
        run = s["run"]
        self.assertRegex(run, r"\n\s*cd /\n")
        self.assertLess(run.index("cd /\n"), run.index("sudo -u agent -H git config"))

    def test_egress_limit_is_unchanged(self):
        _, s = step("Egress limit")
        self.assertIn("160.79.104.0/23", s["run"])
        self.assertIn("egress limit not in force", s["run"])


class BrowserTest(unittest.TestCase):
    def test_apps_tasks_get_the_installed_chromium_path(self):
        # #1009: Studio specs default to a browser path that builder jobs do not have.
        _, s = step("Give the tree to the agent user")
        run = s["run"]
        self.assertIn("chromium.executablePath()", run)
        self.assertIn('WIRESCAPE_CHROMIUM=$browser" >> "$GITHUB_ENV"', run)
        _, m = step("Model run")
        self.assertRegex(m["run"], r"--preserve-env=[^ ]*WIRESCAPE_CHROMIUM")

    def test_browser_path_is_checked_before_it_reaches_github_env(self):
        # A value with a newline would add a second variable to GITHUB_ENV.
        _, s = step("Give the tree to the agent user")
        run = s["run"]
        guard = '[[ "$browser" =~ ^/[A-Za-z0-9_./-]+$ ]] ||'
        self.assertIn(guard, run)
        self.assertLess(run.index(guard), run.index('WIRESCAPE_CHROMIUM=$browser" >> "$GITHUB_ENV"'))
        pattern = re.compile(r"/[A-Za-z0-9_./-]+")
        self.assertTrue(pattern.fullmatch("/home/agent/.cache/ms-playwright/chromium-1148/chrome-linux/chrome"))
        for bad in ("/x\nEVIL=1", "relative/chrome", "/a b", "/a$(id)", ""):
            self.assertIsNone(pattern.fullmatch(bad), bad)



class NativeDepsTest(unittest.TestCase):
    """0040 §3 step 2 (A276): every native task gets the staged deps-cache, not only wirescape-test tasks."""

    def test_deps_step_runs_for_native_tasks_and_read_only_inputs(self):
        i_deps, s = step("Native dependency sources")
        i_egress, _ = step("Egress limit")
        self.assertLess(i_deps, i_egress)
        self.assertIn("steps.prep.outputs.native == 'true'", s["if"])
        self.assertIn("contains(steps.prep.outputs.inputs, 'wirescape-test')", s["if"])
        self.assertIn("probe", s["if"])

    def test_prepare_marks_native_paths(self):
        import sys
        sys.path.insert(0, os.path.join(ROOT, "tools", "lab"))
        import prepare
        for paths, want in ((["modules/logic_and/**"], True), (["engine/src/x.cpp"], True), (["host/**"], True),
                            (["sdk/include/a.h"], True), (["tests/native/t.cpp"], True), (["native/**"], True),
                            (["docs/**", "apps/studio/**"], False), (["tools/lab/x.py"], False), ([], False)):
            with self.subTest(paths=paths):
                self.assertEqual(prepare.native_task({"paths": paths}), want)


if __name__ == "__main__":
    unittest.main()
