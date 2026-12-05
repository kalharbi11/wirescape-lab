# SPDX-License-Identifier: GPL-3.0-only
"""Run a task's `must_pass` lines on the PR head in Lab CI (W3d, #1337).

Reads the issue (the only network use), trusts the block only from a trusted author on an issue with
a status/* label, runs each line with bash -c in --tree without GH_TOKEN. Writes nothing to GitHub.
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


# The trust settings are for this script, not the PR's tree; GH_TOKEN is dropped for the same reason.
PR_DROP = ("GH_TOKEN", "OWNER_LOGIN", "APP_SLUG", "AGENT_APP_SLUG")


def run_line(line: str, tree: str, timeout: float, env: dict | None = None) -> tuple[bool, str]:
    full_env = {k: v for k, v in os.environ.items() if k not in PR_DROP}
    full_env.update(env or {})
    proc = subprocess.Popen(["bash", "-c", line], cwd=tree, env=full_env, stdin=subprocess.DEVNULL,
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


_CD = re.compile(r"^\s*cd\s+(\"[^\"]+\"|'[^']+'|[^\s;&|]+)\s*&&")


def leading_dir(line: str) -> str | None:
    """The directory of a leading `cd <dir> &&`, or None."""
    m = _CD.match(line)
    return m.group(1).strip("\"'") if m else None


def inside_tree(d: str, tree: str) -> bool:
    """True for the tree root (`.`) or a directory under it; False for an absolute directory, one with
    a `..` part, or a symlink that resolves outside the tree."""
    if not d or os.path.isabs(d) or ".." in d.replace("\\", "/").split("/"):
        return False
    root = os.path.realpath(tree)
    real = os.path.realpath(os.path.join(root, d))
    return real == root or real.startswith(root + os.sep)


def dir_key(line: str) -> str | None:
    """The prepare key of a line's leading `cd` directory: `apps/studio`, `./apps/studio` and
    `apps/studio/` all share one key, so each is prepared once."""
    d = leading_dir(line)
    return os.path.normpath(d) if d is not None else None


BROWSER_LOOKUP = "node -e \"console.log(require('playwright').chromium.executablePath())\""


def prepare(lines: list[str], tree: str, timeout: float) -> tuple[list[tuple], set[str], dict[str, str]]:
    """Install Node deps / Chromium for the directories the runnable lines `cd` into.

    Returns the failure rows, the set of directories whose preparation failed, and for each directory
    where Playwright's Chromium was installed, the path of that Chromium (from the installed Playwright)."""
    dirs: dict[str, bool] = {}
    for line in lines:
        d = leading_dir(line)
        if d is None or needs_path(line) or not inside_tree(d, tree):
            continue
        key = os.path.normpath(d)
        dirs[key] = dirs.get(key, False) or "playwright" in line
    rows, bad, browsers = [], set(), {}
    for d, wants_browser in dirs.items():
        path = os.path.normpath(os.path.join(tree, d))
        steps = []
        if os.path.isfile(os.path.join(path, "package-lock.json")) and \
                not os.path.exists(os.path.join(path, "node_modules")):
            steps.append("npm ci")
        if wants_browser and os.path.isdir(path):
            steps.append("npx playwright install --with-deps chromium")
        installed = True
        for cmd in steps:
            start = time.monotonic()
            ok, out = run_line(cmd, path, timeout)
            if not ok:
                rows.append((f"prepare: {cmd}", "fail", time.monotonic() - start,
                             "\n".join(out.splitlines()[-TAIL:])))
                bad.add(d)
                installed = False
                break
        if not (wants_browser and installed and os.path.isdir(path)):
            continue
        start = time.monotonic()
        ok, out = run_line(BROWSER_LOOKUP, path, timeout)
        found = out.strip().splitlines()[-1].strip() if ok and out.strip() else ""
        if not (found and os.path.isfile(found) and os.access(found, os.X_OK)):
            rows.append(("prepare: playwright executablePath", "fail", time.monotonic() - start,
                         "\n".join(out.splitlines()[-TAIL:])))
            bad.add(d)
            continue
        browsers[d] = found
    return rows, bad, browsers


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
    rows, bad, browsers = prepare(lines, tree, timeout)
    failed = bool(rows)
    for line in lines:
        missing = needs_path(line)
        if missing:
            rows.append((line, f"skipped: needs {missing}", 0.0, ""))
            continue
        key = dir_key(line)
        if key in bad:
            rows.append((line, "skipped: prepare failed", 0.0, ""))
            continue
        # A preset WIRESCAPE_CHROMIUM (set by the runner) is kept as it is
        extra = {"WIRESCAPE_CHROMIUM": browsers[key]} \
            if key in browsers and "WIRESCAPE_CHROMIUM" not in os.environ else None
        start = time.monotonic()
        ok, out = run_line(line, tree, timeout, env=extra)
        secs = time.monotonic() - start
        failed |= not ok
        tail = "" if ok else "\n".join(out.splitlines()[-TAIL:])
        rows.append((line, "pass" if ok else ("timeout" if "\nTIMEOUT after" in out else "fail"), secs, tail))
    if not any(r[1] in ("pass", "fail", "timeout") for r in rows):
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
