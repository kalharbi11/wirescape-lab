#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""M7 acceptance 3 and 4 summary: after-numbers per module and changed bundled patches.

Reads committed files only under facts/dsp and writes facts/dsp/m7_after.md.
No measurement is made. A number with no committed source is printed `unmeasured`.

    python bench/offline/m7_after_summary.py --out facts/dsp/m7_after.md
"""
import argparse
import json
import math
import sys
from pathlib import Path

UNMEASURED = "unmeasured"
BEFORE_DIR = "ci-linux-x64"
AFTER_DIR = "m7-after-982d9a6/linux-x64"
BASELINE = "m7_t7_0_baseline.json"
RATES = (44100, 48000, 96000)


# ---- pure helpers (unit-tested) -------------------------------------------

def db_change(before, after):
    """20*log10(after/before); None when either value is missing or not positive."""
    if before is None or after is None or before <= 0 or after <= 0:
        return None
    return 20.0 * math.log10(after / before)


def fmt(value, places=None):
    if value is None:
        return UNMEASURED
    if isinstance(value, bool):
        return str(value)
    if isinstance(value, int):
        return str(value)
    if isinstance(value, float):
        return f"{value:.{places}f}" if places is not None else f"{value:.6g}"
    return str(value)


def fmt_db(value):
    return UNMEASURED if value is None else f"{value:+.4f}"


def measured(row, key):
    """The row's number, or None when the row is absent, not measured, or lacks the key."""
    if row is None or row.get("status", "measured") != "measured":
        return None
    value = row.get(key)
    return value if isinstance(value, (int, float)) and not isinstance(value, bool) else None


def compare_patches(before_rows, after_rows, before_rate=48000):
    """Pair bundled-patch rows by (patch, rate).

    Returns (changed, unchanged_count, no_before, no_after):
      changed    -- rows whose rms_fs differs, sorted by largest |dB| first
      no_before  -- after rows with no measured before row (rate or patch absent)
      no_after   -- before rows with no measured after row
    """
    before = {}
    for r in before_rows:
        if measured(r, "rms_fs") is not None:
            before[(r["patch"], r.get("sample_rate_hz", before_rate))] = r
    after = {}
    for r in after_rows:
        if measured(r, "rms_fs") is not None:
            after[(r["patch"], r["sample_rate_hz"])] = r
    changed, unchanged, no_before = [], 0, []
    for key in sorted(after):
        a = after[key]["rms_fs"]
        if key not in before:
            no_before.append({"patch": key[0], "rate": key[1], "before": None, "after": a, "db": None})
            continue
        b = before[key]["rms_fs"]
        if a == b:
            unchanged += 1
            continue
        changed.append({"patch": key[0], "rate": key[1], "before": b, "after": a, "db": db_change(b, a),
                        "before_seconds": before[key].get("seconds"), "after_seconds": after[key].get("seconds")})
    changed.sort(key=lambda r: (-(abs(r["db"]) if r["db"] is not None else -1.0), r["patch"], r["rate"]))
    no_after = sorted((k for k in before if k not in after))
    return changed, unchanged, no_before, no_after


# ---- loading ---------------------------------------------------------------

def load_rows(path):
    d = json.loads(Path(path).read_text())
    if "rows" in d:
        return d["rows"]
    return d["measurements"]["rows"]


def parse_md_table(path):
    """Rows of the first pipe table in a facts .md file, as dicts; '—' becomes None."""
    out, header = [], None
    for line in Path(path).read_text().splitlines():
        if not line.startswith("|"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if header is None:
            header = cells
            continue
        if set(cells[0]) <= set("-:"):
            continue
        row = {}
        for k, v in zip(header, cells):
            if v == "—":
                row[k] = None
                continue
            try:
                row[k] = int(v)
            except ValueError:
                try:
                    row[k] = float(v)
                except ValueError:
                    row[k] = v
        out.append(row)
    return out


# ---- markdown helpers ------------------------------------------------------

def table(headers, rows):
    lines = ["| " + " | ".join(headers) + " |", "|" + "|".join("---" for _ in headers) + "|"]
    lines += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows]
    return lines


def pair_rows(conds, before_index, after_index, key, db=True):
    """conds: list of (label, selector-key). Returns table rows [cond, before, after, change]."""
    rows = []
    for label, sel in conds:
        b = measured(before_index.get(sel), key)
        a = measured(after_index.get(sel), key)
        row = [label, fmt(b), fmt(a)]
        if db:
            row.append(fmt_db(None if a is None or b is None else a - b))
        rows.append(row)
    return rows


def machine_lines(facts):
    lines = []
    ci = json.loads((facts / BEFORE_DIR / "bundled_patches.json").read_text())["ci_provenance"]
    m = ci["machine"]
    lines.append(f"- Before (`{BEFORE_DIR}/*.json` `ci_provenance`): commit {ci['commit']}; date ET: {ci['date_et']}; "
                 f"machine: " + "; ".join(f"{k}: {v}" for k, v in sorted(m.items())))
    base = json.loads((facts / BASELINE).read_text())["measurement_provenance"]
    mc = base["machine_class"]
    lines.append(f"- Before, T7.0 (`{BASELINE}` `measurement_provenance`): source_commit_measured {base['source_commit_measured']}; "
                 f"date UTC: {base.get('measurement_date_utc')}; machine: " + "; ".join(f"{k}: {v}" for k, v in sorted(mc.items())))
    md = (facts / AFTER_DIR / "bundled_patches.md").read_text().splitlines()
    for line in md:
        if line.startswith(("Commit:", "Machine:", "Sample rates:")):
            lines.append(f"- After (`{AFTER_DIR}/bundled_patches.md`): {line}")
    return lines


# ---- sections --------------------------------------------------------------

def reverb_section(facts):
    out = ["## reverb (`fx.reverb`; S7.1, S7.2)", ""]
    out += ["**R2 `time_to_minus60_db_ms`** at 44100/48000/96000 Hz (S7.1).", ""]
    r2 = [r for r in load_rows(facts / AFTER_DIR / "impulse_response_r2.json") if r["module"] == "fx.reverb"]
    out += table(["rate Hz", "before", "after", "after source status"],
                 [[r["sample_rate_hz"], UNMEASURED, UNMEASURED, r["status"]] for r in sorted(r2, key=lambda r: r["sample_rate_hz"])])
    out += ["", f"Before: no `time_to_minus60_db_ms` key in `{BEFORE_DIR}/*.json` or `{BASELINE}`. "
            f"After: `{AFTER_DIR}/impulse_response_r2.json` rows, `status` and `reason` as shown "
            f"(`{r2[0]['reason'] if r2 else 'no row'}`).", ""]
    b = {r["module"]: r for r in load_rows(facts / BEFORE_DIR / "module_outputs.json")}.get("fx.reverb")
    a = {r["sample_rate_hz"]: r for r in load_rows(facts / AFTER_DIR / "module_outputs.json") if r["module"] == "fx.reverb"}
    out += ["**`fx.reverb` output peak and RMS** (S7.2), `module_outputs.json` rows, keys `peak_fs` and `rms_fs`. "
            f"Before row has no `sample_rate_hz`; the file's provenance gives 48000 Hz. Before: `{BEFORE_DIR}/module_outputs.json`; "
            f"after: `{AFTER_DIR}/module_outputs.json`.", ""]
    rows = []
    for rate in RATES:
        bb = b if rate == 48000 else None
        for key in ("peak_fs", "rms_fs"):
            bv, av = measured(bb, key), measured(a.get(rate), key)
            rows.append([rate, key, fmt(bv), fmt(av), fmt_db(db_change(bv, av))])
    out += table(["rate Hz", "key", "before", "after", "change dB"], rows)
    out += [""]
    return out


def chaos_section(facts):
    out = ["## chaos_lite (`essentials.chaos_lite`; S7.3)", ""]
    base = json.loads((facts / BASELINE).read_text())["chaos_alias_rows"]
    bidx = {(r["waveform"], r["sample_rate_hz"], r["target_hz"]): r for r in base if r.get("oscillator") == "A"}
    after = [r for r in load_rows(facts / AFTER_DIR / "oscillators.json") if r["module"] == "essentials.chaos_lite"]
    wave_model = {"saw": 0, "square": 1}
    aidx = {(r["waveform"], r["sample_rate_hz"], r["target_hz"]): r for r in after if r["model"] == wave_model.get(r["waveform"])}
    out += [f"Before: `{BASELINE}` `chaos_alias_rows` (oscillator A), keys `alias_floor_dbfs` and `rms_fs`. "
            f"After: `{AFTER_DIR}/oscillators.json` rows, module `essentials.chaos_lite`, model 0 (saw) and 1 (square), same keys. "
            "Alias floor in dBFS; change = after minus before in dB.", ""]
    rows = []
    for wf in ("saw", "square"):
        for rate in RATES:
            for hz in (110, 1760, 3520, 7040):
                sel = (wf, rate, hz)
                b_a, a_a = measured(bidx.get(sel), "alias_floor_dbfs"), measured(aidx.get(sel), "alias_floor_dbfs")
                b_r, a_r = measured(bidx.get(sel), "rms_fs"), measured(aidx.get(sel), "rms_fs")
                rows.append([wf, rate, hz, fmt(b_a, 3), fmt(a_a, 3),
                             fmt_db(None if b_a is None or a_a is None else a_a - b_a),
                             fmt(b_r), fmt(a_r), fmt_db(db_change(b_r, a_r))])
    out += table(["waveform", "rate Hz", "target Hz", "alias floor before dBFS", "alias floor after dBFS", "change dB",
                  "rms_fs before", "rms_fs after", "rms change dB"], rows)
    out += [""]
    return out


def macro_section(facts):
    out = ["## macro_oscillator (`ports.macro_oscillator`; S7.4)", ""]
    bm = [r for r in load_rows(facts / BEFORE_DIR / "oscillators.json") if r["module"] == "ports.macro_oscillator"]
    am = [r for r in load_rows(facts / AFTER_DIR / "oscillators.json") if r["module"] == "ports.macro_oscillator"]
    out += [f"Before: `{BEFORE_DIR}/oscillators.json` (rows carry no `sample_rate_hz`; the file's provenance gives 48000 Hz). "
            f"After: `{AFTER_DIR}/oscillators.json`. Status counts per rate:", ""]
    rows = []
    for rate in RATES:
        bs = {}
        for r in bm:
            if rate == 48000:
                bs[r["status"]] = bs.get(r["status"], 0) + 1
        as_ = {}
        for r in am:
            if r["sample_rate_hz"] == rate:
                as_[r["status"]] = as_.get(r["status"], 0) + 1
        fmt_counts = lambda d: ", ".join(f"{k}: {v}" for k, v in sorted(d.items())) or UNMEASURED
        rows.append([rate, fmt_counts(bs), fmt_counts(as_)])
    out += table(["rate Hz", "before status counts", "after status counts"], rows)
    out += ["", "`pitch_cents` per model and target (key `pitch_cents`). Before is the 48000 Hz row of the before file.", ""]
    bidx = {(r["model"], r["target_hz"]): r for r in bm}
    aidx = {(r["sample_rate_hz"], r["model"], r["target_hz"]): r for r in am}
    targets = sorted({r["target_hz"] for r in bm} | {r["target_hz"] for r in am})
    rows = []
    for model in range(24):
        for hz in targets:
            rows.append([model, hz, fmt(measured(bidx.get((model, hz)), "pitch_cents"), 3)] +
                        [fmt(measured(aidx.get((rate, model, hz)), "pitch_cents"), 3) for rate in RATES])
    out += table(["model", "target Hz", "before 48000", "after 44100", "after 48000", "after 96000"], rows)
    out += [""]
    return out


def switch_section(facts, module, task, params):
    out = [f"**Switch click, T7.0 metric** ({task}): `{BASELINE}` `switch_click_rows`, key `switch_click_peak_dbfs`, 48000 Hz.", ""]
    base = json.loads((facts / BASELINE).read_text())["switch_click_rows"]
    rows = []
    for p in params:
        r = next((x for x in base if x["module"] == module and x["parameter"] == p), None)
        rows.append([p, fmt(measured(r, "switch_click_peak_dbfs"), 3), UNMEASURED])
    out += table(["parameter", "before dBFS", "after dBFS"], rows)
    out += ["", f"After: `{AFTER_DIR}/` holds no `switch_click_peak_dbfs` key (the pack's `parameter_steps.json` states "
            "`legacy single-parameter step; not the requested sweep-baseline metric`).", ""]
    return out


def steps_section(facts, module, label="Legacy single-parameter step"):
    b = [r for r in load_rows(facts / BEFORE_DIR / "parameter_steps.json") if r["module"] == module]
    a = [r for r in load_rows(facts / AFTER_DIR / "parameter_steps.json") if r["module"] == module]
    out = [f"**{label}** (`parameter_steps.json`, key `highpass_peak_fs`, 48000 Hz; before `{BEFORE_DIR}/`, after `{AFTER_DIR}/`; "
           "a different metric from the T7.0 switch click):", ""]
    rows = []
    for br in b or [None]:
        ar = next((x for x in a if br is None or x.get("parameter") == br.get("parameter")), None)
        param = (br or ar or {}).get("parameter")
        bv, av = measured(br, "highpass_peak_fs"), measured(ar, "highpass_peak_fs")
        rows.append([param, fmt(bv), fmt(av), fmt_db(db_change(bv, av))])
    out += table(["parameter", "before", "after", "change dB"], rows)
    out += [""]
    return out


def filter_section(facts, module, task):
    out = [f"## {module.split('.')[-1]} (`{module}`; {task})", ""]
    before = {(r["cutoff_hz"], r["resonance"]): r for r in load_rows(facts / BEFORE_DIR / "filters.json")
              if r["module"] == module and r.get("metric") is None}
    after_all = [r for r in parse_md_table(facts / AFTER_DIR / "filters.md")
                 if r.get("module") == module and r.get("metric") == "frequency_response"]
    after = {(r["sample_rate_hz"], r["cutoff_hz"], r["resonance"]): r for r in after_all}
    out += [f"Before: `{BEFORE_DIR}/filters.json` rows (no `sample_rate_hz`; provenance gives 48000 Hz; keys `gain_100_hz_db`, "
            "`gain_1000_hz_db`, `gain_5000_hz_db`; no resonance-peak key). After: `" + AFTER_DIR + "/filters.md` table "
            "(`filters.json` is not in the pack), same keys plus `resonance_peak_hz`, `resonance_peak_gain_db`. "
            "At 44100 and 96000 Hz there is no before row.", ""]
    rows = []
    for rate in RATES:
        for fc in (100, 1000, 5000):
            for res in (0, 0.5, 0.9):
                b = before.get((fc, res)) if rate == 48000 else None
                a = after.get((rate, fc, res))
                cells = [rate, fc, res]
                for key in ("gain_100_hz_db", "gain_1000_hz_db", "gain_5000_hz_db"):
                    cells += [fmt(measured(b, key), 3), fmt(measured(a, key), 3)]
                cells += [UNMEASURED, fmt(measured(a, "resonance_peak_hz"), 3), UNMEASURED, fmt(measured(a, "resonance_peak_gain_db"), 3)]
                rows.append(cells)
    out += table(["rate Hz", "cutoff Hz", "resonance", "gain 100 Hz before dB", "gain 100 Hz after dB",
                  "gain 1000 Hz before dB", "gain 1000 Hz after dB", "gain 5000 Hz before dB", "gain 5000 Hz after dB",
                  "peak Hz before", "peak Hz after", "peak gain before dB", "peak gain after dB"], rows)
    out += [""]
    out += steps_section(facts, module)
    return out


def modules_section(facts):
    out = []
    out += reverb_section(facts)
    out += steps_section(facts, "fx.reverb")
    out += chaos_section(facts)
    out += steps_section(facts, "essentials.chaos_lite")
    out += macro_section(facts)
    out += steps_section(facts, "ports.macro_oscillator")
    out += ["## quad_vca (`essentials.quad_vca`; S7.5)", ""]
    out += switch_section(facts, "essentials.quad_vca", "S7.5", ["mode1"])
    out += steps_section(facts, "essentials.quad_vca")
    out += ["## delay (`fx.delay`; S7.6)", ""]
    out += switch_section(facts, "fx.delay", "S7.6", ["mode", "division", "tone"])
    out += steps_section(facts, "fx.delay")
    out += filter_section(facts, "essentials.vcf", "S7.7")
    out += filter_section(facts, "essentials.ladder", "S7.8")
    out += ["## adsr (`essentials.adsr`; S7.9)", ""]
    out += ["**CHOKE click, T7.0 metric:** before `unmeasured` (`" + BASELINE + "` `unknown_or_unmeasured`: "
            "\"ADSR/VCO CHOKE: event-driven; no native render/capture in this task\"); after `unmeasured` "
            f"(no CHOKE key in `{AFTER_DIR}/`).", ""]
    be = {r["module"]: r for r in load_rows(facts / BEFORE_DIR / "envelopes.json")}.get("essentials.adsr")
    ae = {r["module"]: r for r in load_rows(facts / AFTER_DIR / "envelopes.json")}.get("essentials.adsr")
    out += [f"**Normal note-on attack** (`envelopes.json`, `essentials.adsr`; before `{BEFORE_DIR}/`, after `{AFTER_DIR}/`):", ""]
    out += table(["key", "before", "after"],
                 [[k, fmt(measured(be, k)), fmt(measured(ae, k))] for k in ("attack_set_s", "attack_measured_s", "attack_error_ms")])
    out += [""]
    out += steps_section(facts, "essentials.adsr")
    out += ["## vco (`essentials.vco`; S7.9)", ""]
    out += ["**CHOKE click, T7.0 metric:** before `unmeasured` (same `unknown_or_unmeasured` entry as adsr); "
            f"after `unmeasured` (no CHOKE key in `{AFTER_DIR}/`).", ""]
    out += steps_section(facts, "essentials.vco")
    return out


def patches_section(facts):
    out = ["# Changed bundled patches (acceptance 4)", ""]
    before = load_rows(facts / BEFORE_DIR / "bundled_patches.json")
    after = load_rows(facts / AFTER_DIR / "bundled_patches.json")
    changed, unchanged, no_before, no_after = compare_patches(before, after)
    bsec = {r.get("seconds") for r in before}
    asec = {r.get("seconds") for r in after}
    out += [f"Before: `{BEFORE_DIR}/bundled_patches.json`, key `rms_fs`; rows carry no `sample_rate_hz` or block size "
            f"(provenance: 48000 Hz, blocks 64/128/256), `seconds` = {sorted(bsec)}. "
            f"After: `{AFTER_DIR}/bundled_patches.json`, key `rms_fs`; one row per patch and rate, no block key, "
            f"`seconds` = {sorted(asec)}. Rows are paired by patch and rate. Change = 20·log10(after/before), dB RMS.", "",
            f"- Pairs compared (patch, rate): {len(changed) + unchanged}",
            f"- Pairs with `rms_fs` equal: {unchanged} (not listed)",
            f"- Pairs with `rms_fs` different: {len(changed)} (listed below)",
            f"- After rows with no before row: {len(no_before)} (listed after the main table, `unmeasured`)",
            f"- Before rows with no measured after row: {len(no_after)}", ""]
    out += table(["patch", "rate Hz", "rms_fs before", "rms_fs after", "change dB RMS", "seconds before/after"],
                 [[c["patch"], c["rate"], fmt(c["before"]), fmt(c["after"]), fmt_db(c["db"]),
                   f"{fmt(c['before_seconds'])}/{fmt(c['after_seconds'])}"] for c in changed])
    out += ["", "## After rows with no before row", ""]
    out += table(["patch", "rate Hz", "rms_fs before", "rms_fs after", "change dB RMS"],
                 [[c["patch"], c["rate"], UNMEASURED, fmt(c["after"]), UNMEASURED] for c in no_before])
    out += [""]
    return out


def build(facts):
    facts = Path(facts)
    out = ["<!-- SPDX-License-Identifier: GPL-3.0-only -->",
           "<!-- Generated by bench/offline/m7_after_summary.py; do not edit by hand. -->",
           "# M7 after-numbers and changed bundled patches", "",
           "Numbers and sources only, for M7 acceptance 3 and 4 (`docs/workflow/milestones/M7.md`). "
           "Every number is read from a committed file under `facts/dsp/`; `unmeasured` means no committed number exists for that row.", "",
           "## Header", "",
           "- Before commits: `2c4d3d0` (last commit touching `facts/dsp/ci-linux-x64/`; the files' own provenance commit is below) "
           f"and the T7.0 baseline `{BASELINE}`.",
           "- After commit: `982d9a62106cd6362dda7e6ff032ac1d07388456` (`main`), "
           f"`{AFTER_DIR}/` (see its README: `--quick` pack, Release).",
           "- Generator: `python bench/offline/m7_after_summary.py --out facts/dsp/m7_after.md`",
           ""]
    out += machine_lines(facts)
    out += ["", "# After-numbers per M7 module", ""]
    out += modules_section(facts)
    out += patches_section(facts)
    return "\n".join(out).rstrip() + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--facts", default="facts/dsp")
    ap.add_argument("--out", default="facts/dsp/m7_after.md")
    args = ap.parse_args(argv)
    Path(args.out).write_text(build(args.facts))
    return 0


if __name__ == "__main__":
    sys.exit(main())
