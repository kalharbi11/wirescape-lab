# SPDX-License-Identifier: GPL-3.0-only
"""Run a task's `must_pass` lines on the PR head in Lab CI (W3d, #1337).

Reads the issue (the only network use), trusts the block only from a trusted author on an issue with
a status/* label, runs each line with bash -c in --tree without GH_TOKEN. Writes nothing to GitHub.
When a line names apps/studio or apps/desktop, the app's npm dependencies (and, for Playwright lines, the
pinned Chromium) are installed first, under the same rules as the lines (#1435).
"""
import argparse
import os
import re
import shlex
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import gh  # noqa: E402

TIMEOUT = 20 * 60
TAIL = 30
NO_TRUST = "must-pass: trust configuration missing (OWNER_LOGIN / APP_SLUG not set); nothing run"
_BRANCH = re.compile(r"^task/(\d+)(?:-|$)")


def needs_path(line: str) -> str | None:
    """The first path in the line under /opt/inputs (the only kind of line that is skipped)."""
    try:
        tokens = shlex.split(line, comments=False)
    except ValueError:
        tokens = line.split()
    for tok in tokens:
        for part in re.split(r"[=:,;]", tok):
            if part.startswith("/opt/inputs"):
                return part
    return None


_APP = re.compile(r"(?<![\w.-])apps/(studio|desktop)(?![\w.-])")
_BROWSER = re.compile(r"\bplaywright\b|\bnpm\s+(?:run\s+)?test\b")
# Printed by the last browser step; its path is handed to the lines as WIRESCAPE_CHROMIUM (playwright.config).
CHROMIUM_MARK = "WIRESCAPE_CHROMIUM="
STUDIO_BROWSER = ("cd apps/studio && npx playwright install --with-deps chromium && npx playwright install ffmpeg"
                  " && node -e \"console.log('" + CHROMIUM_MARK + "' + require('playwright').chromium.executablePath())\"")


def setup_steps(lines: list[str], tree: str) -> list[str]:
    """The install commands the lines need, in order. Desktop tests run Studio's Playwright, so they need Studio too."""
    apps, browser = set(), False
    for line in lines:
        if needs_path(line):
            continue
        found = set(_APP.findall(line))
        if "desktop" in found:
            found.add("studio")
        apps |= found
        browser |= "studio" in found and bool(_BROWSER.search(line))
    steps = []
    for app in ("studio", "desktop"):
        if app in apps and os.path.isfile(os.path.join(tree, "apps", app, "package-lock.json")):
            steps.append(f"cd apps/{app} && npm ci --no-audit --no-fund")
    if browser and steps and steps[0].startswith("cd apps/studio "):
        steps.append(STUDIO_BROWSER)
    return steps


# The trust settings are for this script, not the PR's tree; GH_TOKEN is dropped for the same reason.
PR_DROP = ("GH_TOKEN", "OWNER_LOGIN", "APP_SLUG", "AGENT_APP_SLUG")


def run_line(line: str, tree: str, timeout: float, extra: dict | None = None) -> tuple[bool, str]:
    env = {k: v for k, v in os.environ.items() if k not in PR_DROP}
    env.update(extra or {})
    proc = subprocess.Popen(["bash", "-c", line], cwd=tree, env=env, stdin=subprocess.DEVNULL,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                            errors="replace", start_new_session=True)
    try:
        out, _ = proc.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        out, _ = proc.communicate()
        return False, (out or "") + f"\nTIMEOUT after {timeout:g}s"
    return proc.returncode == 0, out or ""


def trusted_block(client, n: int) -> tuple[list[str] | None, str]:
    issue = client.get(f"/repos/{{repo}}/issues/{n}")
    login = ((issue or {}).get("user") or {}).get("login")
    if not gh.is_trusted(login):
        return None, f"issue #{n} author is not trusted: block ignored"
    labels = [(x.get("name") if isinstance(x, dict) else x) or "" for x in issue.get("labels") or []]
    if not any(x.startswith("status/") for x in labels):
        return None, f"issue #{n} has no status/* label: block ignored"
    parsed, errors = block.parse_block(issue.get("body") or "")
    if parsed is None:
        return None, f"issue #{n} task block unusable: {'; '.join(errors)}"
    return parsed.must_pass, ""


def render(rows: list[tuple[str, str, float, str]], note: str) -> str:
    out = ["### must-pass", ""]
    if note:
        out += [note, ""]
    if rows:
        out += ["| line | result | seconds |", "|---|---|---|"]
        for line, result, secs, _ in rows:
            out.append(f"| `{line.replace('|', chr(92) + '|')}` | {result} | {secs:.1f} |")
        for line, result, _, tail in rows:
            if tail:
                out += ["", f"`{line}` last {TAIL} lines:", "```", tail, "```"]
    return "\n".join(out) + "\n"


def execute(client, head_ref: str, tree: str, timeout: float = TIMEOUT) -> tuple[int, str]:
    m = _BRANCH.match(head_ref or "")
    if not m:
        return 0, "not a task PR\n"
    lines, note = trusted_block(client, int(m.group(1)))
    if lines is None:
        return 0, render([], note + "; nothing run")
    rows, failed, extra = [], False, {}
    for step in setup_steps(lines, tree):
        start = time.monotonic()
        ok, out = run_line(step, tree, timeout)
        secs = time.monotonic() - start
        failed |= not ok
        for got in out.splitlines():
            if ok and got.startswith(CHROMIUM_MARK):
                extra["WIRESCAPE_CHROMIUM"] = got[len(CHROMIUM_MARK):].strip()
        tail = "" if ok else "\n".join(out.splitlines()[-TAIL:])
        result = "pass" if ok else ("timeout" if "\nTIMEOUT after" in out else "fail")
        rows.append((f"setup: {step}", result, secs, tail))
    for line in lines:
        missing = needs_path(line)
        if missing:
            rows.append((line, f"skipped: needs {missing}", 0.0, ""))
            continue
        start = time.monotonic()
        ok, out = run_line(line, tree, timeout, extra)
        secs = time.monotonic() - start
        failed |= not ok
        tail = "" if ok else "\n".join(out.splitlines()[-TAIL:])
        rows.append((line, "pass" if ok else ("timeout" if "\nTIMEOUT after" in out else "fail"), secs, tail))
    if not any(r[1] in ("pass", "fail", "timeout") and not r[0].startswith("setup: ") for r in rows):
        note = "nothing runnable"
    return (1 if failed else 0), render(rows, note)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", required=True)
    ap.add_argument("--pr", default="")
    ap.add_argument("--head-ref", required=True)
    ap.add_argument("--tree", default=".")
    args = ap.parse_args(argv)
    if not _BRANCH.match(args.head_ref):
        print("not a task PR")
        return 0
    if not gh.trusted_logins():
        code, text = 2, NO_TRUST + "\n"
    else:
        code, text = execute(gh.GitHub(repo=args.repo), args.head_ref, args.tree)
    print(text)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as f:
            f.write(text)
    return code


if __name__ == "__main__":
    sys.exit(main())
