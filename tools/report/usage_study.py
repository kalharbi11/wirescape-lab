# SPDX-License-Identifier: GPL-3.0-only
"""US-1 (proposal 0036 section 4): runs, summaries and subscription-meter intervals from the ledger.

A pure function from ledger lines (the JSON objects of facts/workflow/run-data/ledger.jsonl, as written
by tools/lab/collect.py) to three tables. Standard library only, no network. Unknown values are None
(shown as `null`), never 0. The report never feeds dispatch.

Conventions (the ledger has no per-event clock):
- A run's meter readings are stamped with the line's `t` (the only clock the ledger has). A run's start is
  `started` if the line has it, else `t` minus `duration_ms`, else `t`. So a run that began before an
  interval and reported inside it is not "started inside".
- Intervals are half-open [a, b): a run starting exactly at a reading belongs to the interval that starts
  there. Two readings at the same instant form no interval.
"""
import argparse
import json
import sys
from datetime import datetime, timedelta, timezone

# USD per million tokens. Source: facts/workflow/usage-cost-model-2026-12-03.md section 2 (Haiku at
# prompts up to 100K). The ledger does not record the cache-write tier, so cache writes are priced at
# the 5-minute tier; the 1h price is kept for reference.
PRICES_SOURCE = "facts/workflow/usage-cost-model-2026-12-03.md section 2"
PRICES = {
    "fable": {"input": 8.0, "output": 40.0, "cache_write": 10.0, "cache_write_1h": 16.0, "cache_read": 0.20},
    "opus": {"input": 4.0, "output": 20.0, "cache_write": 5.0, "cache_write_1h": 8.0, "cache_read": 0.20},
    "sonnet": {"input": 2.0, "output": 10.0, "cache_write": 2.5, "cache_write_1h": 4.0, "cache_read": 0.10},
    "haiku": {"input": 0.10, "output": 0.50, "cache_write": 0.125, "cache_write_1h": 0.20, "cache_read": 0.01},
}
TOKEN_TYPES = ("input", "output", "cache_write", "cache_read")
WINDOWS = ("five_hour", "seven_day")
SKIP_KINDS = ("tick", "archive")


def family(model):
    low = str(model).lower() if model is not None else ""
    for fam in PRICES:
        if fam in low:
            return fam
    return None


def _num(v):
    return v if isinstance(v, (int, float)) and not isinstance(v, bool) else None


def _sum(values):
    vals = [v for v in values if v is not None]
    return round(sum(vals), 6) if vals else None


def reprice(tokens, model):
    """Cost in USD of a dict of token types at the facts-file prices; None if model or a figure is unknown."""
    fam = family(model)
    if fam is None or any(_num(tokens.get(k)) is None for k in TOKEN_TYPES):
        return None
    return round(sum(tokens[k] * PRICES[fam][k] for k in TOKEN_TYPES) / 1e6, 6)


def parse_time(value):
    if not isinstance(value, str):
        return None
    try:
        dt = datetime.fromisoformat(value.strip().replace("Z", "+00:00"))
    except ValueError:
        return None
    return dt if dt.tzinfo else dt.replace(tzinfo=timezone.utc)


def _iso(dt):
    return dt.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ") if dt else None


def _start(line):
    t = parse_time(line.get("t"))
    s = parse_time(line.get("started"))
    if s:
        return s
    d = _num(line.get("duration_ms"))
    return t - timedelta(milliseconds=d) if t and d else t


def _models(line):
    """[(model, {token types, cost_usd})] for a line: its by_model rows, else its flat totals."""
    bm = line.get("by_model")
    if isinstance(bm, dict) and bm:
        return [(m, {**{k: _num(r.get(k)) for k in TOKEN_TYPES}, "cost_usd": _num(r.get("cost_usd"))})
                for m, r in sorted(bm.items()) if isinstance(r, dict)]
    tok = line.get("tokens") if isinstance(line.get("tokens"), dict) else {}
    if not tok and not line.get("model"):
        return []
    return [(line.get("model"), {**{k: _num(tok.get(k)) for k in TOKEN_TYPES}, "cost_usd": _num(line.get("cost_usd"))})]


def _readings(line):
    """[(window, utilization, resetsAt)] from a line's rate_limit_events, in order. Utilization is never defaulted."""
    out = []
    events = line.get("rate_limit_events")
    for ev in events if isinstance(events, list) else []:
        if not isinstance(ev, dict):
            continue
        info = ev.get("rate_limit_info") if isinstance(ev.get("rate_limit_info"), dict) else None
        wins = info.get("unifiedWindows") if info and isinstance(info.get("unifiedWindows"), dict) else {}
        for w in WINDOWS:
            wd = wins.get(w)
            if isinstance(wd, dict) and _num(wd.get("utilization")) is not None:
                out.append((w, float(wd["utilization"]), wd.get("resetsAt", info.get("resetsAt"))))
        top = info if info is not None else ev
        if not wins and top.get("rateLimitType") in WINDOWS and _num(top.get("utilization")) is not None:
            out.append((top["rateLimitType"], float(top["utilization"]), top.get("resetsAt")))
    return out


def _is_job(line):
    return isinstance(line, dict) and line.get("kind") not in SKIP_KINDS


def build(lines, since=None):
    """(runs, summaries, intervals): three tables. `since` is an ISO string or datetime; lines before it are dropped."""
    since = parse_time(since) if isinstance(since, str) else since
    jobs = []
    for ln in lines:
        if not _is_job(ln):
            continue
        t = parse_time(ln.get("t"))
        if since and (t is None or t < since):
            continue
        jobs.append(ln)
    jobs.sort(key=lambda ln: (_iso(_start(ln)) or "", str(ln.get("role")), str(ln.get("issue"))))

    runs, readings = [], []
    for ln in jobs:
        start = _start(ln)
        ms = _models(ln)
        tok = {k: _sum([r[k] for _, r in ms]) for k in TOKEN_TYPES}
        reps = [reprice(r, m) for m, r in ms]
        rd = _readings(ln)
        row = {
            "time": _iso(start), "role": ln.get("role"), "issue": ln.get("issue"),
            "model": ", ".join(str(m) for m, _ in ms) if ms else None,
            "tier": ln.get("tier"), **tok,
            "cost_usd": _num(ln.get("cost_usd")),
            "repriced_usd": None if not reps or any(r is None for r in reps) else round(sum(reps), 6),
            "num_turns": ln.get("num_turns"), "peak_context": ln.get("peak_context"),
            "subagents": ln.get("subagents"),
        }
        for w in WINDOWS:
            vals = [u for ww, u, _ in rd if ww == w]
            row[w + "_first"] = vals[0] if vals else None
            row[w + "_last"] = vals[-1] if vals else None
        runs.append(row)
        for w, u, r in rd:
            readings.append({"time": parse_time(ln.get("t")), "window": w, "utilization": u, "resetsAt": r})
        row["_start"], row["_models"] = start, ms
    return ([_public(r) for r in runs], _summaries(runs), _intervals(runs, readings))


def _public(row):
    return {k: v for k, v in row.items() if not k.startswith("_")}


def _share(value, total):
    return round(value / total, 4) if value is not None and total else None


def _summaries(runs):
    out = {"by_role": [], "by_model": [], "by_token_type": []}
    def add(d, key, v):
        if v is not None:
            d[key] = d.get(key, 0) + v

    groups = {"by_role": ({}, {}), "by_model": ({}, {})}
    type_tok, type_cost = {}, {}
    for r in runs:
        role_tok = sum(v for v in (r[k] for k in TOKEN_TYPES) if v is not None) if any(r[k] is not None for k in TOKEN_TYPES) else None
        add(groups["by_role"][0], r["role"], role_tok)
        add(groups["by_role"][1], r["role"], r["cost_usd"])
        for m, row in r["_models"]:
            mt = sum(row[k] for k in TOKEN_TYPES if row[k] is not None) if any(row[k] is not None for k in TOKEN_TYPES) else None
            add(groups["by_model"][0], m, mt)
            add(groups["by_model"][1], m, row["cost_usd"])
            fam = family(m)
            for k in TOKEN_TYPES:
                add(type_tok, k, row[k])
                add(type_cost, k, None if fam is None or row[k] is None else row[k] * PRICES[fam][k] / 1e6)
    for name, (tk, cs) in groups.items():
        keys = sorted(set(tk) | set(cs), key=str)
        tt, tc = _sum(tk.values()), _sum(cs.values())
        out[name] = [{"key": k, "tokens": tk.get(k), "token_share": _share(tk.get(k), tt),
                      "cost_usd": _r(cs.get(k)), "cost_share": _share(cs.get(k), tc)} for k in keys]
    tt, tc = _sum(type_tok.values()), _sum(type_cost.values())
    out["by_token_type"] = [{"key": k, "tokens": type_tok.get(k), "token_share": _share(type_tok.get(k), tt),
                             "cost_usd": _r(type_cost.get(k)), "cost_share": _share(type_cost.get(k), tc)}
                            for k in TOKEN_TYPES]
    return out


def _r(v):
    return None if v is None else round(v, 6)


def _intervals(runs, readings):
    out = []
    for w in WINDOWS:
        rs = sorted((r for r in readings if r["window"] == w and r["time"] is not None), key=lambda r: r["time"])
        for a, b in zip(rs, rs[1:]):
            if a["resetsAt"] != b["resetsAt"] or a["time"] == b["time"]:
                continue
            inside = [r for r in runs if r["_start"] is not None and a["time"] <= r["_start"] < b["time"]]
            delta = round(b["utilization"] - a["utilization"], 4)
            fams = {}
            for r in inside:
                for m, row in r["_models"]:
                    f = fams.setdefault(family(m) or "unknown", {k: None for k in (*TOKEN_TYPES, "cost_usd")})
                    for k in (*TOKEN_TYPES, "cost_usd"):
                        if row[k] is not None:
                            f[k] = (f[k] or 0) + row[k]
            out.append({"window": w, "start": _iso(a["time"]), "end": _iso(b["time"]), "resetsAt": a["resetsAt"],
                        "utilization_start": a["utilization"], "utilization_end": b["utilization"],
                        "delta": delta, "runs": len(inside), "by_family": {k: fams[k] for k in sorted(fams)},
                        "cost_usd": _sum([f["cost_usd"] for f in fams.values()]),
                        "outside": delta > 0 and not inside})
    out.sort(key=lambda i: (i["start"], i["window"]))
    return out


def _cell(v):
    if v is None:
        return "null"
    if isinstance(v, float):
        return f"{v:g}"
    if isinstance(v, dict):
        return "; ".join(f"{k}: " + ", ".join(f"{kk}={_cell(vv)}" for kk, vv in x.items()) for k, x in v.items()) or "-"
    return str(v).replace("|", "\\|")


def _table(rows, cols=None):
    if not rows:
        return "_none_\n"
    cols = cols or list(rows[0])
    return "\n".join(["| " + " | ".join(cols) + " |", "|" + "---|" * len(cols)] +
                     ["| " + " | ".join(_cell(r.get(c)) for c in cols) + " |" for r in rows]) + "\n"


def render(runs, summaries, intervals):
    out = ["# Usage study tables", "", f"Re-priced at {PRICES_SOURCE}; cache writes at the 5m price. `null` = not recorded.", "",
           "## Runs", "", _table(runs)]
    out += ["## Summaries", ""]
    for name in ("by_role", "by_model", "by_token_type"):
        out += [f"### {name.replace('_', ' ')}", "", _table(summaries[name])]
    out += ["## Meter intervals", "", _table(intervals)]
    return "\n".join(out)


def read_ledger(path):
    lines = []
    with open(path, encoding="utf-8") as f:
        for raw in f:
            raw = raw.strip()
            if raw:
                try:
                    obj = json.loads(raw)
                except ValueError:
                    continue
                if isinstance(obj, dict):
                    lines.append(obj)
    return lines


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--ledger", required=True)
    ap.add_argument("--since", help="ISO time; earlier lines are dropped")
    ap.add_argument("--out", required=True)
    args = ap.parse_args(argv)
    text = render(*build(read_ledger(args.ledger), args.since))
    with open(args.out, "w", encoding="utf-8") as f:
        f.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
