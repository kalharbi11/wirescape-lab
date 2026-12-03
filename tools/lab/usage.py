# SPDX-License-Identifier: GPL-3.0-only
"""Summarise a `claude -p --output-format stream-json` file: usage, limit detection, handoff note.

Never prints transcript text: the step summary gets one usage line; the result text goes only to
DIR/handoff.md (which publish.py posts as the handoff note).
"""
import argparse
import json
import os
import re
import sys
from collections import Counter
from datetime import datetime, timedelta, timezone
from zoneinfo import ZoneInfo

ET = ZoneInfo("America/New_York")
HANDOFF_LINES = 60
HANDOFF_CHARS = 6000
CUT = "\n\n[... cut by usage.py]"
LIMIT_TEXT = re.compile(r"(?i)hit your (.*?)limit|usage limit")
RESETS = re.compile(r"(?i)resets\s+(.+)")
TIME = re.compile(r"(?i)^(?:(mon|tue|wed|thu|fri|sat|sun)[a-z]*\.?,?\s+)?(\d{1,2})(?::(\d{2}))?\s*(am|pm)\b"
                  r"(?:\s*\(([A-Za-z_]+/[A-Za-z_]+)\))?")
DAYS = ["mon", "tue", "wed", "thu", "fri", "sat", "sun"]
TOKEN_KEYS = {"input": ("inputTokens", "input_tokens"),
              "output": ("outputTokens", "output_tokens"),
              "cache_write": ("cacheCreationInputTokens", "cache_creation_input_tokens"),
              "cache_read": ("cacheReadInputTokens", "cache_read_input_tokens")}
RATE_KEYS = ("type", "subtype", "rate_limit_info", "attempt", "retry_delay_ms")


def read_events(path):
    events = []
    with open(path, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            try:
                obj = json.loads(line)
            except ValueError:
                continue
            if isinstance(obj, dict):
                events.append(obj)
    return events


def _int(value):
    return value if isinstance(value, int) and not isinstance(value, bool) else 0


def _float(value):
    return float(value) if isinstance(value, (int, float)) and not isinstance(value, bool) else 0.0


def _is_rate_event(ev):
    kinds = f"{ev.get('type', '')} {ev.get('subtype', '')}"
    return "rate_limit" in kinds or ev.get("error") == "rate_limit"


def _iso(dt):
    return dt.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def parse_resets_at(value, now):
    """`resetsAt` as epoch seconds or ISO -> ISO UTC; None when it does not parse."""
    if isinstance(value, (int, float)) and not isinstance(value, bool):
        try:
            return _iso(datetime.fromtimestamp(value, timezone.utc))
        except (OverflowError, OSError, ValueError):
            return None
    if isinstance(value, str):
        try:
            dt = datetime.fromisoformat(value.replace("Z", "+00:00"))
        except ValueError:
            return None
        return _iso(dt if dt.tzinfo else dt.replace(tzinfo=timezone.utc))
    return None


def parse_reset_text(text, now):
    """`3:45pm`, `Mon 12:00am`, `3pm (America/New_York)` -> next such instant (ISO UTC), else None."""
    m = TIME.match(text.strip())
    if not m:
        return None
    day, hour, minute, ampm, zone = m.groups()
    hour, minute = int(hour), int(minute or 0)
    if not 1 <= hour <= 12 or minute > 59:
        return None
    hour = hour % 12 + (12 if ampm.lower() == "pm" else 0)
    tz = ET
    if zone:
        try:
            tz = ZoneInfo(zone)
        except (KeyError, ValueError):
            tz = ET
    local = now.astimezone(tz)
    cand = local.replace(hour=hour, minute=minute, second=0, microsecond=0)
    if day:
        cand += timedelta(days=(DAYS.index(day.lower()[:3]) - cand.weekday()) % 7)
        if cand <= local:
            cand += timedelta(days=7)
    elif cand <= local:
        cand += timedelta(days=1)
    return _iso(cand)


def _kind(text):
    low = (text or "").lower()
    if "week" in low or "seven_day" in low or "7-day" in low:
        return "weekly"
    if "session" in low or "five_hour" in low or "5-hour" in low or "5 hour" in low:
        return "session"
    return "other"


def detect_limit(rate_events, texts, now):
    for ev in rate_events:
        info = ev.get("rate_limit_info")
        if isinstance(info, dict) and info.get("status") == "rejected":
            kind = info.get("rateLimitType") or info.get("type") or ""
            return {"hit": True, "text": f"rate limit rejected ({kind})" if kind else "rate limit rejected",
                    "resets_at": parse_resets_at(info.get("resetsAt"), now), "kind": _kind(str(kind))}
    for text in texts:
        if not isinstance(text, str):
            continue
        m = LIMIT_TEXT.search(text)
        if not m:
            continue
        line = next((ln for ln in text.splitlines() if LIMIT_TEXT.search(ln)), text)[:200].strip()
        resets = RESETS.search(text)
        return {"hit": True, "text": line, "kind": _kind(line),
                "resets_at": parse_reset_text(resets.group(1), now) if resets else None}
    return {"hit": False, "text": None, "resets_at": None, "kind": None}


def summarise(events, task=None, now=None):
    """Pure: events (parsed stream lines) -> the usage dict and the result text."""
    now = now or datetime.now(timezone.utc)
    task = task or {}
    result = next((ev for ev in reversed(events) if ev.get("type") == "result"), None)
    tools, bash, rate_events = Counter(), Counter(), []
    peak, last_text = 0, None
    tier, tier_seen, rate_last = None, set(), None
    for ev in events:
        if _is_rate_event(ev):
            rate_events.append({k: ev[k] for k in RATE_KEYS if k in ev})
            if ev.get("type") == "rate_limit_event":
                rate_last = rate_events[-1]
        if ev.get("type") != "assistant":
            continue
        msg = ev.get("message") if isinstance(ev.get("message"), dict) else {}
        usage = msg.get("usage") if isinstance(msg.get("usage"), dict) else {}
        cc = usage.get("cache_creation")
        mid = msg.get("id")
        if isinstance(cc, dict) and not (isinstance(mid, str) and mid in tier_seen):
            if isinstance(mid, str):
                tier_seen.add(mid)
            tier = tier or {"5m": 0, "1h": 0}
            tier["5m"] += _int(cc.get("ephemeral_5m_input_tokens"))
            tier["1h"] += _int(cc.get("ephemeral_1h_input_tokens"))
        if ev.get("parent_tool_use_id") is None and usage:
            peak = max(peak, _int(usage.get("input_tokens")) + _int(usage.get("cache_read_input_tokens"))
                       + _int(usage.get("cache_creation_input_tokens")))
        content = msg.get("content") if isinstance(msg.get("content"), list) else []
        for block in content:
            if not isinstance(block, dict):
                continue
            if block.get("type") == "tool_use":
                name = str(block.get("name", "?"))
                tools[name] += 1
                cmd = (block.get("input") or {}).get("command") if isinstance(block.get("input"), dict) else None
                if name == "Bash" and isinstance(cmd, str) and cmd.split():
                    bash[cmd.split()[0]] += 1
            elif block.get("type") == "text" and ev.get("parent_tool_use_id") is None:
                last_text = block.get("text")

    res = result or {}
    by_model = {}
    model_usage = res.get("modelUsage") if isinstance(res.get("modelUsage"), dict) else {}
    for model, mu in model_usage.items():
        if isinstance(mu, dict):
            row = {k: _int(mu.get(keys[0])) for k, keys in TOKEN_KEYS.items()}
            row["cost_usd"] = _float(mu.get("costUSD"))
            by_model[model] = row
    if by_model:
        tokens = {k: sum(row[k] for row in by_model.values()) for k in TOKEN_KEYS}
    else:
        flat = res.get("usage") if isinstance(res.get("usage"), dict) else {}
        tokens = {k: _int(flat.get(keys[1])) for k, keys in TOKEN_KEYS.items()}
    model = max(by_model, key=lambda m: (by_model[m]["cost_usd"], by_model[m]["output"])) if by_model \
        else task.get("model")

    result_text = res.get("result") if isinstance(res.get("result"), str) else ""
    errors = res.get("errors") if isinstance(res.get("errors"), list) else []
    texts = [result_text, *[e if isinstance(e, str) else json.dumps(e) for e in errors], last_text]
    if result and not res.get("is_error"):
        # A successful run's handoff may discuss limits (e.g. work on this very script): only a
        # short text, as the CLI prints for a limit, counts then.
        texts = [t for t in texts if isinstance(t, str) and len(t) <= 300]
    usage = {
        "model": model,
        "num_turns": res.get("num_turns"),
        "duration_ms": res.get("duration_ms"),
        "duration_api_ms": res.get("duration_api_ms"),
        "subtype": res.get("subtype"),
        "is_error": bool(res.get("is_error")) if result else True,
        "cost_usd": _float(res.get("total_cost_usd")),
        "tokens": tokens,
        "by_model": by_model,
        "peak_context": peak,
        "tools": dict(tools),
        "bash_top": [w for w, _ in bash.most_common(8)],
        "subagents": tools["Agent"] + tools["Task"],
        "rate_limit_events": rate_events[:5],
        "rate_limit_last": rate_last,
        "cache_write_tier": tier,
        "limit": detect_limit(rate_events, texts, now),
        "result_missing": result is None,
    }
    return usage, result_text


def cut_handoff(text):
    lines = text.splitlines()
    out = "\n".join(lines[:HANDOFF_LINES])
    if len(lines) > HANDOFF_LINES or len(out) > HANDOFF_CHARS:
        return out[:HANDOFF_CHARS - len(CUT)] + CUT
    return out


def outcome(usage):
    if usage["limit"]["hit"]:
        return "limit"
    if usage["result_missing"]:
        return "no result"
    return "error" if usage["is_error"] else (usage["subtype"] or "ok")


def summary_line(role, usage):
    t = usage["tokens"]
    total = sum(t.values())
    return (f"{role}: model {usage['model']}, {usage['num_turns']} turns, {total:,} tokens (in {t['input']} / out "
            f"{t['output']} / cache write {t['cache_write']} / cache read {t['cache_read']}), peak context "
            f"{usage['peak_context']}, outcome {outcome(usage)}; CLI cost estimate ${usage['cost_usd']:.2f} (not used)")


ROLES = {"build": "builder", "fix": "fixer", "probe": "probe"}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--stream", required=True, help="stream-json file written by claude -p")
    ap.add_argument("--task", help="task.json from prepare.py (absent for Architect and reviewer runs)")
    ap.add_argument("--role", help="role for the summary line (default: from task mode, else architect)")
    ap.add_argument("--out", required=True, help="directory for usage.json and handoff.md")
    args = ap.parse_args(argv)
    task = {}
    if args.task:
        with open(args.task, encoding="utf-8") as handle:
            task = json.load(handle)
    events = read_events(args.stream) if os.path.exists(args.stream) else []
    usage, text = summarise(events, task)
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "usage.json"), "w", encoding="utf-8") as handle:
        json.dump(usage, handle, indent=1)
    with open(os.path.join(args.out, "handoff.md"), "w", encoding="utf-8") as handle:
        handle.write(cut_handoff(text))
    mode = task.get("mode") if isinstance(task.get("mode"), str) else ""
    role = args.role or ROLES.get(mode, mode[:20] or "architect")
    # The stream is the model's stdout and can hold anything: one line, so nothing in it becomes a
    # workflow command (`::...`) or extra step-summary markup.
    line = " ".join(summary_line(role, usage).split())[:400]
    print(line)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as handle:
            handle.write(line + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
