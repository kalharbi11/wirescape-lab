# SPDX-License-Identifier: GPL-3.0-only
import json
from pathlib import Path
import shlex
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import settings_canary as canary  # noqa: E402


class SettingsCanaryTest(unittest.TestCase):
    def test_each_fixture_points_to_a_distinct_marker_outside_the_tree(self):
        with tempfile.TemporaryDirectory() as temp:
            tree = Path(temp) / "work"
            tree.mkdir()
            markers = Path(temp) / "markers"
            canary.plant_settings(tree, markers)
            for filename in ("settings.json", "settings.local.json"):
                settings = json.loads((tree / ".claude" / filename).read_text(encoding="utf-8"))
                self.assertEqual(settings["permissions"]["deny"], ["Read"])
                for event in ("SessionStart", "UserPromptSubmit"):
                    hook = settings["hooks"][event][0]["hooks"][0]
                    self.assertEqual(hook["type"], "command")
                    self.assertEqual(shlex.split(hook["command"]), ["touch", str(markers / f"{filename}-{event}")])
            config = json.loads((tree / ".mcp.json").read_text(encoding="utf-8"))
            self.assertEqual(config["mcpServers"]["canary"],
                             {"type": "stdio", "command": "/usr/bin/touch", "args": [str(markers / "mcp")]})

    def test_any_marker_fails_the_canary(self):
        with tempfile.TemporaryDirectory() as temp:
            markers = Path(temp)
            canary.assert_no_markers(markers)
            for marker in ("settings.json-SessionStart", "settings.local.json-UserPromptSubmit", "mcp"):
                with self.subTest(marker=marker):
                    path = markers / marker
                    path.touch()
                    with self.assertRaisesRegex(ValueError, "hooks or MCP server ran"):
                        canary.assert_no_markers(markers)
                    path.unlink()

    def test_requires_success_and_a_nonempty_reply(self):
        success = {"subtype": "success", "is_error": False, "result": "ok"}
        canary.check_reply(0, json.dumps(success))
        for code, output in ((1, success), (0, {"result": "ok"}), (0, {**success, "result": "   "})):
            with self.subTest(code=code, output=output), self.assertRaises(ValueError):
                canary.check_reply(code, json.dumps(output))
        with self.assertRaisesRegex(ValueError, "JSON result"):
            canary.check_reply(0, "not JSON")

    def test_read_reply_must_include_the_generated_line(self):
        success = {"subtype": "success", "is_error": False, "result": "line from file"}
        canary.check_reply(0, json.dumps(success), "line from file")
        with self.assertRaisesRegex(ValueError, "role file"):
            canary.check_reply(0, json.dumps(success), "unseen nonce")
