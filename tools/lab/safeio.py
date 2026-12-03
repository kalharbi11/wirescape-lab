# SPDX-License-Identifier: GPL-3.0-only
"""Shared I/O for the scripts that run with the App token: capped artifact reads, git, labels.

Artifact files (task.json, usage.json, handoff.md, .lab-out/*) were written next to the model and
are untrusted data: only regular files are read, at most `cap` bytes, never handed to a shell.
Git runs in WORK, a fresh trusted clone, with a minimal environment; the push credential exists only
in the one push command's `-c http.extraheader`, and no argv is ever printed.
"""
import base64
import json
import os
import re
import stat
import subprocess
import sys
from datetime import datetime, timezone
from urllib.parse import quote
from zoneinfo import ZoneInfo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gh import GitHubError  # noqa: E402

ET = ZoneInfo("America/New_York")
BRANCH_RE = re.compile(r"^(task|architect|lead)/[A-Za-z0-9._-]+$")
SHA_RE = re.compile(r"^[0-9a-f]{40}$")


class GitError(Exception):
    pass


def read_capped(path, cap):
    """Text of a regular file (no symlink), or None when absent, not regular, or over `cap` bytes."""
    try:
        st = os.lstat(path)
    except FileNotFoundError:
        return None
    if not stat.S_ISREG(st.st_mode) or st.st_size > cap:
        return None
    with open(path, "rb") as handle:
        data = handle.read(cap + 1)
    return None if len(data) > cap else data.decode("utf-8", "replace")


def read_json_capped(path, cap, kind):
    """Parsed JSON of `kind` (dict or list), or None when missing, too large, or of the wrong type."""
    text = read_capped(path, cap)
    if text is None:
        return None
    try:
        value = json.loads(text)
    except ValueError:
        return None
    return value if isinstance(value, kind) else None


def now_iso():
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def et_date():
    return datetime.now(ET).strftime("%Y-%m-%d")


def summary(text):
    """Append to the step summary (and stdout). Callers never pass a token, prompt or transcript."""
    try:
        print(text)
    except UnicodeEncodeError:  # a console that is not UTF-8 (Windows cp1252) must not fail the caller
        print(text.encode("ascii", "replace").decode("ascii"))
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as handle:
            handle.write(text + "\n")


def _env():
    return {"PATH": os.environ.get("PATH", "/usr/bin:/bin"), "HOME": os.environ.get("HOME", "/tmp"),
            "LANG": "C.UTF-8", "GIT_CONFIG_NOSYSTEM": "1", "GIT_TERMINAL_PROMPT": "0"}


def _redact(text, secrets):
    for s in secrets:
        if s:
            text = text.replace(s, "***")
    return text


def git(work, *args, extra=(), secrets=(), check=True):
    """Run git in WORK; on failure raise GitError naming the subcommand only (never the argv)."""
    argv = ["git", "-c", "core.hooksPath=/dev/null", *extra, "-C", work, *args]
    proc = subprocess.run(argv, capture_output=True, env=_env(), timeout=600)
    if check and proc.returncode:
        tail = _redact(proc.stderr.decode("utf-8", "replace"), secrets).strip().splitlines()[-3:]
        raise GitError(f"git {args[0]} failed (exit {proc.returncode}): " + " | ".join(tail))
    return proc


def git_out(work, *args):
    return git(work, *args).stdout.decode("utf-8", "replace")


def changed_files(work, base="origin/main"):
    """`git diff --no-renames --name-only <base>...HEAD`, NUL-separated so no name is quoted or split.

    `--no-renames`: a rename lists its source as well as its destination, so moving a protected file
    out of its folder is seen as a change to that file (0034 Stage 0 review of #1182).
    """
    raw = git(work, "diff", "--no-renames", "--name-only", "-z", f"{base}...HEAD").stdout.decode("utf-8", "replace")
    return [f for f in raw.split("\0") if f]


def history_files(work, base, upstream="origin/main"):
    """Every path any commit in <base>..HEAD and not on <upstream> touches, sorted; renames give both sides.

    The aggregate diff misses a change that a later commit reverts, yet that commit is still pushed.
    Commits already on <upstream> (brought in by merging main) are not counted, and a merge commit counts
    only what the merge itself changes (`--cc`), not what it brings in from a parent.
    """
    raw = git(work, "log", "--no-renames", "--cc", "--name-only", "-z", "--format=", f"{base}..HEAD",
              f"^{upstream}").stdout
    return sorted({f.strip("\n") for f in raw.decode("utf-8", "replace").split("\0") if f.strip("\n")})


def push_head(work, branch, token, repo, server="https://github.com"):
    """Push HEAD to refs/heads/<branch>, never forced. "ok" or "rejected"; raises on other errors."""
    if not BRANCH_RE.match(branch) or not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo or ""):
        raise GitError("refusing to push: bad branch or repository name")
    b64 = base64.b64encode(f"x-access-token:{token}".encode()).decode()
    url = f"{server.rstrip('/')}/{repo}.git"
    proc = git(work, "push", "--porcelain", url, f"HEAD:refs/heads/{branch}",
               extra=("-c", f"http.extraheader=AUTHORIZATION: basic {b64}"), secrets=(token, b64), check=False)
    if proc.returncode == 0:
        return "ok"
    text = (proc.stdout + proc.stderr).decode("utf-8", "replace")
    if "[rejected]" in text or "non-fast-forward" in text or "fetch first" in text:
        return "rejected"
    tail = _redact(proc.stderr.decode("utf-8", "replace"), (token, b64)).strip().splitlines()[-3:]
    raise GitError(f"git push failed (exit {proc.returncode}): " + " | ".join(tail))


# Labels -----------------------------------------------------------------------------------------

def add_labels(gh, number, labels):
    if labels:
        gh.post(f"/repos/{{repo}}/issues/{number}/labels", {"labels": list(labels)})


def remove_label(gh, number, label):
    try:
        gh.delete(f"/repos/{{repo}}/issues/{number}/labels/{quote(label, safe='')}")
    except GitHubError as exc:
        if exc.status != 404:
            raise


def swap_status(gh, number, to, current_labels=None):
    """Make `to` the only status/* label."""
    if current_labels is None:
        current_labels = [l["name"] for l in gh.get(f"/repos/{{repo}}/issues/{number}").get("labels", [])]
    for name in current_labels:
        if name.startswith("status/") and name != to:
            remove_label(gh, number, name)
    if to not in current_labels:
        add_labels(gh, number, [to])


def comment(gh, number, body):
    return gh.post(f"/repos/{{repo}}/issues/{number}/comments", {"body": body[:65000]})

