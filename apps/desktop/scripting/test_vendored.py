# SPDX-License-Identifier: GPL-3.0-only
"""Vendored script runner and helper (SC3, 0025 §4.5).

wsrun.py and ws.py are byte copies of kalharbi11/wirescape-headless at the SHA recorded in
VENDORED_FROM. Updates are deliberate: one PR per bump, new hashes below.
Standard library only; no devices, no sockets.
"""
import hashlib
import json
import os
import subprocess
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
PINNED_SHA = "d31ff88786de13d0f195db91c52391781d833d93"
VENDORED_LINE = (
    "kalharbi11/wirescape-headless d31ff88786de13d0f195db91c52391781d833d93 "
    "scripting/wsrun.py scripting/ws.py"
)

# SHA-256 of the blobs at PINNED_SHA (git cat-file blob <sha>:scripting/<file>).
EXPECTED_SHA256 = {
    "wsrun.py": "d4e5efca7b6b64a3233b0266a8b088aa18199e89ad4fe4d8c8fa578c770f0319",
    "ws.py": "58c3d2a4bce3ec4f8b0de2629fd51aba3fe102e2af9d4782e3f45d7ee3023519",
}


def _sha256(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


class VendoredHashTests(unittest.TestCase):
    def test_vendored_files_exist_and_match_pinned_hashes(self):
        for name, expected in EXPECTED_SHA256.items():
            path = os.path.join(HERE, name)
            self.assertTrue(os.path.isfile(path), f"{name} is missing")
            self.assertEqual(_sha256(path), expected, f"{name} differs from {PINNED_SHA[:7]}")

    def test_vendored_from_names_pinned_sha_and_files(self):
        with open(os.path.join(HERE, "VENDORED_FROM"), encoding="utf-8") as f:
            lines = f.read().splitlines()
        self.assertEqual(lines, [VENDORED_LINE])


class PrintConfigTests(unittest.TestCase):
    def test_print_config_lists_declared_controls_and_exits_zero(self):
        runner = os.path.join(HERE, "wsrun.py")
        script = os.path.join(HERE, "testdata", "example_script.py")
        r = subprocess.run(
            [sys.executable, "-I", runner, "print-config", script],
            cwd=HERE, capture_output=True, text=True, timeout=30,
        )
        self.assertEqual(r.returncode, 0, r.stderr)
        doc = json.loads(r.stdout)
        self.assertEqual(doc["format"], "wirescape.script")
        self.assertEqual(doc["version"], 1)
        controls = {c["id"]: c for c in doc["controls"]}
        self.assertIn("density", controls)
        self.assertEqual(controls["density"]["type"], "knob")
        self.assertEqual(controls["density"]["default"], 0.5)


if __name__ == "__main__":
    unittest.main()
