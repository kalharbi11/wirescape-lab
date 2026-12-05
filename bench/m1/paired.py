#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Strict, device-off M1 base/head evidence, including declared paired-unavailable Chord rows."""
from __future__ import annotations

import argparse
import json
import math
import os
from datetime import datetime, timedelta, timezone
from pathlib import Path
import re
import sys
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from bench.gate.compare import expected_ids, experimental_row_ids, indexed, valid_measured_row

SHA = re.compile(r"[0-9a-f]{40}\Z")
RETIRED = "fixed/abi1_mono"  # exact S4 historical-only metric; never measured on head
CHORD = {"module/essentials.chord/voices1", "module/essentials.chord/voices8"}
REASON = "exit 2: module_cpu_probe: create/prepare failed"
DATE = re.compile(r"\d{4}-\d{2}-\d{2}\Z")
MAX_DECLARED = 3
MAX_STUB_DECLARED = 9  # A268: stub-base M1 entries (no real baseline yet), counted separately
MAX_STUB_DAYS = 14
FIELDS = ("schema", "machine", "architecture", "valgrind_version", "method",
          "configuration", "sample_rate_hz", "measurement_block_frames",
          "lengths_blocks", "note_source")


def _number(x):
    return isinstance(x, (int, float)) and not isinstance(x, bool) and math.isfinite(x)


def _nth_sunday(year, month, n):
    first = datetime(year, month, 1, tzinfo=timezone.utc)
    return first + timedelta(days=(6 - first.weekday()) % 7 + 7 * (n - 1))


def _today_new_york(now=None):
    """Today's date in America/New_York. A Windows runner without the tzdata package has no
    zone data (same precedent as tools/lab/codex_worker.py), so fall back to the US rule:
    EDT (UTC-4) from the 2nd Sunday of March 07:00Z to the 1st Sunday of November 06:00Z,
    EST (UTC-5) otherwise."""
    now = now or datetime.now(timezone.utc)
    try:
        return now.astimezone(ZoneInfo("America/New_York")).strftime("%Y-%m-%d")
    except ZoneInfoNotFoundError:
        pass
    utc = now.astimezone(timezone.utc)
    start = _nth_sunday(utc.year, 3, 2) + timedelta(hours=7)
    end = _nth_sunday(utc.year, 11, 1) + timedelta(hours=6)
    offset = 4 if start <= utc < end else 5
    return (utc - timedelta(hours=offset)).strftime("%Y-%m-%d")


def load_declared():
    """A237: Architect-owned declared override changes. Returns (entries, failures)."""
    path = Path(os.environ.get("WS_M1_CHANGES")
                or ROOT / "docs/workflow/m1-declared-changes.json")
    if not path.exists():
        return [], []
    try:
        doc = json.loads(path.read_text())
    except (OSError, ValueError) as error:
        return [], [f"declared list: not readable JSON: {error}"]
    if not isinstance(doc, dict) or doc.get("format") != 1 or not isinstance(doc.get("changes"), list):
        return [], ['declared list: need {"format":1,"changes":[...]}']
    entries = doc["changes"]
    for c in entries:
        ok = (isinstance(c, dict) and isinstance(c.get("id"), str) and c["id"]
              and (_number(c.get("task")) or (isinstance(c.get("task"), str) and c["task"]))
              and isinstance(c.get("expires"), str) and DATE.fullmatch(c["expires"])
              and _number(c.get("max_percent")) and c["max_percent"] > 1
              and isinstance(c.get("why"), str) and c["why"])
        if ok and "basis" in c and not (isinstance(c["basis"], str) and c["basis"] == "stub"):
            ok = False
        if ok:
            try:
                datetime.strptime(c["expires"], "%Y-%m-%d")
            except ValueError:
                ok = False
        if not ok:
            return [], [f"declared list: bad entry {json.dumps(c)}"]
    stub = [c for c in entries if c.get("basis") == "stub"]
    plain = [c for c in entries if c.get("basis") != "stub"]
    if len(plain) > MAX_DECLARED:
        return [], [f"declared list: too many entries {len(plain)} (max {MAX_DECLARED})"]
    if len(stub) > MAX_STUB_DECLARED:
        return [], [f"declared list: too many stub entries {len(stub)} (max {MAX_STUB_DECLARED})"]
    today = _today_new_york()
    today_date = datetime.strptime(today, "%Y-%m-%d")
    too_far = [c for c in stub
               if datetime.strptime(c["expires"], "%Y-%m-%d") - today_date
               > timedelta(days=MAX_STUB_DAYS)]
    if too_far:
        return [], [f"declared list: stub entry {c['id']} expires too far ({c['expires']}, "
                    f"max {MAX_STUB_DAYS} days)" for c in too_far]
    expired = [c for c in entries if today > c["expires"]]
    if expired:
        return [], [f"declared list: expired {c['id']} (#{c['task']}, expired {c['expires']})"
                    for c in expired]
    return entries, []


def compare_pair(base, head, base_sha, head_sha, machine):
    failures, exceptions, measured, retired, new = [], [], [], [], []
    declared_rows = []
    declared, list_failures = load_declared()
    failures.extend(list_failures)
    if not all(SHA.fullmatch(x or "") for x in (base_sha, head_sha)):
        failures.append("both revision pins must be 40 lowercase hexadecimal characters")
    if base_sha == head_sha:
        failures.append("base and head commits must differ")
    for name, doc, pin in (("base", base, base_sha), ("head", head, head_sha)):
        if doc.get("commit") != pin:
            failures.append(f"{name}: actual collector commit does not equal requested pin")
        if doc.get("machine") != machine:
            failures.append(f"{name}: wrong requested machine")
        if doc.get("schema") != 1:
            failures.append(f"{name}: unsupported schema")
    for key in FIELDS:
        if base.get(key) != head.get(key):
            failures.append(f"mismatch in collector provenance: {key}")
    if machine not in ("linux-x64", "linux-arm64"):
        failures.append("unsupported instruction machine")
    if base.get("method") != "callgrind-Ir-two-length-difference-v1":
        failures.append("unrecognized method")
    if base.get("configuration") != "Release plus -g":
        failures.append("unrecognized configuration")
    if base.get("sample_rate_hz") != 48000 or base.get("measurement_block_frames") != 128:
        failures.append("unexpected sample rate or block size")
    if base.get("lengths_blocks") != [12, 24]:
        failures.append("unexpected module/patch measurement lengths")
    if not isinstance(base.get("valgrind_version"), str) or not base["valgrind_version"]:
        failures.append("missing Valgrind version")
    if not isinstance(base.get("architecture"), str) or not base["architecture"]:
        failures.append("missing architecture")
    try:
        before, after = indexed(base), indexed(head)
        permitted_new = experimental_row_ids()
        required = expected_ids(ROOT) | (before.keys() & permitted_new)
        new_keys = (after.keys() - before.keys()) & permitted_new
    except (TypeError, ValueError, AttributeError) as error:
        return {"status": "failed", "failures": failures + [str(error)],
                "exceptions": exceptions, "measured": measured, "retired": retired}
    # The base may carry the genuine historic ABI1 measurement; the head may not.
    # Retired evidence is disclosed separately, excluded from both the 96-row
    # comparison and the measured/pass counts. Unknown extras still fail closed.
    if RETIRED in before:
        old = before.pop(RETIRED)
        if old.get("status") != "measured" or not valid_measured_row(old, True):
            failures.append("base: invalid historic retired ABI1 measurement")
        retired.append({"id": RETIRED, "disposition":
                        "retired: historical base only; NOT compared, measured, zero or passed"})
    if RETIRED in after:
        failures.append("head: retired ABI1 metric must not be collected")
    for name, rows in (("base", before), ("head", after)):
        missing = required - rows.keys()
        extra = rows.keys() - required - (new_keys if name == "head" else set())
        if missing:
            failures.append(f"{name}: missing IDs: {', '.join(sorted(missing))}")
        if extra:
            failures.append(f"{name}: unexpected IDs: {', '.join(sorted(extra))}")
    for key in sorted(new_keys):
        row = after[key]
        if row.get("status") == "measured":
            if not valid_measured_row(row, True):
                failures.append(f"{key}: invalid new experimental Callgrind evidence")
            else:
                new.append({"id": key, "status": "new", "current_ir": row["ir_per_block"],
                            "disposition": "head-only experimental; no base or 1% comparison"})
        elif row.get("status") == "unavailable":
            new.append({"id": key, "status": "new", "measurement_status": "unavailable",
                        "reason": row.get("reason", "no numeric Ir"),
                        "disposition": "head-only experimental; no base or 1% comparison"})
        else:
            failures.append(f"{key}: invalid new experimental status")
    for key in sorted(required & before.keys() & after.keys()):
        b, h = before[key], after[key]
        if b.get("status") == h.get("status") == "unavailable" and key in CHORD:
            b_reason, h_reason = b.get("reason"), h.get("reason")
            entry = {"id": key, "base_reason": b_reason, "head_reason": h_reason,
                     "disposition": "SR10 paired unavailable; NOT measured"}
            exceptions.append(entry)
            if b_reason != REASON or h_reason != REASON:
                failures.append(f"{key}: paired-unavailable reasons diverge from authorized evidence")
            continue
        if b.get("status") != "measured" or h.get("status") != "measured":
            failures.append(f"{key}: unexpected unavailable or unilateral measurement "
                            f"(base={b.get('status')}, head={h.get('status')})")
            continue
        if not valid_measured_row(b, True) or not valid_measured_row(h, True):
            failures.append(f"{key}: invalid/nonfinite/nonpositive Ir or two-length totals")
            continue
        # Both sides have the identical fixed-mode length rule (10/30) or
        # patch/module rule (12/24), validated by compare.valid_measured_row.
        change = (h["ir_per_block"] / b["ir_per_block"] - 1.0) * 100.0
        if not math.isfinite(change):
            failures.append(f"{key}: nonfinite delta")
            continue
        measured.append({"id": key, "base_ir": b["ir_per_block"],
                         "head_ir": h["ir_per_block"], "percent": change,
                         "base_totals": b["totals"], "head_totals": h["totals"]})
        if change > 1.0 + 1e-10:
            d = next((c for c in declared if key.startswith(f"module/{c['id']}/")), None)
            if d is None:
                failures.append(f"{key}: +{change:.9f}% exceeds strict +1%")
            elif change > d["max_percent"] + 1e-10:
                failures.append(f"{key}: +{change:.9f}% exceeds declared ceiling "
                                f"+{d['max_percent']}% (#{d['task']})")
            else:
                declared_rows.append({"id": d["id"], "key": key, "change": change,
                                      "task": d["task"], "expires": d["expires"]})
    if len(measured) + len(exceptions) != len(required):
        failures.append("incomplete measured/exception inventory")
    return {"status": "failed" if failures else "passed", "base_sha": base_sha,
            "head_sha": head_sha, "machine": machine,
            "expected_count": len(required), "measured_count": len(measured),
            "paired_unavailable_count": len(exceptions), "retired_count": len(retired),
            "declared_count": len(declared_rows), "declared": declared_rows,
            "failures": failures, "exceptions": exceptions, "measured": measured,
            "retired": retired, "new": new, "new_count": len(new)}


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--base", type=Path, required=True)
    p.add_argument("--head", type=Path, required=True)
    p.add_argument("--base-sha", required=True)
    p.add_argument("--head-sha", required=True)
    p.add_argument("--machine", required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args(argv)
    try:
        result = compare_pair(json.loads(args.base.read_text()),
                              json.loads(args.head.read_text()),
                              args.base_sha, args.head_sha, args.machine)
    except (OSError, ValueError, TypeError, json.JSONDecodeError) as exc:
        result = {"status": "failed", "failures": [str(exc)],
                  "exceptions": [], "measured": [], "retired": []}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2, sort_keys=True, allow_nan=False) + "\n")
    print(f"M1 strict paired result: {result['status']}; "
          f"measured={result.get('measured_count', 0)}; "
          f"paired-unavailable={len(result['exceptions'])}; "
          f"retired={len(result.get('retired', []))}; "
          f"declared={result.get('declared_count', 0)}; "
          f"failures={len(result['failures'])}", flush=True)
    for d in result.get("declared", []):
        print(f"DECLARED {d['key']} +{d['change']:.3f}% (#{d['task']}, expires {d['expires']})")
    for err in result["failures"]:
        print("FAIL: " + err, file=sys.stderr)
    return 0 if result["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
