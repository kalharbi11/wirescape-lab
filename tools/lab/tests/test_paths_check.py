# SPDX-License-Identifier: GPL-3.0-only
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import paths_check  # noqa: E402


class PathsCheckTest(unittest.TestCase):
    def test_inside_and_outside(self):
        globs = ["tools/lab/**", "docs/roles/*.md", "CLAUDE.md"]
        files = ["tools/lab/a.py", "tools/lab/tests/t.py", "docs/roles/B.md", "CLAUDE.md",
                 "docs/roles/x/y.md", "engine/a.cpp"]
        self.assertEqual(paths_check.check(files, globs), ["docs/roles/x/y.md", "engine/a.cpp"])

    def test_normalisation(self):
        self.assertEqual(paths_check.check(["./tools/lab/a.py"], ["tools/lab/**"]), [])
        self.assertEqual(paths_check.check(["tools/lab/../../etc/x"], ["tools/lab/**"]), ["tools/lab/../../etc/x"])
        self.assertEqual(paths_check.check(["/tools/lab/a"], ["tools/lab/**"]), ["/tools/lab/a"])
        self.assertEqual(paths_check.check([""], ["**"]), [""])

    def test_cli_exit_codes(self):
        with open(os.devnull, "w") as null:
            saved, sys.stdout = sys.stdout, null
            try:
                self.assertEqual(paths_check.main(["--paths", "a/**, b.md", "--files", "a/x", "b.md"]), 0)
                self.assertEqual(paths_check.main(["--paths", "a/**", "--files", "c"]), 1)
                self.assertEqual(paths_check.main(["--paths", "a/**"]), 0)
            finally:
                sys.stdout = saved


if __name__ == "__main__":
    unittest.main()
