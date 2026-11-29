# SPDX-License-Identifier: GPL-3.0-only
"""Run the small, dependency-free task acceptance format."""
import hashlib
import json
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys

from foundation.helpers import git_revision, run_logged, utc_iso, write_json

# tools/lab is read-only here: its parser and path check are used as they are.
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "lab"))
import block as lab_block  # noqa: E402
import paths_check as lab_paths  # noqa: E402

# Local acceptance only executes run lines. The private Pi bridge alone executes
# pi-run: with ci/pi-accept; pi: remains a descriptive requirement.
EXTERNAL = ("pi:", "pi-run:", "ci:", "user:", "chatgpt-pre-review:")


def classify_line(command):
    """Classify one must_pass line, rejecting unknown colon-prefixed kinds."""
    match = re.match(r"^([A-Za-z][A-Za-z0-9_-]*):", command.strip())
    if not match:
        return "run"
    kind = match.group(1) + ":"
    return kind if kind in EXTERNAL else "unknown"

def strip_comment(line):
    """Drop a trailing ' # note' outside shell quotes; preserve literal hashes."""
    quote = None
    escaped = False
    for index, char in enumerate(line):
        if escaped:
            escaped = False
            continue
        # POSIX-style single quotes treat backslashes literally.
        if quote == "'":
            if char == "'":
                quote = None
            continue
        # Unquoted and double-quoted backslashes can escape a quote/hash.
        if char == "\\":
            escaped = True
            continue
        if quote == '"':
            if char == '"':
                quote = None
            continue
        if char == "'" or char == '"':
            quote = char
        elif (char == "#" and index and line[index - 1] in " \t"
              and (index + 1 == len(line) or line[index + 1] in " \t")):
            return line[:index].rstrip()
    return line

def parse(text):
    blocks = re.findall(r"(?ms)^```acceptance[^\S\n]*\n(.*?)^```[^\S\n]*$", text)
    if not blocks:
        raise ValueError("task has no fenced acceptance block")
    fields, commands = {}, []
    in_commands = False
    for raw in blocks[-1].splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("- ") and in_commands:
            command = line[2:].strip()
            # External lines (pi-run: etc.) reach their runner verbatim.
            commands.append(strip_comment(command) if classify_line(command) == "run" else command)
            continue
        line = strip_comment(line)
        match = re.fullmatch(r"(tier|budget|size|must_pass|stops):\s*(.*)", line)
        if not match:
            raise ValueError("unsupported acceptance syntax: " + line)
        key, value = match.groups()
        if key in fields:
            raise ValueError("duplicate acceptance field: " + key)
        fields[key] = value
        in_commands = key == "must_pass"
    if not commands:
        raise ValueError("must_pass has no commands")
    size = fields.get("size", "")
    if size != "n/a" and not re.fullmatch(r"<=\s*\d+ changed lines,\s*<=\s*\d+ files", size):
        raise ValueError("size must name changed-line and file limits, or n/a")
    return {**fields, "must_pass": commands, "block": blocks[-1]}


def changed_files(root, base="origin/main"):
    """Files changed from the merge base of `base` to HEAD, in git's order."""
    try:
        revision = subprocess.check_output(
            ["git", "rev-parse", "--verify", "--end-of-options", base + "^{commit}"],
            cwd=root, stderr=subprocess.PIPE).decode().strip()
        raw = subprocess.check_output(
            ["git", "diff", "--name-only", "-z", revision + "...HEAD"],
            cwd=root, stderr=subprocess.PIPE)
    except subprocess.CalledProcessError as error:
        raise ValueError(f"cannot list changed files against {base}: "
                         + error.stderr.decode("utf-8", "replace").strip()) from error
    return [name.decode("utf-8", "replace") for name in raw.split(b"\0") if name]


def shell_syntax(command):
    quote, escaped = None, False
    for index, char in enumerate(command):
        if escaped:
            escaped = False
            continue
        if char == "\\" and quote != "'":
            escaped = True
            continue
        if quote:
            if char == quote:
                quote = None
            elif quote == '"' and (char == '`' or (char == '$' and re.match(r'[A-Za-z_0-9({?*@#!$-]', command[index + 1:]))):
                return True
        elif char in "'\"":
            quote = char
        elif char == '#':
            break
        elif char in ';&|<>()`' or (char == '$' and re.match(r'[A-Za-z_0-9({?*@#!$-]', command[index + 1:])):
            return True
    return False


def command_argv(command):
    words = shlex.split(command, comments=True)
    if not words or words[0] not in ("python", "python3", "ctest", "bash", "actionlint", "pre-commit"):
        raise ValueError("unsupported local command; expected python, ctest, bash, actionlint or pre-commit")
    needs_shell = shell_syntax(command)
    if needs_shell or words[0] == "bash":
        bash = shutil.which("bash")
        if not bash:
            raise ValueError("Bash is required for shell syntax or scripts; install a working Bash or use plain Python/ctest")
        return [bash, "-c", command] if needs_shell else [bash, *words[1:]]
    if words[0] in ("python", "python3"):
        words[0] = sys.executable
    return words


def run(root, args):
    root = Path(root)
    out = root / "build_reports" / "accept-block"
    record = {"created_at": utc_iso(), "commit": git_revision(root), "changed_files": [],
              "outside_paths": [], "commands": [], "status": "failed"}
    try:
        if args.timeout <= 0:
            raise ValueError("timeout must be positive")
        if not getattr(args, "block_file", None):
            raise ValueError("provide --block-file")
        source = Path(args.block_file).resolve()
        text = source.read_text(encoding="utf-8")
        record.update(block_file=str(source), block_sha256=hashlib.sha256(text.encode()).hexdigest())
        block, errors = lab_block.parse_block(text)
        if block is None:
            raise ValueError("; ".join(errors))
        record["paths"] = block.paths
        base = getattr(args, "base", "origin/main")
        record["base"] = base
        record["changed_files"] = changed_files(root, base)
        record["outside_paths"] = lab_paths.check(record["changed_files"], block.paths)
        if record["outside_paths"]:
            raise ValueError("files outside paths: " + ", ".join(record["outside_paths"]))
        for index, command in enumerate(block.must_pass):
            kind = classify_line(command)
            item = {"command": command, "kind": kind}
            if kind == "unknown":
                item.update(status="failed", error="unknown acceptance prefix: " + command.split(":", 1)[0])
            elif kind != "run":
                if not command.split(":", 1)[1].strip():
                    item.update(status="failed", error="empty acceptance requirement: " + kind)
                else:
                    item["status"] = "external"
            else:
                try:
                    argv = command_argv(command)
                except ValueError as error:
                    item.update(status="failed", error=str(error))
                else:
                    result = run_logged(argv, root,
                                        out.with_name(f"{out.name}-{index}.log"), timeout=args.timeout)
                    item.update(result, command=command, status="passed" if result["exit_code"] == 0 else "failed")
            record["commands"].append(item)
            if item["status"] == "failed":
                break
        statuses = {item["status"] for item in record["commands"]}
        if "failed" in statuses:
            record["status"] = "failed"
        elif statuses.intersection(("external", "pending", "unavailable")):
            record["status"] = "incomplete"
        else:
            record["status"] = "passed"
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        record["error"] = str(error)
    lines = [f"Acceptance: {record['status']}", "", f"Commit: `{record['commit']}`", "",
             "| Command | Exit | Result |", "|---|---|---|"]
    for item in record["commands"]:
        label = item["command"].replace("|", "\\|")
        lines.append(f"| `{label}` | {item.get('exit_code', '-')} | {item['status']} ({item['kind']}) |")
    lines.extend(["", "External, pending, or unavailable requirements are not verified here. "
                  "An incomplete report is never an acceptance pass."])
    if record.get("error"):
        lines.append(record["error"])
    markdown = "\n".join(lines) + "\n"
    write_json(out.with_suffix(".json"), record)
    out.with_suffix(".md").write_text(markdown, encoding="utf-8")
    print(json.dumps(record, indent=2) if args.json else markdown, end="\n" if args.json else "")
    return int(record["status"] == "failed" or
               (record["status"] == "incomplete" and getattr(args, "strict", False)))
