# SPDX-License-Identifier: GPL-3.0-only
"""US-2 (proposal 0036 section 4): fit the subscription meter against token types per model family.

A standard-library non-negative least-squares (Lawson-Hanson) fit of the five-hour meter's change over the
meter intervals of tools/report/usage_study.py (US-1):

    delta_points(interval) ~= sum over columns c of  w_c * tokens_c(interval) / 1e6

- delta_points is the interval's Δ`five_hour` utilization in percentage points (Δ × 100).
- A column is one token type (output, cache_write, cache_read, input) of one model family (fable, opus,
  sonnet, haiku), summed over the lab runs that started inside the interval. A column that is non-zero in
  fewer than MIN_NONZERO used intervals is merged into its family's `total` column (raw token sum).
- w_c is therefore meter points per million tokens; w_c >= 0.

Excluded intervals (each counted by reason): other windows than five_hour; `outside` intervals (Δ>0 with no
lab run, 0036 G2); intervals that cross their window's reset (`end` at or after `resetsAt`; US-1 already
drops reading pairs whose `resetsAt` differs, 0036 G5); intervals whose runs have an unknown token figure
(`null`) or an unknown model family with tokens. Fewer than MIN_INTERVALS used intervals gives
status `insufficient` with no weights (never invented ones).

The leave-one-out spread refits once per used interval with that interval left out and reports, per weight,
the min, max and jackknife standard error; a weight ratio is "inside the spread" when the price ratio lies
between the min and max of that ratio over the refits.

`main` also writes the v3 trial facts file (US-1 tables, the fit, price ratios, per-task figures, outside use).
"""
import argparse
import math
import os
import subprocess
import sys
from datetime import datetime, timezone

if __package__ in (None, ""):
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
from tools.report import usage_study as us  # noqa: E402

FAMILIES = ("fable", "opus", "sonnet", "haiku")
FIT_TYPES = ("output", "cache_write", "cache_read", "input")
MIN_INTERVALS = 30
MIN_NONZERO = 5
WINDOW = "five_hour"


# ---------------------------------------------------------------- linear algebra (plain Python)

def _solve(m, v):
    """Solve m x = v (square) by Gaussian elimination with partial pivoting. None if singular."""
    n = len(v)
    a = [list(row) + [v[i]] for i, row in enumerate(m)]
    scale = max((abs(x) for row in m for x in row), default=0.0) or 1.0
    for c in range(n):
        p = max(range(c, n), key=lambda r: (abs(a[r][c]), -r))
        if abs(a[p][c]) <= 1e-12 * scale:
            return None
        a[c], a[p] = a[p], a[c]
        for r in range(c + 1, n):
            f = a[r][c] / a[c][c]
            if f:
                for k in range(c, n + 1):
                    a[r][k] -= f * a[c][k]
    x = [0.0] * n
    for r in range(n - 1, -1, -1):
        x[r] = (a[r][n] - sum(a[r][k] * x[k] for k in range(r + 1, n))) / a[r][r]
    return x


def _lstsq(a, b, cols):
    """Least squares on the given column subset (normal equations). {col: value}, or None if singular."""
    m = [[sum(row[i] * row[j] for row in a) for j in cols] for i in cols]
    v = [sum(row[i] * bi for row, bi in zip(a, b)) for i in cols]
    x = _solve(m, v)
    return None if x is None else dict(zip(cols, x))


def nnls(a, b, max_iter=None):
    """Lawson-Hanson non-negative least squares: argmin ||a x - b|| subject to x >= 0. Deterministic."""
    n = len(a[0]) if a else 0
    if n == 0:
        return []
    # Scale columns to unit norm (keeps the sign constraint, improves conditioning); unscale at the end.
    norms = [math.sqrt(sum(row[j] ** 2 for row in a)) or 1.0 for j in range(n)]
    a = [[row[j] / norms[j] for j in range(n)] for row in a]
    tol = 1e-10 * max(1.0, math.sqrt(sum(x * x for x in b)))
    x = [0.0] * n
    passive = []
    blocked = set()
    max_iter = max_iter or 3 * n + 30

    def grad():
        r = [bi - sum(row[j] * x[j] for j in range(n)) for row, bi in zip(a, b)]
        return [sum(row[j] * ri for row, ri in zip(a, r)) for j in range(n)]

    for _ in range(max_iter):
        w = grad()
        cand = [j for j in range(n) if j not in passive and j not in blocked and w[j] > tol]
        if not cand:
            break
        j = max(cand, key=lambda k: (w[k], -k))
        passive.append(j)
        for _inner in range(max_iter):
            z = _lstsq(a, b, sorted(passive))
            if z is None:  # the new column is collinear with the passive set: leave it at zero
                passive.remove(j)
                blocked.add(j)
                break
            if all(z[k] > 0 for k in passive):
                for k in passive:
                    x[k] = z[k]
                break
            alpha = min(x[k] / (x[k] - z[k]) for k in passive if z[k] <= 0)
            for k in passive:
                x[k] += alpha * (z[k] - x[k])
            passive = [k for k in passive if x[k] > 1e-15]
            for k in range(n):
                if k not in passive:
                    x[k] = 0.0
            if not passive:
                break
        if j in passive:
            blocked.clear()
    return [max(0.0, x[j] / norms[j]) for j in range(n)]


# ---------------------------------------------------------------- the design matrix

def _epoch(v):
    if isinstance(v, (int, float)) and not isinstance(v, bool):
        return datetime.fromtimestamp(v, timezone.utc)
    return us.parse_time(v) if isinstance(v, str) else None


def _exclusion(iv):
    if iv.get("window") != WINDOW:
        return "other_window"
    if iv.get("outside"):
        return "outside"
    if us._num(iv.get("delta")) is None:
        return "unknown_delta"
    reset, start, end = _epoch(iv.get("resetsAt")), us.parse_time(iv.get("start")), us.parse_time(iv.get("end"))
    if reset is not None and ((end and end >= reset) or (start and start >= reset)):
        return "crosses_reset"
    for fam, row in (iv.get("by_family") or {}).items():
        vals = [row.get(k) for k in FIT_TYPES]
        if fam not in FAMILIES:
            if any(v is None or v != 0 for v in vals):
                return "unknown_model"
            continue
        if any(us._num(v) is None for v in vals):
            return "unknown_tokens"
    return None


def design(intervals, min_nonzero=MIN_NONZERO):
    """(used intervals, columns, merged, rows, y, excluded counts)."""
    used, excluded = [], {}
    for iv in intervals:
        why = _exclusion(iv)
        if why:
            excluded[why] = excluded.get(why, 0) + 1
        else:
            used.append(iv)
    raw = {f"{f}:{k}": [((iv.get("by_family") or {}).get(f) or {}).get(k) or 0 for iv in used]
           for f in FAMILIES for k in FIT_TYPES}
    columns, merged, values = [], {}, {}
    for f in FAMILIES:
        total = [0] * len(used)
        for k in FIT_TYPES:
            col = f"{f}:{k}"
            if sum(1 for v in raw[col] if v) >= min_nonzero:
                columns.append(col)
                values[col] = raw[col]
            elif any(raw[col]):
                merged.setdefault(f"{f}:total", []).append(col)
                total = [t + v for t, v in zip(total, raw[col])]
        if any(total):
            columns.append(f"{f}:total")
            values[f"{f}:total"] = total
    rows = [[values[c][i] / 1e6 for c in columns] for i in range(len(used))]
    y = [round(iv["delta"] * 100, 6) for iv in used]
    return used, columns, merged, rows, y, excluded


def _rss(rows, y, w):
    return sum((yi - sum(r * wi for r, wi in zip(row, w))) ** 2 for row, yi in zip(rows, y))


def fit(intervals, min_intervals=MIN_INTERVALS, min_nonzero=MIN_NONZERO):
    """The fit as a dict: status, n_intervals, excluded, columns, merged, weights, residual, loo, loo_weights."""
    used, columns, merged, rows, y, excluded = design(intervals, min_nonzero)
    n = len(used)
    out = {"status": "ok", "n_intervals": n, "excluded": excluded, "columns": columns, "merged": merged,
           "units": "meter points (% of the five-hour window) per million tokens",
           "nonzero": {c: sum(1 for row in rows if row[i]) for i, c in enumerate(columns)},
           "weights": None, "residual": None, "loo": None, "loo_weights": None}
    if n < min_intervals or not columns:
        out["status"] = "insufficient"
        out["reason"] = (f"{n} usable intervals, fewer than {min_intervals}" if n < min_intervals
                         else "no token column is non-zero in any usable interval")
        return out
    w = nnls(rows, y)
    rss = _rss(rows, y, w)
    mean = sum(y) / n
    tss = sum((v - mean) ** 2 for v in y)
    out["weights"] = {c: round(v, 9) for c, v in zip(columns, w)}
    out["residual"] = {"rss": round(rss, 9), "rms": round(math.sqrt(rss / n), 9), "tss": round(tss, 9),
                       "sum_delta_points": round(sum(y), 6),
                       "sum_fitted_points": round(sum(sum(r * wi for r, wi in zip(row, w)) for row in rows), 6)}
    loo_w = []
    for i in range(n):
        loo_w.append([round(v, 9) for v in nnls(rows[:i] + rows[i + 1:], y[:i] + y[i + 1:])])
    loo = {}
    for j, c in enumerate(columns):
        vals = [lw[j] for lw in loo_w]
        m = sum(vals) / n
        loo[c] = {"min": min(vals), "max": max(vals),
                  "jackknife_se": round(math.sqrt((n - 1) / n * sum((v - m) ** 2 for v in vals)), 9)}
    out["loo"] = loo
    out["loo_weights"] = loo_w
    return out


def _r(num, den):
    if den > 0:
        return num / den
    return math.inf if num > 0 else None


def ratio(res, num, den):
    """Fitted ratio of two weights and its leave-one-out range. `fit` is None when not identified."""
    out = {"num": num, "den": den, "fit": None, "min": None, "max": None, "undefined_refits": None}
    if res.get("status") != "ok" or num not in res["columns"] or den not in res["columns"]:
        return out
    i, j = res["columns"].index(num), res["columns"].index(den)
    out["fit"] = _r(res["weights"][num], res["weights"][den])
    vals = [_r(lw[i], lw[j]) for lw in res["loo_weights"]]
    known = [v for v in vals if v is not None]
    out["undefined_refits"] = len(vals) - len(known)
    if known:
        out["min"], out["max"] = min(known), max(known)
    return out


def price_ratios():
    """The ratios listed in the cost-model facts file section 2, computed from usage_study.PRICES."""
    p = us.PRICES
    out = []
    for f in FAMILIES:
        out.append((f"{f}:output", f"{f}:cache_read", p[f]["output"] / p[f]["cache_read"], "output vs cache read"))
    for f in ("fable", "opus", "sonnet"):
        out.append((f"{f}:cache_write", f"{f}:cache_read", p[f]["cache_write_1h"] / p[f]["cache_read"],
                    "1h write vs cache read"))
        out.append((f"{f}:cache_write", f"{f}:cache_read", p[f]["cache_write"] / p[f]["cache_read"],
                    "5m write vs cache read"))
    for k, label in (("output", "output"), ("cache_write", "writes"), ("cache_read", "reads")):
        for a, b in (("fable", "sonnet"), ("opus", "sonnet"), ("sonnet", "haiku")):
            out.append((f"{a}:{k}", f"{b}:{k}", p[a][k] / p[b][k], f"{label}: {a} vs {b}"))
    return out


# ---------------------------------------------------------------- per-task figures

def meter_points(starts, intervals):
    """(points, jobs not in any five-hour interval): Σ Δ×100 / runs of the five-hour interval each start is in."""
    pts, unplaced, placed = 0.0, 0, 0
    fh = [(us.parse_time(i["start"]), us.parse_time(i["end"]), i) for i in intervals if i.get("window") == WINDOW]
    for s in starts:
        t = us.parse_time(s) if isinstance(s, str) else s
        hit = next((iv for a, b, iv in fh if t is not None and a <= t < b), None)
        if hit is None or not hit.get("runs") or us._num(hit.get("delta")) is None:
            unplaced += 1
            continue
        placed += 1
        pts += hit["delta"] * 100 / hit["runs"]
    return (round(pts, 6) if placed else None), unplaced


def task_rows(lines, intervals, tasks, since):
    """Per task: jobs (lines with that issue) in the window, tokens by type, cost_usd and meter points."""
    since = us.parse_time(since)
    rows = []
    for num in tasks:
        jobs = [ln for ln in lines if us._is_job(ln) and str(ln.get("issue")) == str(num)
                and (us.parse_time(ln.get("t")) or since) >= since]
        row = {"task": f"#{num}", "jobs": len(jobs),
               "roles": ", ".join(sorted({str(j.get("role")) for j in jobs})) or None}
        for k in us.TOKEN_TYPES:
            vals = [((j.get("tokens") or {}) if isinstance(j.get("tokens"), dict) else {}).get(k) for j in jobs]
            row[k] = None if not jobs or any(us._num(v) is None for v in vals) else sum(vals)
        costs = [us._num(j.get("cost_usd")) for j in jobs]
        row["cost_usd"] = None if not jobs or None in costs else round(sum(costs), 4)
        row["meter_points"], row["jobs_without_interval"] = meter_points([us._iso(us._start(j)) for j in jobs],
                                                                         intervals)
        rows.append(row)
    return rows


# ---------------------------------------------------------------- report

def coverage(runs, intervals):
    """Per window and resetsAt: first and last reading, net rise, Σ interval Δ, Σ (last - first) within lines."""
    out = []
    for w in us.WINDOWS:
        ivs = [i for i in intervals if i["window"] == w]
        for reset in sorted({i["resetsAt"] for i in ivs}, key=str):
            sub = sorted((i for i in ivs if i["resetsAt"] == reset), key=lambda i: i["start"])
            out.append({"window": w, "resetsAt": reset, "first": sub[0]["utilization_start"],
                        "last": sub[-1]["utilization_end"],
                        "net_rise": round(sub[-1]["utilization_end"] - sub[0]["utilization_start"], 4),
                        "sum_interval_delta": round(sum(i["delta"] for i in sub), 4),
                        "intervals": len(sub), "negative_intervals": sum(1 for i in sub if i["delta"] < 0)})
        within = [r[w + "_last"] - r[w + "_first"] for r in runs
                  if r.get(w + "_first") is not None and r.get(w + "_last") is not None]
        mine = [row for row in out if row["window"] == w]
        for row in mine:  # one figure per window: only stated when the window has a single resetsAt
            row["sum_within_line_rise"] = round(sum(within), 4) if within and len(mine) == 1 else None
    return out


def _f(v, nd=4):
    if v is None:
        return "null"
    if isinstance(v, float):
        if math.isinf(v):
            return "inf"
        return f"{v:.{nd}g}"
    return str(v)


def _intervals_table(intervals, limit=200):
    cols = ["window", "start", "end", "resetsAt", "utilization_start", "utilization_end", "delta", "runs",
            "cost_usd", "outside", "by_family"]
    if len(intervals) <= limit:
        return us._table(intervals, cols)
    summary = {}
    for iv in intervals:
        s = summary.setdefault(iv["window"], {"window": iv["window"], "intervals": 0, "sum_delta": 0.0,
                                              "outside": 0, "with_runs": 0})
        s["intervals"] += 1
        s["sum_delta"] = round(s["sum_delta"] + iv["delta"], 4)
        s["outside"] += 1 if iv["outside"] else 0
        s["with_runs"] += 1 if iv["runs"] else 0
    return f"{len(intervals)} intervals, over {limit}: summarised per window.\n\n" + us._table(list(summary.values()))


def report(lines, since, until, last_line_time, commit, tasks, ledger_path, cmd=None):
    runs, summaries, intervals = us.build(lines, since)
    until_dt = us.parse_time(until)
    if until_dt is not None:
        keep = [r for r in runs if (us.parse_time(r["time"]) or until_dt) <= until_dt]
        runs = keep
    res = fit(intervals)
    fh = [i for i in intervals if i["window"] == WINDOW]
    neg = sum(1 for i in fh if i["delta"] < 0)
    out = [
        "<!-- SPDX-License-Identifier: GPL-3.0-only -->",
        "# Usage facts for the v3 first-release trial (0036 US-2)",
        "",
        "Facts only: numbers, sources and method. No recommendation.",
        "",
        "## Sources",
        f"- Ledger: `{ledger_path}` (exported by `tools/lab/collect.py`), {len(lines)} lines; "
        f"**last line time {last_line_time}**.",
        f"- Lab commit: `{commit}`.",
        f"- Window: from the `v3` boundary `{since}` (`tools/lab/config.json` `usage_checkpoints`) to this job's "
        f"start `{until}`.",
        f"- Tables: `tools/report/usage_study.py` (US-1). Fit: `tools/report/usage_fit.py` (US-2). Prices and "
        f"ratios: {us.PRICES_SOURCE}.",
        f"- Regenerate: `{cmd or 'python tools/report/usage_fit.py --ledger ' + ledger_path + ' --since ' + since + ' --until ' + until + ' --out <file>'}`.",
        "",
        "## Method",
        "- Meter readings are the `unifiedWindows` utilizations of each job line's `rate_limit_events`, stamped with "
        "the line's `t` (the ledger has no per-event clock). An interval is two consecutive readings of one window "
        "with the same `resetsAt`; a run belongs to the interval its start falls in (US-1 conventions).",
        f"- Fit: non-negative least squares (Lawson-Hanson) of Δ`five_hour` in points (Δ×100) on tokens per million, "
        f"one column per token type per model family; a column non-zero in fewer than {MIN_NONZERO} used intervals "
        f"is merged into its family's `total`. Excluded: other window, `outside`, crossing a reset, an unknown "
        f"(`null`) token figure or unknown model with tokens. Fewer than {MIN_INTERVALS} used intervals: "
        f"`insufficient`, no weights.",
        "- Spread: one refit per used interval with that interval left out; min, max and jackknife standard error. "
        "A price ratio is inside the spread when it lies between the min and max of the fitted ratio over the refits.",
        "- Per task: jobs are ledger lines whose `issue` is the task, inside the window. Meter points = Σ over its "
        "jobs of (Δ×100 of the five-hour interval the job started in) / (runs that started in that interval). "
        "Review, Lead and Architect lines carry no `issue` and are not attributed to tasks.",
        f"- Of {len(fh)} five-hour intervals, {neg} have Δ<0 (readings are ordered by line time, not event time, "
        "and the meter is account-wide); they are kept in the fit as observed.",
        "",
    ]
    # Coverage: how much of the meter's movement the intervals see
    cov = coverage(runs, intervals)
    out += ["## Meter coverage (what the intervals see)", "",
            "Within one `resetsAt` the window's utilization is not expected to fall; a line's own readings "
            "(first and last `five_hour` of one run) share the line's `t`, so the rise between them forms no "
            "interval (US-1: two readings at the same instant form no interval).", "",
            us._table(cov, ["window", "resetsAt", "first", "last", "net_rise", "sum_interval_delta",
                            "sum_within_line_rise", "intervals", "negative_intervals"])]
    # Fit
    out += ["## Fit of Δ`five_hour` on token types per model family", ""]
    out += [f"- Status: **{res['status']}**" + (f" ({res['reason']})" if res.get("reason") else "") + ".",
            f"- Intervals used: **{res['n_intervals']}**; excluded: "
            + (", ".join(f"{k} {v}" for k, v in sorted(res["excluded"].items())) or "none") + ".",
            f"- Columns: {', '.join(f'`{c}`' for c in res['columns']) or 'none'}; merged into family totals: "
            + (", ".join(f"`{k}` ← {', '.join(v)}" for k, v in sorted(res["merged"].items())) or "none") + ".",
            f"- Units: {res['units']}.", ""]
    if res["status"] == "ok":
        r = res["residual"]
        out += [f"- Residual: RSS {_f(r['rss'])} points², RMS {_f(r['rms'])} points per interval; total sum of "
                f"squares about the mean {_f(r['tss'])}; Σ observed Δ {_f(r['sum_delta_points'])} points, Σ fitted "
                f"{_f(r['sum_fitted_points'])} points.", ""]
        out += ["| column | non-zero intervals | weight | LOO min | LOO max | jackknife SE |", "|---|---|---|---|---|---|"]
        for c in res["columns"]:
            lo = res["loo"][c]
            out.append(f"| `{c}` | {res['nonzero'][c]} | {_f(res['weights'][c])} | {_f(lo['min'])} | "
                       f"{_f(lo['max'])} | {_f(lo['jackknife_se'])} |")
        out.append("")
    else:
        out += ["The fit is **insufficient**: no weights are reported. The tables below are complete.", ""]
    # Ratios
    out += ["## Fitted weight ratios against the price ratios (facts file §2)", "",
            "`null` = not identified (a column merged or absent, a zero denominator weight, or no fit). "
            "`inf` = numerator weight > 0 over a zero denominator.", "",
            "| ratio | price ratio | fitted | LOO min | LOO max | refits undefined | price inside spread |",
            "|---|---|---|---|---|---|---|"]
    for num, den, pr, label in price_ratios():
        q = ratio(res, num, den)
        inside = None if q["min"] is None else (q["min"] <= pr <= q["max"])
        out.append(f"| {label} (`{num}` / `{den}`) | {_f(pr)} | {_f(q['fit'])} | {_f(q['min'])} | {_f(q['max'])} | "
                   f"{_f(q['undefined_refits'])} | {'null' if inside is None else ('yes' if inside else 'no')} |")
    out.append("")
    # Tasks
    out += ["## Per merged trial task (V3_ACCEPTANCE \"First release\" table)", ""]
    out.append(tasks["note"])
    out.append("")
    cols = ["task", "merged", "jobs", "roles", *us.TOKEN_TYPES, "cost_usd", "meter_points", "jobs_without_interval"]
    trows = task_rows(lines, intervals, [t["n"] for t in tasks["table"]], since)
    for row, t in zip(trows, tasks["table"]):
        row["merged"] = t["merged"]
    out += [us._table(trows, cols)]
    if tasks.get("other"):
        out += ["Merged in the window but not rows of the First release table (for completeness):", ""]
        orows = task_rows(lines, intervals, [t["n"] for t in tasks["other"]], since)
        for row, t in zip(orows, tasks["other"]):
            row["merged"] = t["merged"]
        out += [us._table(orows, cols)]
    # Outside
    out += ["## Outside use (0036 G2)", ""]
    for w in us.WINDOWS:
        ws = [i for i in intervals if i["window"] == w]
        o = [i for i in ws if i["outside"]]
        out.append(f"- `{w}`: {len(o)} `outside` intervals of {len(ws)}; summed Δ "
                   f"{_f(round(sum(i['delta'] for i in o), 4)) if o else 'null'}"
                   f"{' (' + _f(round(sum(i['delta'] for i in o) * 100, 4)) + ' points)' if o else ''}.")
    last = max((i["end"] for i in intervals), default=None)
    out += [f"- The last meter reading in the window is at {last}. Use after it, up to {until}, is not "
            "observed by the ledger (no reading), so it is neither lab nor outside here.", ""]
    # US-1 tables
    out += ["## Runs (US-1)", "", us._table(runs)]
    out += ["## Summaries (US-1)", "", f"Re-priced at {us.PRICES_SOURCE}; cache writes at the 5m price.", ""]
    for name in ("by_role", "by_model", "by_token_type"):
        out += [f"### {name.replace('_', ' ')}", "", us._table(summaries[name])]
    out += ["## Meter intervals (US-1)", "", _intervals_table(intervals)]
    out += ["Signed: claude (builder, task #1313), " + (until or "")[:10]]
    return "\n".join(out) + "\n"


def _git_head():
    try:
        return subprocess.run(["git", "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return None


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--ledger", required=True)
    ap.add_argument("--since", required=True, help="ISO time; earlier lines are dropped")
    ap.add_argument("--until", required=True, help="ISO time this job started; later runs are dropped")
    ap.add_argument("--tasks", default="", help="comma list n=merged-time of First release table rows")
    ap.add_argument("--other", default="", help="comma list n=merged-time of other tasks merged in the window")
    ap.add_argument("--note", default="")
    ap.add_argument("--commit", default=None)
    ap.add_argument("--out", required=True)
    args = ap.parse_args(argv)
    lines = us.read_ledger(args.ledger)
    until = us.parse_time(args.until)
    lines = [ln for ln in lines if until is None or (us.parse_time(ln.get("t")) or until) <= until]
    last = max((ln.get("t") for ln in lines if isinstance(ln.get("t"), str)), default=None)

    def parse(s):
        return [{"n": p.split("=")[0], "merged": (p.split("=") + [None])[1]} for p in s.split(",") if p]
    tasks = {"table": parse(args.tasks), "other": parse(args.other), "note": args.note}
    cmd = " ".join(["python tools/report/usage_fit.py"] + [a if " " not in a and a else repr(a) for a in
                                                          (argv if argv is not None else sys.argv[1:])])
    text = report(lines, args.since, args.until, last, args.commit or _git_head(), tasks, args.ledger, cmd)
    with open(args.out, "w", encoding="utf-8") as f:
        f.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
