#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Census of double-precision libm calls reached from module process/event/reset paths.

A text scan, not a compiler: it strips comments and string literals, finds calls to
sin cos tan pow exp log fmod sqrt (bare, std:: or ::), finds the enclosing function and loops
by brace matching, and follows calls between functions of one module folder by name only.
Whatever that cannot decide is reported under "unresolved" rather than guessed.

    python3 bench/portability/math_census.py [--commit SHA] [--date YYYY-MM-DD] [--out PATH]

Without --commit/--date the values already in the output file's header are reused, so the
committed file regenerates byte for byte; otherwise git HEAD and today's New York date.
"""
import argparse
import re
import subprocess
import sys
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUT = "facts/code/per_sample_math.md"
URL = "https://github.com/kalharbi11/wirescape-lab/blob/"
FUNCS = ("sin", "cos", "tan", "pow", "exp", "log", "fmod", "sqrt")
CALL = re.compile(r"(?<![\w.>:])((?:std\s*::\s*|::\s*)?)(" + "|".join(FUNCS) + r")\s*\(")
ENTRY = {"process": "per block", "event": "per event", "reset": "per event"}
RANK = {"per event": 0, "per block": 1, "per sample": 2}
KEYWORDS = {"if", "for", "while", "switch", "catch", "return", "sizeof", "decltype"}
FRAME_LOOP = re.compile(r"\b(frames|nframes|n_frames|num_frames|frame_count|frame)\b")
SMALL_LOOP = re.compile(r"<=?\s*(\d+|k[A-Z]\w*|\w*channels\w*(\(\))?|b\.channels\(\)|[A-Z_]+)\s*;")


def strip(text):
    """Blank comments, string and char literals, keeping every newline and offset."""
    out, i, n = [], 0, len(text)
    while i < n:
        two = text[i:i + 2]
        if two == "//":
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i)); i = j
        elif two == "/*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j])); i = j
        elif text[i] in "\"'":
            q, j = text[i], i + 1
            while j < n and text[j] != q and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append(q + re.sub(r"[^\n]", " ", text[i + 1:j - 1]) + q if j - i >= 2 else text[i:j]); i = j
        else:
            out.append(text[i]); i += 1
    return "".join(out)


@dataclass
class Site:
    module: str
    file: str
    line: int
    call: str
    function: str
    rate: str = ""
    status: str = ""
    why: str = ""
    double_hint: str = ""


@dataclass
class Result:
    modules: list
    sites: list


def match_paren(s, i, open_="(", close=")"):
    depth = 0
    for j in range(i, len(s)):
        if s[j] == open_:
            depth += 1
        elif s[j] == close:
            depth -= 1
            if depth == 0:
                return j
    return len(s) - 1


def func_name(header):
    header = re.sub(r"^(\s*(public|private|protected)\s*:)+", "", header.strip())
    if re.search(r"\](\s*\([^)]*\))?\s*(mutable|noexcept|constexpr|->[^{]*)*\s*$", header):
        return None, True  # lambda
    m = re.match(r"[^()]*?([~\w:]+)\s*\(", header)
    if not m or not header.rstrip().endswith((")", "noexcept", "const", "override", "final", "mutable")) \
            and not re.search(r"\)\s*(const|noexcept|override|final|->[^{;]*)?\s*(noexcept)?\s*(:.*)?$", header, re.S):
        return None, False
    name = m.group(1).split("::")[-1]
    if name in KEYWORDS or re.search(r"\b(struct|class|namespace|enum|union)\b", header[:m.start(1)]):
        return None, False
    return name, False


def parse(text):
    """Return (functions, loops, event lambdas): functions as (name, start, end); loops as (start, end, header)."""
    funcs, loops, stack, events = [], [], [], []
    last = 0
    depth = 0
    for m in re.finditer(r"[{};()]", text):
        ch, p = m.group(), m.start()
        if ch == "(":
            depth += 1
            continue
        if ch == ")":
            depth = max(depth - 1, 0)
            continue
        if ch == ";" and depth:
            continue  # the semicolons of a for(;;) header
        if ch == "{":
            header = text[last:p]
            name, lam = func_name(header)
            loop = re.search(r"\b(for|while)\s*\(.*\)\s*$", header, re.S) or re.search(r"\bdo\s*$", header)
            if lam and "ws2_event" in header:
                events.append([p, None])
            stack.append((p, name, lam, header.strip() if loop else None))
            last = p + 1
        elif ch == "}":
            if stack:
                s, name, lam, loop = stack.pop()
                for ev in events:
                    if ev[0] == s:
                        ev[1] = p
                if name:
                    funcs.append((name, s, p))
                if loop:
                    loops.append((s, p, loop))
            last = p + 1
        else:
            last = p + 1
    # brace-less for/while bodies run to the next ';'
    for m in re.finditer(r"\b(for|while)\s*\(", text):
        close = match_paren(text, m.end() - 1)
        k = close + 1
        while k < len(text) and text[k].isspace():
            k += 1
        if k < len(text) and text[k] not in "{;":
            end = text.find(";", k)
            loops.append((k, len(text) if end < 0 else end, text[m.start():close + 1]))
    return funcs, loops, [tuple(e) for e in events if e[1] is not None]


def double_hint(text, pos, doubles):
    open_ = text.index("(", pos)
    arg = text[open_:match_paren(text, open_) + 1]
    if "double" in arg:
        return "yes (`double` in argument)"
    lit = re.search(r"(?<![\w.])\d+\.\d*(?:[eE][-+]?\d+)?(?![\w.])|(?<![\w.])\.\d+(?![\w.])|\d[eE][-+]?\d+(?![\w.])", arg)
    if lit:
        return "yes (unsuffixed literal `%s`)" % lit.group().strip()
    for ident in re.findall(r"[A-Za-z_]\w*", arg):
        if ident in doubles:
            return "yes (`%s` declared double in file)" % ident
    return "not evident"


def scan_file(path, module, rel):
    raw = path.read_text(errors="replace")
    text = strip(raw)
    funcs, loops, events = parse(text)
    doubles = set(re.findall(r"\bdouble\s*[&*]?\s*(\w+)", text))
    starts = [0] + [m.end() for m in re.finditer("\n", text)]
    def line_of(p):
        import bisect
        return bisect.bisect_right(starts, p)
    calls, bodies = [], {}
    for name, s, e in funcs:
        bodies.setdefault(name, []).append((s, e))
    for m in CALL.finditer(text):
        p = m.start(2)
        enc = [f for f in funcs if f[1] < p < f[2]]
        fn = max(enc, key=lambda f: f[1]) if enc else None
        # the outermost enclosing function so lambdas and local helpers belong to their owner
        fn = min(enc, key=lambda f: f[1]) if enc else None
        inloops = [l for l in loops if l[0] <= p <= l[1]]
        qual = re.sub(r"\s+", "", m.group(1)) + m.group(2)
        calls.append((Site(module, rel, line_of(p), qual, fn[0] if fn else "(none)",
                           double_hint=double_hint(text, p, doubles)), fn, inloops, p))
    return text, funcs, loops, calls, events


def loop_kind(header):
    if FRAME_LOOP.search(header):
        return "frame"
    if re.search(r"=\s*first\s*;\s*\w+\s*<\s*end\b", header):
        return "frame"  # sub-range of the block, as given by Block::split
    if SMALL_LOOP.search(header):
        return "small"
    return "unknown"


def is_test_file(path, rel_parts):
    n = path.name
    if n in ("tests.cpp",) or n.startswith("test_") or "fixture" in n or "tests" in rel_parts[:-1] or "test" in rel_parts[:-1]:
        return True
    return "Test-only" in "".join(path.read_text(errors="replace").splitlines(True)[:6])


def census(root):
    root = Path(root)
    mods = sorted(p.name for p in (root / "modules").iterdir() if p.is_dir())
    groups = {m: [] for m in mods}
    groups[""] = []
    for path in sorted((root / "modules").rglob("*")):
        if path.suffix not in (".h", ".hpp", ".cpp") or not path.is_file():
            continue
        rel = path.relative_to(root).as_posix()
        parts = path.relative_to(root / "modules").parts
        if is_test_file(path, parts):
            continue
        groups["" if len(parts) == 1 else parts[0]].append((path, rel))
    sites = []
    for mod, files in groups.items():
        if not files:
            continue
        per = [scan_file(p, mod or "(modules root)", rel) + (p,) for p, rel in files]
        defs = defaultdict(list)       # function name -> [(file index, start, end)]
        for fi, (_, funcs, _, _, _, _) in enumerate(per):
            for name, s, e in funcs:
                defs[name].append((fi, s, e))
        # base rate per function name, then propagate over calls by name
        rate = {n: ENTRY[n] for n in defs if n in ENTRY}
        names = set(defs)
        changed = True
        while changed:
            changed = False
            for name, ranges in list(defs.items()):
                if name not in rate:
                    continue
                for fi, s, e in ranges:
                    text, funcs, loops, _, events, _ = per[fi]
                    body = text[s:e]
                    for m in re.finditer(r"(?<!\w)(\w+)\s*\(", body):
                        callee = m.group(1)
                        if callee not in names or callee == name or callee in KEYWORDS:
                            continue
                        p = s + m.start(1)
                        kinds = [loop_kind(l[2]) for l in loops if l[0] <= p <= l[1] and s <= l[0]]
                        base = "per event" if any(a < p < b for a, b in events) else rate[name]
                        r = "per sample" if "frame" in kinds else base
                        if callee not in rate or RANK[r] > RANK[rate[callee]]:
                            rate[callee] = r
                            changed = True
        for text, funcs, loops, calls, events, path in per:
            for site, fn, inloops, p in calls:
                if fn is None:
                    site.status, site.why = "unresolved", "no enclosing function found"
                elif fn[0] not in rate:
                    site.status = "not reached"
                    site.why = "function `%s` is not named from process/event/reset in this folder" % fn[0]
                else:
                    kinds = [loop_kind(l[2]) for l in inloops if fn[1] <= l[0]]
                    base = "per event" if any(a < p < b for a, b in events) else rate[fn[0]]
                    site.rate = "per sample" if "frame" in kinds else base
                    if "frame" not in kinds and "unknown" in kinds:
                        site.status, site.why = "unresolved", "inside a loop whose bound is not frames or a small constant"
                    else:
                        site.status = "resolved"
                sites.append(site)
    sites.sort(key=lambda s: (s.module, s.file, s.line, s.call))
    return Result(mods, sites)


def render(res, commit, date):
    def link(s):
        return "[`%s:%d`](%s%s/%s#L%d)" % (s.file, s.line, URL, commit, s.file, s.line)
    by = lambda kind: [s for s in res.sites if s.status == kind]
    tbl = "| Source | Function | Call | Rate class | Double argument |\n|---|---|---|---|---|\n"
    def table(sites, extra=False):
        if extra:
            t = "| Source | Function | Call | Rate if reached | Double argument | Why |\n|---|---|---|---|---|---|\n"
            return t + "".join("| %s | `%s` | `%s` | %s | %s | %s |\n" % (link(s), s.function, s.call, s.rate or "n/a", s.double_hint, s.why) for s in sites)
        return tbl + "".join("| %s | `%s` | `%s` | %s | %s |\n" % (link(s), s.function, s.call, s.rate, s.double_hint) for s in sites)
    resolved = by("resolved")
    modnames = res.modules + (["(modules root)"] if any(s.module == "(modules root)" for s in res.sites) else [])
    o = ["<!-- SPDX-License-Identifier: GPL-3.0-only -->\n",
         "# Per-sample `double` libm calls in module sources (F1 PORT-MATH)\n\n",
         "- **Source commit (full):** `%s` (`main` at task start). Links pin this commit.\n" % commit,
         "- **Date:** %s, America/New_York (ET).\n" % date,
         "- **Produced by:** `python3 bench/portability/math_census.py` (a text scan of tracked C++ text under `modules/`; no compiler, no execution, no timing). The script reuses the commit and date above, so it regenerates this file byte for byte.\n\n",
         "## Definitions\n\n",
         "- **Scope:** every `.h`, `.hpp` and `.cpp` under `modules/<folder>/`, recursively, except `tests.cpp`, `test_*`, files whose name contains `fixture`, files under a `test`/`tests` directory and files whose first six lines say `Test-only`.\n",
         "- **Call:** an unqualified, `std::` or `::` call to `sin`, `cos`, `tan`, `pow`, `exp`, `log`, `fmod` or `sqrt`. Float forms (`sinf` …), member calls and longer identifiers are not counted. The scan cannot read types: the *Double argument* column says whether the argument text contains `double`, an unsuffixed floating literal or a name declared `double` in the same file; `not evident` is not a claim that the argument is `float`.\n",
         "- **Enclosing function:** the outermost function-like brace block containing the call (lambdas count toward their owner).\n",
         "- **Reached:** the function is named `process`, `event` or `reset`, or is called by name (any file of the same folder) from a reached function. Name matching ignores overloads, class membership and indirect calls.\n",
         "- **Rate class:** `per sample` = lexically inside a loop whose header names `frames`/`frame`, or in a function called from such a loop; `per block` = reached from `process` outside such loops (loops with a small constant or channel-count bound do not change the class); `per event` = reached only from `event` or `reset` (a reset is counted as an event), or inside a lambda taking a `ws2_event` (for example the event callback given to `Block::split`).\n",
         "- **Unresolved:** the scan cannot give a rate: the call is inside a loop whose bound is neither frames nor a small constant, or no enclosing function was found. **Not reached:** the enclosing function is not reachable by name from `process`/`event`/`reset` (for example `prepare`, constructors, table builders).\n\n",
         "## Summary\n\n",
         "Sites: %d (resolved %d, unresolved %d, not reached %d). Resolved by rate: per sample %d, per block %d, per event %d. Module folders: %d.\n\n" % (
             len(res.sites), len(resolved), len(by("unresolved")), len(by("not reached")),
             *(sum(1 for s in resolved if s.rate == r) for r in ("per sample", "per block", "per event")), len(res.modules)),
         "| Module | Per sample | Per block | Per event | Unresolved | Not reached |\n|---|---|---|---|---|---|\n"]
    for m in modnames:
        ss = [s for s in res.sites if s.module == m]
        c = lambda st, r=None: sum(1 for s in ss if s.status == st and (r is None or s.rate == r))
        o.append("| `%s` | %d | %d | %d | %d | %d |\n" % (m, c("resolved", "per sample"), c("resolved", "per block"), c("resolved", "per event"), c("unresolved"), c("not reached")))
    o.append("\n## Resolved sites on process, event and reset paths\n")
    for m in modnames:
        ss = [s for s in resolved if s.module == m]
        o.append("\n### `%s`\n\n" % m)
        o.append(table(ss) if ss else "no calls on a resolved path.\n")
    for kind, title in (("unresolved", "Unresolved sites"), ("not reached", "Sites not reached from process, event or reset")):
        ss = by(kind)
        o.append("\n## %s\n\n" % title)
        o.append(table(ss, True) if ss else "none.\n")
    return "".join(o)


def header_values(path):
    if not path.exists():
        return None, None
    t = path.read_text()
    c = re.search(r"Source commit \(full\):\*\* `([0-9a-f]{40})`", t)
    d = re.search(r"\*\*Date:\*\* (\d{4}-\d\d-\d\d)", t)
    return (c.group(1) if c else None), (d.group(1) if d else None)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--commit"); ap.add_argument("--date"); ap.add_argument("--out", default=OUT)
    ap.add_argument("--root", default=str(REPO))
    a = ap.parse_args(argv)
    root = Path(a.root)
    out = root / a.out
    commit, date = header_values(out)
    commit = a.commit or commit or subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip()
    if not date and not a.date:
        from datetime import datetime
        from zoneinfo import ZoneInfo
        date = datetime.now(ZoneInfo("America/New_York")).strftime("%Y-%m-%d")
    date = a.date or date
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(render(census(root), commit, date))
    print("wrote", out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
