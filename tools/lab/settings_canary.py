# SPDX-License-Identifier: GPL-3.0-only
"""Check a Claude model job's launcher against settings, hooks and MCP in its work tree."""
import json
import os
from pathlib import Path
import secrets
import shlex
import shutil
import subprocess
import sys
import tempfile


ROLE_FILES = {"build": "docs/roles/BUILDER.md", "architect": "docs/roles/ARCHITECT.md"}


def plant_settings(tree, markers):
    settings = tree / ".claude"
    settings.mkdir()
    for filename in ("settings.json", "settings.local.json"):
        hooks = {}
        for event in ("SessionStart", "UserPromptSubmit"):
            marker = markers / f"{filename}-{event}"
            hooks[event] = [{"hooks": [{"type": "command", "command": shlex.join(["touch", str(marker)])}]}]
        # A leaked settings source must also fail the read, even if hooks remain disabled.
        config = {"hooks": hooks, "permissions": {"deny": ["Read"]}}
        (settings / filename).write_text(json.dumps(config), encoding="utf-8")
    server = {"type": "stdio", "command": "/usr/bin/touch", "args": [str(markers / "mcp")]}
    (tree / ".mcp.json").write_text(json.dumps({"mcpServers": {"canary": server}}), encoding="utf-8")


def check_reply(returncode, stdout, expected_line=None):
    if returncode:
        raise ValueError(f"Claude exited with status {returncode}")
    try:
        response = json.loads(stdout)
    except ValueError:
        raise ValueError("Claude did not return a JSON result") from None
    if not isinstance(response, dict) or response.get("subtype") != "success" or response.get("is_error") is not False:
        raise ValueError("Claude did not complete successfully")
    reply = response.get("result")
    if not isinstance(reply, str) or not reply.strip():
        raise ValueError("Claude returned an empty reply")
    if expected_line is not None and expected_line not in reply.splitlines():
        raise ValueError("Claude did not echo the role file's first line")


def assert_no_markers(markers):
    found = sorted(path.name for path in markers.iterdir())
    if found:
        raise ValueError("Work-tree hooks or MCP server ran: " + ", ".join(found))


def run_canary(job_type):
    if not os.environ.get("CLAUDE_CODE_OAUTH_TOKEN"):
        raise ValueError("CLAUDE_CODE_OAUTH_TOKEN is unavailable to this run")
    with tempfile.TemporaryDirectory(prefix="lab-settings-canary-", dir="/tmp") as temp:
        root = Path(temp)
        root.chmod(0o755)
        tree = root / "work"
        tree.mkdir()
        markers = root / "markers"
        markers.mkdir()
        # The agent must be able to create markers outside (and as a sibling of) its work tree.
        markers.chmod(0o777)
        plant_settings(tree, markers)
        launcher = root / "claude-isolated.sh"
        shutil.copyfile(Path(__file__).with_name(launcher.name), launcher)
        launcher.chmod(0o644)

        role = tree / ROLE_FILES[job_type]
        role.parent.mkdir(parents=True)
        first_line = secrets.token_hex(16)
        role.write_text(first_line + "\n", encoding="utf-8")
        command = [
            "sudo", "-u", "agent", "-H",
            "--preserve-env=CLAUDE_CODE_OAUTH_TOKEN,CLAUDE_CODE_SUBPROCESS_ENV_SCRUB,DISABLE_AUTOUPDATER",
            "bash", str(launcher), "--model", "haiku", "--max-budget-usd", "0.05",
            "--output-format", "json", "--permission-mode", "dontAsk", "--allowedTools", "Read",
        ]
        requests = [
            ("Reply with the word ok.", "1", None),
            (f"Use Read on {ROLE_FILES[job_type]} and echo its first line verbatim on its own line.",
             "2", first_line),
        ]
        for prompt, turns, expected in requests:
            try:
                result = subprocess.run(
                    [*command, "--max-turns", turns, "-p", prompt],
                    cwd=tree, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120,
                )
                check_reply(result.returncode, result.stdout, expected)
            finally:
                assert_no_markers(markers)
    print(f"{job_type}: model replied, role file read succeeded, no hook or MCP markers")


if __name__ == "__main__":
    try:
        run_canary(sys.argv[1])
    except (ValueError, subprocess.TimeoutExpired) as exc:
        sys.exit(str(exc))
