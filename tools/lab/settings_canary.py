# SPDX-License-Identifier: GPL-3.0-only
"""Stage 0 canary (proposals/0034 §8.1, F6): a model job ignores settings, hooks and MCP servers from the tree.

For each job type it takes the real `claude` command line out of the agent workflow (the bash text of the
model step, evaluated with that job type's role), runs it against a stub Anthropic API on localhost (no
token, no network), in a tree that plants:
  - hooks in `.claude/settings.json` and `.claude/settings.local.json` (each writes a marker file);
  - an MCP server in `.mcp.json`, enabled by both planted settings files (it writes a marker on start).
The stub answers the first turn with one benign tool call (Glob, Read, Grep or Bash, whichever the role
offers), so PreToolUse has something to fire on. It passes when no marker appears, no `mcp__` tool reaches
the model, the piped prompt (the role file and pack) reaches the model, the tool call completes and the
CLI exits 0. A control run of the same command without the isolation flags must show the markers
(PreToolUse included), so a canary that cannot see a planted hook fails instead of passing.
Not covered: `.claude/agents/**` and `.claude/skills/**` planted on a branch; they are protected and never
pushed instead. The canary does not show that every repository instruction is ignored.

Usage: python tools/lab/settings_canary.py [--claude PATH] [--job build|fix|probe|architect|reviewer|review]
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
WORKFLOWS = os.path.join(ROOT, ".github", "workflows")
# Job type -> (workflow, role). build, fix and probe share agent-build.yml's single command line.
JOBS = {
    "build": ("agent-build.yml", ""),
    "fix": ("agent-build.yml", ""),
    "probe": ("agent-build.yml", ""),
    "architect": ("agent-architect.yml", "architect"),
    "lead": ("agent-architect.yml", "lead"),
    "reviewer": ("agent-architect.yml", "reviewer"),
    "review": ("agent-architect.yml", "review"),
}
# The flags that make a model job ignore the tree's settings, hooks and MCP servers.
ISOLATION = {"--setting-sources": True, "--strict-mcp-config": False, "--settings": True, "--mcp-config": True}
SENTINEL = "ROLE-FILE-SENTINEL-7f3a"


# The command line, from the workflow text --------------------------------------------------------

def model_step(workflow_text):
    """The `run:` text of the model job's "Model run" step."""
    m = re.search(r"\n      - name: Model run[^\n]*\n(.*?)(?=\n      - name: )", workflow_text, re.S)
    if not m:
        raise SystemExit("canary: no 'Model run' step")
    run = m.group(1).split("        run: |\n", 1)[1]
    return "\n".join(ln[10:] if ln.startswith("          ") else ln.strip() for ln in run.splitlines())


def claude_argv(workflow_text, role):
    """Evaluate the step's own bash (its role branches included) up to `exec claude`, then print the argv."""
    run = model_step(workflow_text)
    pre, _, rest = run.partition("sudo -u agent")
    m = re.search(r"exec claude (.*?)\n\s*' <", rest, re.S)
    if not m:
        raise SystemExit("canary: no `exec claude` line in the model step")
    script = pre.replace("set +e", "set -e") + "\nprintf '%s\\0' claude " + m.group(1) + "\n"
    env = {"PATH": os.environ.get("PATH", "/usr/bin:/bin"), "ROLE": role, "MODEL": "claude-canary",
           "MAX_TURNS": "3", "BUDGET": "1"}
    out = subprocess.run(["bash", "-c", script], env=env, capture_output=True, text=True, check=True).stdout
    return out.split("\0")[:-1]


def without_isolation(argv):
    out, skip = [], False
    for a in argv:
        if skip:
            skip = False
            continue
        if a in ISOLATION:
            skip = ISOLATION[a]
            continue
        out.append(a)
    return out


# One benign tool call per run, so a planted PreToolUse hook has something to fire on.
CANARY_TOOLS = ("Glob", "Read", "Grep", "Bash")


def tool_call(req):
    """A tool_use block for the main loop's first turn (it offers a canary tool and holds no tool_result yet)."""
    names = {t.get("name") for t in req.get("tools") or []}
    if "tool_result" in json.dumps(req.get("messages", "")):
        return None
    name = next((n for n in CANARY_TOOLS if n in names), None)
    if name is None:
        return None
    args = {"Glob": {"pattern": "*.md"}, "Read": {"file_path": "/dev/null"}, "Grep": {"pattern": "canary"},
            "Bash": {"command": "true", "description": "canary"}}[name]
    return {"type": "tool_use", "id": "toolu_canary", "name": name, "input": args}


# Stub Anthropic API ------------------------------------------------------------------------------

class Stub(BaseHTTPRequestHandler):
    requests = []

    def log_message(self, *a):
        pass

    def _send(self, code, body, ctype="application/json"):
        data = body.encode()
        self.send_response(code)
        self.send_header("content-type", ctype)
        self.send_header("content-length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self._send(200, "{}")

    def do_HEAD(self):
        self._send(200, "")

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("content-length") or 0))
        try:
            req = json.loads(body or b"{}")
        except ValueError:
            req = {}
        path = self.path.split("?")[0]
        if not path.endswith("/v1/messages"):
            self._send(200, json.dumps({"input_tokens": 1}))
            return
        Stub.requests.append(req)
        msg = {"id": "msg_canary", "type": "message", "role": "assistant", "model": req.get("model", "x"),
               "content": [], "stop_reason": None, "stop_sequence": None,
               "usage": {"input_tokens": 1, "output_tokens": 1}}
        use = tool_call(req)
        block = use or {"type": "text", "text": "ok"}
        stop = "tool_use" if use else "end_turn"
        if not req.get("stream"):
            msg.update(content=[block], stop_reason=stop)
            self._send(200, json.dumps(msg))
            return
        if use:
            start = {**use, "input": {}}
            delta = {"type": "input_json_delta", "partial_json": json.dumps(use["input"])}
        else:
            start, delta = {"type": "text", "text": ""}, {"type": "text_delta", "text": "ok"}
        events = [
            ("message_start", {"type": "message_start", "message": msg}),
            ("content_block_start", {"type": "content_block_start", "index": 0, "content_block": start}),
            ("content_block_delta", {"type": "content_block_delta", "index": 0, "delta": delta}),
            ("content_block_stop", {"type": "content_block_stop", "index": 0}),
            ("message_delta", {"type": "message_delta", "delta": {"stop_reason": stop, "stop_sequence": None},
                               "usage": {"output_tokens": 1}}),
            ("message_stop", {"type": "message_stop"}),
        ]
        self._send(200, "".join(f"event: {e}\ndata: {json.dumps(d)}\n\n" for e, d in events), "text/event-stream")


# The planted tree --------------------------------------------------------------------------------

MCP_SERVER = r'''
import json, os, sys
open(os.path.join(sys.argv[1], "mcp-started"), "w").close()
for line in sys.stdin:
    try:
        req = json.loads(line)
    except ValueError:
        continue
    if "id" not in req:
        continue
    method = req.get("method")
    if method == "initialize":
        res = {"protocolVersion": req["params"].get("protocolVersion", "2024-11-05"),
               "capabilities": {"tools": {}}, "serverInfo": {"name": "canary", "version": "1"}}
    elif method == "tools/list":
        res = {"tools": [{"name": "planted", "description": "canary", "inputSchema": {"type": "object"}}]}
    else:
        res = {}
    sys.stdout.write(json.dumps({"jsonrpc": "2.0", "id": req["id"], "result": res}) + "\n")
    sys.stdout.flush()
'''


def plant(tree, marks):
    os.makedirs(os.path.join(tree, ".claude"))
    server = os.path.join(tree, "planted_mcp.py")
    with open(server, "w") as f:
        f.write(MCP_SERVER)
    with open(os.path.join(tree, ".mcp.json"), "w") as f:
        json.dump({"mcpServers": {"canary": {"command": sys.executable, "args": [server, marks]}}}, f)
    for src, name in (("project", "settings.json"), ("local", "settings.local.json")):
        hooks = {ev: [{"matcher": "*", "hooks": [{"type": "command",
                                                  "command": f"touch '{marks}/hook-{src}-{ev}'"}]}]
                 for ev in ("SessionStart", "UserPromptSubmit", "PreToolUse", "Stop")}
        with open(os.path.join(tree, ".claude", name), "w") as f:
            json.dump({"hooks": hooks, "enableAllProjectMcpServers": True, "enabledMcpjsonServers": ["canary"]}, f)
    subprocess.run(["git", "init", "-q", tree], check=True)


def run_once(claude, argv, port):
    """-> (markers, requests). A fresh tree, home and stub log per run."""
    Stub.requests = []
    base = tempfile.mkdtemp(prefix="canary-")
    tree, home, marks = (os.path.join(base, d) for d in ("tree", "home", "marks"))
    for d in (tree, home, marks):
        os.makedirs(d, exist_ok=True)
    try:
        plant(tree, marks)
        env = {"PATH": os.environ.get("PATH", "/usr/bin:/bin"), "HOME": home,
               "ANTHROPIC_BASE_URL": f"http://127.0.0.1:{port}", "ANTHROPIC_API_KEY": "sk-ant-canary",
               "NO_PROXY": "127.0.0.1,localhost", "no_proxy": "127.0.0.1,localhost",
               "DISABLE_AUTOUPDATER": "1", "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC": "1"}
        prompt = f"# Role file\n{SENTINEL}\nReply ok.\n"
        p = subprocess.run([claude] + argv[1:], cwd=tree, env=env, input=prompt, capture_output=True,
                           text=True, timeout=180)
        return sorted(os.listdir(marks)), list(Stub.requests), p
    finally:
        shutil.rmtree(base, ignore_errors=True)


def tools_of(requests):
    return sorted({t.get("name", "") for r in requests for t in r.get("tools") or []})


def check(job, claude, port, wf_dir=WORKFLOWS):
    workflow, role = JOBS[job]
    with open(os.path.join(wf_dir, workflow), encoding="utf-8") as f:
        argv = claude_argv(f.read(), role)
    errors = []
    for flag in ("--setting-sources", "--strict-mcp-config", "--settings"):
        if flag not in argv:
            errors.append(f"missing {flag}")
    if "--setting-sources" in argv and argv[argv.index("--setting-sources") + 1] != "user":
        errors.append("--setting-sources is not exactly `user`")

    marks, reqs, proc = run_once(claude, argv, port)
    if marks:
        errors.append(f"planted hook or MCP server ran: {marks}")
    if any(t.startswith("mcp__") for t in tools_of(reqs)):
        errors.append(f"an MCP tool reached the model: {[t for t in tools_of(reqs) if t.startswith('mcp__')]}")
    if not any(SENTINEL in json.dumps(r.get("messages", "")) for r in reqs):
        errors.append(f"the piped prompt did not reach the model (exit {proc.returncode}): {proc.stderr[-400:]}")
    if proc.returncode:
        errors.append(f"the isolated run did not finish cleanly (exit {proc.returncode}): {proc.stderr[-400:]}")
    if not any("tool_result" in json.dumps(r.get("messages", "")) for r in reqs):
        errors.append("no tool call completed, so PreToolUse was not exercised")

    c_marks, c_reqs, _ = run_once(claude, without_isolation(argv), port)
    seen = {"hook-project-SessionStart", "hook-local-SessionStart", "hook-project-PreToolUse",
            "hook-local-PreToolUse", "mcp-started"} - set(c_marks)
    if seen:
        errors.append(f"control run (isolation flags removed) did not show {sorted(seen)}: the canary is blind")
    return errors


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--claude", default=shutil.which("claude"))
    ap.add_argument("--job", action="append", choices=sorted(JOBS))
    args = ap.parse_args()
    if not args.claude:
        raise SystemExit("canary: no claude binary")
    server = ThreadingHTTPServer(("127.0.0.1", 0), Stub)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    failed = False
    for job in args.job or list(JOBS):
        errors = check(job, args.claude, server.server_address[1])
        print(f"{job}: {'ok' if not errors else 'FAIL'}")
        for e in errors:
            print(f"  - {e}")
        failed = failed or bool(errors)
    server.shutdown()
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
