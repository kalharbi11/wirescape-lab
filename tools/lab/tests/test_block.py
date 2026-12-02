# SPDX-License-Identifier: GPL-3.0-only
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import block  # noqa: E402
from block import glob_match, parse_block, paths_overlap, touches  # noqa: E402


def body(*lines: str) -> str:
    return "Intro.\n\n## Task block\n```\n" + "\n".join(lines) + "\n```\nAfter.\n"


class ParseTest(unittest.TestCase):
    def test_full_block(self):
        b, errors = parse_block(body(
            "paths: engine/a/**, docs/x.md        # globs",
            "Read First: docs/roles/BUILDER.md, engine/a/README.md",
            "must pass: python -m unittest discover -s engine/tests  # keeps the hash",
            "must_pass: ctest -R a",
            "done when: the test passes #12 stays",
            "effort: Heavy",
            "merge: lead",
            "depends: #12, #13                     # or: none",
            "release: owner", "runner: cloud", "order: 100", "inputs: ledger", "review: design-gate"))
        self.assertEqual(errors, [])
        self.assertEqual(b.paths, ["engine/a/**", "docs/x.md"])
        self.assertEqual(b.read_first, ["docs/roles/BUILDER.md", "engine/a/README.md"])
        self.assertEqual(b.must_pass, ["python -m unittest discover -s engine/tests  # keeps the hash", "ctest -R a"])
        self.assertEqual(b.done_when, "the test passes #12 stays")
        self.assertEqual((b.effort, b.merge, b.release, b.runner, b.order), ("heavy", "lead", "owner", "cloud", 100))
        self.assertEqual(b.depends, [12, 13])
        self.assertEqual((b.inputs, b.review), (["ledger"], "design-gate"))

    def test_defaults(self):
        b, errors = parse_block(body("paths: a/**", "effort: light", "merge: architect", "depends: none"))
        self.assertEqual(errors, [])
        self.assertEqual((b.release, b.runner, b.order, b.depends, b.done_when, b.review),
                         ("auto", "any", 500, [], "", "none"))
        b, _ = parse_block(body("paths: a/**", "effort: light", "merge: lead", "depends:"))
        self.assertEqual(b.depends, [])

    def assertError(self, text: str, fragment: str):
        b, errors = parse_block(text)
        self.assertIsNone(b)
        self.assertTrue(any(fragment in e for e in errors), errors)

    def test_errors(self):
        self.assertError("no block here", "no task block")
        self.assertError("## Task block\n```\npaths: a\n", "no task block")  # unclosed fence
        self.assertError(body("paths: a/**", "effort: light", "merge: lead", "colour: red"), "unknown key")
        self.assertError(body("paths: a/**", "effort: huge", "merge: lead"), "bad effort")
        self.assertError(body("paths: a/**", "effort: light", "merge: owner"), "bad merge")
        self.assertError(body("paths: a/**", "effort: light", "merge: lead", "runner: gpu"), "bad runner")
        self.assertError(body("paths: a/**", "effort: light", "merge: lead", "release: now"), "bad release")
        self.assertError(body("paths: a/**", "effort: light", "merge: lead", "review: yes"), "bad review")
        self.assertError(body("paths:", "effort: light", "merge: lead"), "empty paths")
        self.assertError(body("effort: light", "merge: lead"), "missing key: paths")
        self.assertError(body("paths: a/**", "merge: lead"), "missing key: effort")
        self.assertError(body("paths: a/**", "effort: light", "merge: lead", "depends: twelve"), "bad depends")
        self.assertError(body("paths: a/**", "effort: light", "merge: lead", "order: soon"), "bad order")
        self.assertError(body("paths: a/**", "paths: b/**", "effort: light", "merge: lead"), "duplicate key")

    def test_python_list_values_are_rejected(self):
        # The run-85 form (#961, #962): a Python list in a list key split on commas into "['a".
        self.assertError(body("paths: ['a/b.py', 'c/d.py']", "effort: light", "merge: lead"), "bad paths")
        self.assertError(body("paths: a/**, 'c/d.py'", "effort: light", "merge: lead"), "bad paths")
        self.assertError(body("paths: a/**", "read_first: [\"docs/x.md\"]", "effort: light", "merge: lead"),
                         "bad read_first")
        self.assertError(body("paths: a/**", "inputs: 'ledger'", "effort: light", "merge: lead"), "bad inputs")
        self.assertError(body("paths: a/**", "must_pass: ['cmd']", "effort: light", "merge: lead"), "bad must_pass")
        self.assertError(body("paths: a/**", "must_pass: [\"cmd\"]", "effort: light", "merge: lead"), "bad must_pass")
        self.assertError(body("paths: ['a']", "effort: light", "merge: lead"),
                         "bad paths: write plain comma-separated values, not a list")

    def test_plain_values_still_parse(self):
        b, errors = parse_block(body("paths: a/b.py, 'x' y/z, c", "must_pass: ctest -R [a]", "effort: light",
                                     "merge: lead"))
        self.assertEqual(errors, [])
        self.assertEqual(b.paths, ["a/b.py", "'x' y/z", "c"])
        self.assertEqual(b.must_pass, ["ctest -R [a]"])

    def test_control_paths_need_architect_merge(self):
        self.assertError(body("paths: tools/lab/tick.py", "effort: light", "merge: lead"), "control paths")
        self.assertError(body("paths: CLAUDE.md", "effort: light", "merge: lead"), "control paths")
        b, errors = parse_block(body("paths: tools/lab/**", "effort: light", "merge: architect"))
        self.assertEqual(errors, [])

    def test_heading_case_and_first_block(self):
        text = "## TASK BLOCK\n\n~~~text\npaths: a/**\neffort: light\nmerge: lead\n~~~\n```\npaths: b\n```"
        b, errors = parse_block(text)
        self.assertEqual((errors, b.paths), ([], ["a/**"]))


def _cfg(enabled: bool):
    cfg = block.load_config()
    cfg["worker"] = {"enabled": enabled}
    return mock.patch.object(block, "load_config", return_value=cfg)


def _runner_body(runner: str) -> str:
    return body("paths: a/**", "effort: light", "merge: lead", f"runner: {runner}")


class RunnerVenueTest(unittest.TestCase):
    def test_pi_and_windows_refused_while_worker_off(self):
        for runner in ("pi", "windows"):
            with _cfg(False):
                b, errors = parse_block(_runner_body(runner))
            self.assertIsNone(b)
            self.assertTrue(any(f"runner {runner} needs the worker (Stage 6)" in e for e in errors), errors)

    def test_pi_and_windows_accepted_with_worker_on(self):
        for runner in ("pi", "windows"):
            with _cfg(True):
                b, errors = parse_block(_runner_body(runner))
            self.assertEqual(errors, [])
            self.assertEqual(b.runner, runner)

    def test_local_still_parses_and_is_kept_as_local(self):
        for enabled in (False, True):
            with _cfg(enabled):
                b, errors = parse_block(_runner_body("local"))
            self.assertEqual(errors, [])
            self.assertEqual(b.runner, "local")

    def test_venue_of_each_value(self):
        self.assertEqual([block.venue_of(r) for r in ("local", "windows", "pi", "cloud", "any")],
                         ["windows", "windows", "pi", "hosted", "any"])

    def test_bad_runner_still_refused(self):
        with _cfg(True):
            b, errors = parse_block(_runner_body("gpu"))
        self.assertIsNone(b)
        self.assertTrue(any("bad runner" in e for e in errors), errors)


class GlobTest(unittest.TestCase):
    def test_glob_match(self):
        self.assertTrue(glob_match("tools/lab/a/b.py", "tools/lab/**"))
        self.assertTrue(glob_match("docs/x.md", "docs/*.md"))
        self.assertFalse(glob_match("docs/r/x.md", "docs/*.md"))
        self.assertTrue(glob_match("docs/r/x.md", "docs/**/*.md"))
        self.assertTrue(glob_match("docs/x.md", "docs/**/*.md"))
        self.assertTrue(glob_match("CLAUDE.md", "CLAUDE.md"))
        self.assertFalse(glob_match("CLAUDE.mdx", "CLAUDE.md"))

    def test_overlap(self):
        self.assertTrue(paths_overlap(["engine/a/**"], ["engine/a/x.cpp"]))
        self.assertTrue(paths_overlap(["engine/**"], ["engine/a/**"]))
        self.assertTrue(paths_overlap(["docs/x.md"], ["docs/x.md"]))
        self.assertTrue(paths_overlap(["**"], ["anything"]))
        self.assertFalse(paths_overlap(["engine/a/**"], ["engine/b/**"]))
        self.assertFalse(paths_overlap(["docs/a.md", "engine/a/**"], ["docs/b.md", "host/**"]))

    def test_touches(self):
        self.assertTrue(touches(["src/x", ".github/workflows/a.yml"], [".github/**"]))
        self.assertFalse(touches(["src/**"], [".github/**", "tools/lab/**"]))


if __name__ == "__main__":
    unittest.main()
