#!/usr/bin/env python3
"""Token and tool analysis of Claude Code transcripts. Standard library only.

Usage:
  python -I usage_report.py SESSION.jsonl          one session, with its subagents/ folder
  python -I usage_report.py --all PROJECT_DIR      one line per top-level session in a project folder

Token fields are the Anthropic usage object: input, cache_creation, cache_read, output.
"Total" is the sum of the four, the same definition as the Architect's token reports.
Each API response is counted once: streamed content blocks repeat the same message.id and usage.
Prints no transcript text; only counts, sizes, tool names and file paths.
"""
import argparse
import glob
import json
import os
import re
import statistics
import sys
from collections import Counter

FLAG_CTX = 150_000       # a main-thread context above this is a flag
FLAG_PER_CALL = 150_000  # cache-read tokens per call above this is a flag
FLAG_REREAD = 3          # the same file read this many times in one agent is a flag


def load(path):
    events = []
    with open(path, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line:
                continue
            try:
                obj = json.loads(line)
            except ValueError:
                continue
            if isinstance(obj, dict):
                events.append(obj)
    return events


def text_of(content):
    if isinstance(content, str):
        return content
    if isinstance(content, list):
        return " ".join(b.get("text", "") for b in content if isinstance(b, dict) and b.get("type") == "text")
    return ""


def analyse(path):
    """One transcript file -> counts. Usage is deduplicated per API response (message.id)."""
    events = load(path)
    calls = {}          # message id -> (model, usage); last write wins (final output count)
    tool_names = {}     # tool_use id -> tool name
    seen_tool = set()
    seen_result = set()
    tools = Counter()
    reads = Counter()
    bash_heads = Counter()  # first word of each Bash command (git, gh, python, ...)
    bash_waits = 0          # Bash calls that sleep or loop: polling a status, the usual waste
    agents = []         # (subagent_type, description)
    result_chars = Counter()
    result_sizes = []   # (chars, tool name)
    compacts = 0
    turn_ms = 0
    stamps = []
    first_ask = None
    turn_names = []     # real prompts in order; a turn is one prompt plus the calls it caused
    turn_of = {}        # message id -> turn index (0 = before the first prompt)

    for ev in events:
        if ev.get("timestamp"):
            stamps.append(ev["timestamp"])
        if ev.get("type") == "derived-from" and any(s.get("via") == "compact" for s in ev.get("sessions", [])):
            compacts += 1
        if ev.get("type") == "system":
            if "compact" in str(ev.get("subtype", "")):
                compacts += 1
            if ev.get("subtype") == "turn_duration":
                turn_ms += int(ev.get("durationMs") or 0)
        msg = ev.get("message")
        if not isinstance(msg, dict):
            continue
        content = msg.get("content")
        if ev.get("type") == "user":
            text = re.sub(r"<system-reminder>.*?</system-reminder>", "", text_of(content), flags=re.S).strip()
            # A prompt: text left after removing injected reminders, and not a machine message.
            # <pasted_content> counts (the owner's pasted brief); agent messages and command echoes do not.
            if text and not re.match(r"<(agent-message|task-notification|command-|local-command)", text):
                snippet = re.sub(r"\s+", " ", text)[:90]
                if first_ask is None:
                    first_ask = snippet
                turn_names.append(snippet)
        if isinstance(content, list):
            for block in content:
                if not isinstance(block, dict):
                    continue
                if block.get("type") == "tool_use" and block.get("id") not in seen_tool:
                    seen_tool.add(block.get("id"))
                    name = block.get("name", "?")
                    tool_names[block.get("id")] = name
                    tools[name] += 1
                    inp = block.get("input") or {}
                    if name == "Read":
                        reads[inp.get("file_path", "?")] += 1
                    if name == "Bash":
                        cmd = str(inp.get("command", "")).strip()
                        head = cmd.split()[0] if cmd.split() else "?"
                        bash_heads[head] += 1
                        if re.search(r"\bsleep\s+\d|\buntil\b|\bwhile\b", cmd):
                            bash_waits += 1
                    if name in ("Agent", "Task"):
                        agents.append((inp.get("subagent_type", "?"), str(inp.get("description", ""))[:70]))
                elif block.get("type") == "tool_result" and block.get("tool_use_id") not in seen_result:
                    seen_result.add(block.get("tool_use_id"))
                    body = block.get("content")
                    if isinstance(body, str):
                        size = len(body)
                    elif isinstance(body, list):
                        size = sum(len(b.get("text", "")) for b in body if isinstance(b, dict))
                    else:
                        size = 0
                    name = tool_names.get(block.get("tool_use_id"), "?")
                    result_chars[name] += size
                    result_sizes.append((size, name))
        usage = msg.get("usage")
        if usage and msg.get("id"):
            turn_of.setdefault(msg["id"], len(turn_names))
            calls[msg["id"]] = (msg.get("model", "?"), usage)

    keys = ("input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens", "output_tokens")
    sums = {k: 0 for k in keys}
    models = Counter()
    ctx = []
    for model, usage in calls.values():
        models[model] += 1
        vals = [int(usage.get(k) or 0) for k in keys]
        for k, v in zip(keys, vals):
            sums[k] += v
        ctx.append(vals[0] + vals[1] + vals[2])  # the prompt the call re-read: input + cache write + cache read

    return {
        "path": path,
        "calls": len(calls),
        "models": dict(models),
        "input": sums["input_tokens"],
        "cache_write": sums["cache_creation_input_tokens"],
        "cache_read": sums["cache_read_input_tokens"],
        "output": sums["output_tokens"],
        "total": sum(sums.values()),
        "ctx_first": ctx[0] if ctx else 0,
        "ctx_last": ctx[-1] if ctx else 0,
        "ctx_max": max(ctx) if ctx else 0,
        "ctx_median": int(statistics.median(ctx)) if ctx else 0,
        "tools": dict(tools),
        "reads": reads,
        "bash_heads": dict(bash_heads),
        "bash_waits": bash_waits,
        "agents": agents,
        "result_chars": dict(result_chars),
        "top_results": sorted(result_sizes, reverse=True)[:8],
        "compacts": compacts,
        "turn_minutes": round(turn_ms / 60000, 1),
        "start": min(stamps) if stamps else "",
        "end": max(stamps) if stamps else "",
        "first_ask": first_ask or "",
        "turns": turn_totals(calls, turn_of, turn_names),
    }


def turn_totals(calls, turn_of, turn_names):
    """Per prompt: calls and total tokens it caused, for the costliest-turns list."""
    per = {}
    for mid, (_, usage) in calls.items():
        idx = turn_of.get(mid, 0)
        row = per.setdefault(idx, [0, 0])
        row[0] += 1
        row[1] += sum(int(usage.get(k) or 0) for k in ("input_tokens", "cache_creation_input_tokens",
                                                       "cache_read_input_tokens", "output_tokens"))
    out = []
    for idx, (n, total) in per.items():
        label = turn_names[idx - 1] if 0 < idx <= len(turn_names) else "(before first prompt)"
        out.append((total, n, idx, label))
    return sorted(out, reverse=True)


def session_parts(top_jsonl):
    """Top-level transcript plus each subagent transcript with its meta (agentType, description, models)."""
    parts = [("main", analyse(top_jsonl), {})]
    base = top_jsonl[: -len(".jsonl")]
    for sub in sorted(glob.glob(os.path.join(base, "subagents", "*.jsonl"))):
        meta_path = sub[: -len(".jsonl")] + ".meta.json"
        meta = {}
        if os.path.exists(meta_path):
            with open(meta_path, encoding="utf-8", errors="replace") as handle:
                meta = json.load(handle)
        parts.append(("sub", analyse(sub), meta))
    return parts


def fmt(n):
    return f"{n:,}"


def print_session(top_jsonl):
    parts = session_parts(top_jsonl)
    grand = sum(p[1]["total"] for p in parts) or 1
    print(f"# Session {os.path.basename(top_jsonl)}")
    print(f"window {parts[0][1]['start']} -> {parts[0][1]['end']}; compactions in main: {parts[0][1]['compacts']}")
    print(f"first ask: {parts[0][1]['first_ask']}\n")
    print("| Agent | Model(s) | Calls | Cache write | Cache read | Output | Total | Share | Ctx median / max |")
    print("|---|---|---:|---:|---:|---:|---:|---:|---:|")
    for kind, r, meta in parts:
        label = "main session" if kind == "main" else (meta.get("description") or os.path.basename(r["path"]))
        model = ", ".join(sorted(r["models"])) or "-"
        if meta.get("model"):
            model += f" (asked {meta['model']})"
        print(f"| {label} | {model} | {r['calls']} | {fmt(r['cache_write'])} | {fmt(r['cache_read'])} | "
              f"{fmt(r['output'])} | {fmt(r['total'])} | {100 * r['total'] / grand:.0f}% | "
              f"{fmt(r['ctx_median'])} / {fmt(r['ctx_max'])} |")
    total = sum(p[1]["total"] for p in parts)
    print(f"| **All** | | {sum(p[1]['calls'] for p in parts)} | {fmt(sum(p[1]['cache_write'] for p in parts))} | "
          f"{fmt(sum(p[1]['cache_read'] for p in parts))} | {fmt(sum(p[1]['output'] for p in parts))} | "
          f"**{fmt(total)}** | 100% | |")
    cache_read = sum(p[1]["cache_read"] for p in parts)
    print(f"\nCache read is {100 * cache_read / max(total, 1):.0f}% of the total; "
          f"new work (cache write + output) is {fmt(total - cache_read)}.\n")

    print("## Flags")
    flags = []
    main = parts[0][1]
    if main["ctx_max"] > FLAG_CTX:
        flags.append(f"Main context reached {fmt(main['ctx_max'])} tokens; every later call re-reads it. "
                     f"Cache read grows with calls x context, so long runs cost more per call.")
    if main["compacts"]:
        flags.append(f"Main session was compacted {main['compacts']} time(s): context was summarised and "
                     f"re-entered, which is a cost and a risk of lost rules.")
    for kind, r, meta in parts:
        label = "main session" if kind == "main" else (meta.get("description") or "subagent")
        if kind == "sub" and r["calls"] and r["cache_read"] / r["calls"] > FLAG_PER_CALL:
            flags.append(f"{label}: {fmt(r['cache_read'] // r['calls'])} cache-read tokens per call over "
                         f"{r['calls']} calls. Its context was large, so a smaller brief or fewer calls would cut it.")
        if kind == "sub" and meta.get("model") and r["models"] \
                and not any(meta["model"] in used for used in r["models"]):
            flags.append(f"{label}: asked for {meta['model']} but usage shows {', '.join(sorted(r['models']))}. "
                         f"Check the model the work was priced at.")
        for path, n in r["reads"].most_common(3):
            if n >= FLAG_REREAD:
                flags.append(f"{label}: read {os.path.basename(path)} {n} times. Read once, or pass the excerpt.")
    if not flags:
        flags.append("No flags at these thresholds.")
    for item in flags:
        print(f"- {item}")

    print("\n## Costliest prompts (main session; a prompt and the calls it caused)")
    turns = parts[0][1]["turns"]
    turn_sum = sum(t[0] for t in turns) or 1
    for total, n, idx, label in turns[:8]:
        print(f"- #{idx}: {fmt(total)} tokens ({100 * total / turn_sum:.0f}%), {n} calls. {label}")

    print("\n## Tool calls (all agents)")
    tools = Counter()
    for _, r, _ in parts:
        tools.update(r["tools"])
    for name, n in tools.most_common(15):
        print(f"- {name}: {n}")

    print("\n## Largest tool results (characters that entered context)")
    chars = Counter()
    for _, r, _ in parts:
        chars.update(r["result_chars"])
    for name, n in chars.most_common(8):
        print(f"- {name}: {fmt(n)} chars in total")
    biggest = sorted((s for _, r, _ in parts for s in r["top_results"]), reverse=True)[:8]
    for size, name in biggest:
        print(f"- single {name} result: {fmt(size)} chars")

    print("\n## Bash commands by first word (all agents)")
    heads = Counter()
    waits = 0
    for _, r, _ in parts:
        heads.update(r["bash_heads"])
        waits += r["bash_waits"]
    for head, n in heads.most_common(12):
        print(f"- {head}: {n}")
    print(f"- Bash calls that sleep or loop (polling): {waits}")

    print("\n## Tools per agent (top 4)")
    for kind, r, meta in parts:
        label = "main session" if kind == "main" else (meta.get("description") or "subagent")
        top = ", ".join(f"{n} {name}" for name, n in Counter(r["tools"]).most_common(4)) or "-"
        print(f"- {label}: {top}")

    print("\n## Subagents spawned")
    spawned = [a for _, r, _ in parts for a in r["agents"]]
    if not spawned:
        print("- none")
    for kind_, desc in spawned:
        print(f"- {kind_}: {desc}")


def print_all(project_dir):
    tops = sorted(p for p in glob.glob(os.path.join(project_dir, "*.jsonl")))
    rows = []
    for top in tops:
        parts = session_parts(top)
        main = parts[0][1]
        total = sum(p[1]["total"] for p in parts)
        calls = sum(p[1]["calls"] for p in parts)
        models = sorted({m for _, r, _ in parts for m in r["models"]})
        rows.append((main["start"], total, calls, len(parts) - 1, main["compacts"], models, main["first_ask"]))
    rows.sort()
    print("| Start (UTC) | Total | Calls | Subagents | Compactions | Models | First ask |")
    print("|---|---:|---:|---:|---:|---|---|")
    for start, total, calls, subs, compacts, models, ask in rows:
        print(f"| {start[:16]} | {fmt(total)} | {calls} | {subs} | {compacts} | {', '.join(models)} | {ask} |")
    print("\nThe first ask is the trigger line. Group runs by it to see which runs repeat the same routine.")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("session", nargs="?", help="top-level session .jsonl")
    ap.add_argument("--all", metavar="PROJECT_DIR", help="summarise every session in a project folder")
    args = ap.parse_args()
    if args.all:
        print_all(args.all)
    elif args.session:
        print_session(args.session)
    else:
        ap.print_help()
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
