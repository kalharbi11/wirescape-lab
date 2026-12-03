# SPDX-License-Identifier: GPL-3.0-only
"""RB-0: the package exists, its config parses, and tools/lab modules import read-only (the pattern every RB test uses)."""
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
REPORT = os.path.dirname(HERE)
ROOT = os.path.dirname(os.path.dirname(REPORT))
sys.path.insert(0, os.path.join(ROOT, "tools", "lab"))  # read-only import of lab readers
import state  # noqa: E402


class SkeletonTest(unittest.TestCase):
    def test_config_has_repos_and_device_aliases(self):
        with open(os.path.join(REPORT, "config.json"), encoding="utf-8") as f:
            cfg = json.load(f)
        self.assertEqual(cfg["repos"]["lab"], "kalharbi11/wirescape-lab")
        self.assertEqual(cfg["devices"], ["pi5", "win-laptop"])
        self.assertEqual(cfg["sections"], {})

    def test_lab_state_reader_is_importable(self):
        self.assertEqual(state.read_state("no state block here"), {})


if __name__ == "__main__":
    unittest.main()
